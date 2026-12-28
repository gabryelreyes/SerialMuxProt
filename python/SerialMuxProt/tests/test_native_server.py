"""Tests of the native server (SerialMuxProt.Server), which wraps the C++ library."""

# MIT License
#
# Copyright (c) 2023 - 2027 Gabryel Reyes <gabryelrdiaz@gmail.com>
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
# OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

################################################################################
# Imports
################################################################################

import gc
import struct
import weakref

import pytest

import SerialMuxProt
from SerialMuxProt import Server
from SerialMuxProt import server as pure_python

from .conftest import Bus, Pipe, frame, link

################################################################################
# Classes
################################################################################


class Robot:
    """Application object which owns a server and uses bound methods as callbacks."""

    def __init__(self, stream) -> None:
        self.payloads = []
        self.events = []
        self.smp = Server(stream)
        self.smp.subscribe_to_channel("LED", self.on_led)
        self.smp.register_on_synced_callback(self.on_synced)
        self.smp.register_on_desynced_callback(self.on_desynced)

    def on_led(self, payload) -> None:
        """Channel callback."""
        self.payloads.append(payload)

    def on_synced(self) -> None:
        """Synced event callback."""
        self.events.append("synced")

    def on_desynced(self) -> None:
        """Desynced event callback."""
        self.events.append("desynced")


################################################################################
# Functions
################################################################################


def connected(dlc: int = 4):
    """Create a synced publisher with channel LED and a robot subscribed to it."""
    stream_a, stream_b = link()
    publisher = Server(stream_a)
    publisher.create_channel("LED", dlc)
    robot = Robot(stream_b)
    bus = Bus(publisher, robot.smp)
    bus.run()
    return publisher, robot, bus


def test_module_exposes_build_limits():
    """The limits the module was compiled with are readable."""
    assert SerialMuxProt.MAX_CHANNELS >= 1
    assert SerialMuxProt.MAX_DATA_LEN >= 16
    assert SerialMuxProt.CHANNEL_NAME_MAX_LEN == 10


def test_payload_is_bytes_with_channel_length():
    """Callbacks receive an immutable bytes object of the channel payload length."""
    publisher, robot, bus = connected(dlc=4)

    publisher.send_data("LED", bytearray(b"\x01\x02\x03\x04"))
    bus.run(5)

    assert robot.payloads == [b"\x01\x02\x03\x04"]
    assert type(robot.payloads[0]) is bytes  # pylint: disable=unidiomatic-typecheck


def test_send_accepts_any_bytes_like_payload():
    """bytes, bytearray and memoryview are valid payloads."""
    publisher, robot, bus = connected(dlc=2)

    assert publisher.send_data("LED", b"\x01\x02") is True
    assert publisher.send_data("LED", bytearray(b"\x03\x04")) is True
    assert publisher.send_data("LED", memoryview(b"\x05\x06")) is True
    bus.run(5)

    assert robot.payloads == [b"\x01\x02", b"\x03\x04", b"\x05\x06"]


def test_send_rejects_text_payload():
    """A str is not a payload."""
    publisher, _, _ = connected()

    with pytest.raises(TypeError):
        publisher.send_data("LED", "text")


def test_events_are_reported_to_bound_methods():
    """Synced and desynced events reach the registered callbacks."""
    _, robot, bus = connected()

    assert robot.events == ["synced"]

    # The publisher is no longer processed. The first heartbeat of the robot stays
    # unanswered, which is detected with the second one.
    for _ in range(2):
        bus.advance(6000)
        robot.smp.process(bus.now)

    assert robot.events == ["synced", "desynced"]


def test_subscribing_again_replaces_the_callback():
    """The last callback registered for a channel is the one called."""
    publisher, robot, bus = connected(dlc=1)
    replaced = []

    robot.smp.subscribe_to_channel("LED", replaced.append)
    publisher.send_data("LED", b"\x07")
    bus.run(5)

    assert replaced == [b"\x07"]
    assert not robot.payloads
    assert robot.smp.get_number_rx_channels() == 1


def test_callback_exception_is_raised_by_process():
    """An exception of a callback leaves process() and the server keeps working."""
    publisher, robot, bus = connected(dlc=1)

    def failing(_payload):
        raise ZeroDivisionError("callback failed")

    robot.smp.subscribe_to_channel("LED", failing)
    publisher.send_data("LED", b"\x01")

    with pytest.raises(ZeroDivisionError, match="callback failed"):
        bus.run(5)

    robot.smp.subscribe_to_channel("LED", robot.on_led)
    publisher.send_data("LED", b"\x02")
    bus.run(5)

    assert robot.payloads == [b"\x02"]
    assert robot.smp.is_synced() is True


def test_stream_exception_is_raised_by_process():
    """An exception of the stream is not swallowed."""

    class BrokenPipe(Pipe):
        """Stream which cannot be written."""

        def write(self, payload) -> int:
            raise OSError("port closed")

    server = Server(BrokenPipe())

    with pytest.raises(OSError, match="port closed"):
        server.process(1000)


def test_server_keeps_its_stream_alive():
    """The server holds a reference to the stream it was created with."""
    stream_a, stream_b = link()
    server_a = Server(stream_a)
    server_b = Server(stream_b)
    bus = Bus(server_a, server_b)

    del stream_a, stream_b
    gc.collect()
    bus.run()

    assert server_a.is_synced() is True
    assert server_b.is_synced() is True


def test_owner_with_bound_method_callbacks_is_garbage_collected():
    """The reference cycle owner -> server -> bound method -> owner is collectable."""
    robot = Robot(Pipe())
    robot_ref = weakref.ref(robot)

    del robot
    gc.collect()

    assert robot_ref() is None


def test_stream_must_implement_the_stream_methods():
    """An object without available(), read_bytes() and write() is not a stream."""
    with pytest.raises(TypeError, match="read_bytes"):
        Server(object())


def test_stream_returning_only_data_is_accepted():
    """read_bytes() may return the data without the count."""

    class DataOnlyPipe(Pipe):
        """Stream whose read_bytes() returns a bytes object."""

        def read_bytes(self, length: int):
            return bytes(super().read_bytes(length)[1])

    stream_a, stream_b = DataOnlyPipe(), DataOnlyPipe()
    stream_a.peer, stream_b.peer = stream_b, stream_a
    server_a, server_b = Server(stream_a), Server(stream_b)

    Bus(server_a, server_b).run()

    assert server_a.is_synced() is True


def test_stream_returning_too_many_bytes_is_truncated():
    """Bytes beyond the requested length are not written to the receive buffer."""

    class TalkativePipe(Pipe):
        """Stream whose read_bytes() returns more data than requested."""

        def read_bytes(self, length: int):
            count, data = super().read_bytes(length)
            return count + 200, bytes(data) + bytes(200)

    stream_a, stream_b = TalkativePipe(), TalkativePipe()
    stream_a.peer, stream_b.peer = stream_b, stream_a
    server_a, server_b = Server(stream_a), Server(stream_b)

    Bus(server_a, server_b).run()

    assert server_a.is_synced() is True
    assert server_b.is_synced() is True


def test_oversized_payload_length_is_never_read():
    """A header announcing more than MAX_DATA_LEN bytes is discarded."""
    stream = Pipe()
    server = Server(stream)

    stream.rx += bytes([5, SerialMuxProt.MAX_DATA_LEN + 1, 0]) + bytes(250)
    server.process(0)

    assert max(stream.read_requests) <= SerialMuxProt.MAX_DATA_LEN


def test_frame_on_channel_above_maximum_is_ignored():
    """A valid frame with a channel number the server cannot have is dropped."""
    if SerialMuxProt.MAX_CHANNELS >= 255:
        pytest.skip("every channel number of a frame is valid in this build")

    stream = Pipe()
    server = Server(stream)
    received = []

    server.subscribe_to_channel("AAAAAAAAAA", received.append)
    stream.rx += frame(SerialMuxProt.MAX_CHANNELS + 1, b"\x01\x02\x03\x04")
    server.process(0)
    server.process(1)

    assert not received
    assert stream.available() == 0


def test_subscription_made_while_another_is_pending_is_kept():
    """A new subscription does not overwrite a subscription waiting for its channel."""
    stream_a, stream_b = link()
    publisher, subscriber = Server(stream_a), Server(stream_b)
    bus = Bus(publisher, subscriber)
    received = {}

    def collector(name):
        return lambda payload: received.setdefault(name, payload)

    publisher.create_channel("FIRST", 1)
    publisher.create_channel("NEW", 1)
    subscriber.subscribe_to_channel("FIRST", collector("FIRST"))
    subscriber.subscribe_to_channel("LATECHAN", collector("LATECHAN"))  # Not created yet.
    bus.run()
    assert subscriber.get_number_rx_channels() == 1

    subscriber.subscribe_to_channel("NEW", collector("NEW"))
    publisher.create_channel("LATECHAN", 1)
    for _ in range(2):  # Subscriptions are requested again with each heartbeat.
        bus.advance(6000)
        bus.run()

    for name in ("FIRST", "NEW", "LATECHAN"):
        assert publisher.send_data(name, b"\x01") is True
    bus.run(5)

    assert sorted(received) == ["FIRST", "LATECHAN", "NEW"]


def test_largest_payload_is_transferred():
    """A payload of MAX_DATA_LEN bytes arrives unchanged."""
    stream_a, stream_b = link()
    publisher, subscriber = Server(stream_a), Server(stream_b)
    bus = Bus(publisher, subscriber)
    payload = bytes(index % 256 for index in range(SerialMuxProt.MAX_DATA_LEN))
    received = []

    assert publisher.create_channel("BIG", SerialMuxProt.MAX_DATA_LEN) == 1
    subscriber.subscribe_to_channel("BIG", received.append)
    bus.run()

    assert publisher.send_data("BIG", payload) is True
    bus.run(5)

    assert received == [payload]


def test_all_channels_can_be_created():
    """MAX_CHANNELS channels can be created, one more cannot."""
    server = Server(Pipe())

    for number in range(1, SerialMuxProt.MAX_CHANNELS + 1):
        assert server.create_channel(f"C{number}", 1) == number

    assert server.create_channel("ONE_MORE", 1) == 0


def test_subscription_while_synced_is_requested_immediately():
    """A subscription made while synced does not wait for the next heartbeat."""
    stream_a, stream_b = link()
    publisher, subscriber = Server(stream_a), Server(stream_b)
    bus = Bus(publisher, subscriber)

    publisher.create_channel("LED", 1)
    bus.run()
    assert subscriber.is_synced() is True

    subscriber.subscribe_to_channel("LED", print)
    bus.run(5)  # 50 ms. The next heartbeat is 5 s away.

    assert subscriber.get_number_rx_channels() == 1


def test_subscribe_while_synced_raises_stream_error():
    """A stream error while the subscription request is written is raised by the call.

    The subscription is kept and requested again with the next sync.
    """

    class FailingPipe(Pipe):
        """Stream whose write() can be made to fail."""

        fail = False

        def write(self, payload) -> int:
            if self.fail:
                raise OSError("port closed")
            return super().write(payload)

    stream_a, stream_b = Pipe(), FailingPipe()
    stream_a.peer, stream_b.peer = stream_b, stream_a
    publisher, subscriber = Server(stream_a), Server(stream_b)
    bus = Bus(publisher, subscriber)

    publisher.create_channel("LED", 1)
    bus.run()
    assert subscriber.is_synced() is True

    stream_b.fail = True

    with pytest.raises(OSError, match="port closed"):
        subscriber.subscribe_to_channel("LED", print)

    assert subscriber.is_synced() is False
    assert subscriber.get_number_rx_channels() == 0

    # The error is not raised a second time, and the next sync repeats the request.
    stream_b.fail = False
    bus.advance(5000)
    bus.run()

    assert subscriber.is_synced() is True
    assert subscriber.get_number_rx_channels() == 1


def test_subscription_name_is_validated():
    """An empty or too long channel name cannot be subscribed to."""
    server = Server(Pipe())

    with pytest.raises(ValueError):
        server.subscribe_to_channel("", print)

    with pytest.raises(ValueError):
        server.subscribe_to_channel("NAME_TOO_LONG", print)


def test_subscription_callback_must_be_callable():
    """Anything but a callable is rejected as callback."""
    server = Server(Pipe())

    with pytest.raises(TypeError):
        server.subscribe_to_channel("LED", None)


def test_subscriptions_are_limited_to_max_channels():
    """Subscribing to more channels than the server has is an error."""
    server = Server(Pipe())

    for number in range(SerialMuxProt.MAX_CHANNELS):
        server.subscribe_to_channel(f"CH{number}", print)

    with pytest.raises(RuntimeError):
        server.subscribe_to_channel("ONE_MORE", print)


def test_timestamp_larger_than_32_bit_is_accepted():
    """Timestamps wrap around like a 32 bit millisecond counter."""
    stream_a, stream_b = link()
    server_a, server_b = Server(stream_a), Server(stream_b)
    bus = Bus(server_a, server_b)

    bus.now = 2**40 + 5000
    bus.run()

    assert server_a.is_synced() is True


def test_constructor_accepts_channel_count_of_pure_python_server():
    """Server(max_configured_channels, stream) of the pure Python server still works."""
    server = Server(SerialMuxProt.MAX_CHANNELS, Pipe())

    assert server.is_synced() is False


def test_constructor_rejects_more_channels_than_built():
    """The channel count cannot exceed the compiled maximum."""
    with pytest.raises(ValueError, match="MAX_CHANNELS"):
        Server(SerialMuxProt.MAX_CHANNELS + 1, Pipe())


def test_pure_python_server_is_deprecated():
    """Creating the pure Python server warns about its deprecation."""
    with pytest.warns(DeprecationWarning, match="SerialMuxProt.Server"):
        pure_python.Server(10, Pipe())


def test_frame_delivered_in_pieces_is_received():
    """A frame is received, however many process() calls lie between its header and its payload."""
    stream, peer = link()
    server = Server(stream)
    sync = frame(0, struct.pack("<BIB10s", 0, 0x12345678, 0, b""))
    sync_rsp = frame(0, struct.pack("<BIB10s", 1, 0x12345678, 0, b""))

    stream.rx += sync[:3]
    for _ in range(SerialMuxProt.MAX_DATA_LEN + 10):
        server.process(10)
    stream.rx += sync[3:]
    server.process(10)

    assert bytes(peer.rx) == sync_rsp
    assert stream.read_requests == [3, 16]


def test_stream_is_never_asked_for_more_than_available():
    """A frame arriving in pieces is read piece by piece, never beyond the available bytes."""
    stream, peer = link()
    server = Server(stream)
    sync = frame(0, struct.pack("<BIB10s", 0, 0x12345678, 0, b""))
    sync_rsp = frame(0, struct.pack("<BIB10s", 1, 0x12345678, 0, b""))

    for piece in (sync[:2], sync[2:8], sync[8:]):
        stream.rx += piece
        server.process(10)

    assert stream.read_requests == [2, 1, 5, 11]
    assert bytes(peer.rx) == sync_rsp

################################################################################
# Main
################################################################################
