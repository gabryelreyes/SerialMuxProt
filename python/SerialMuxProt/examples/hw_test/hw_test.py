""" Hardware test of the SerialMuxProt Python bindings against the ServerA example firmware. """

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

import argparse
import struct
import sys
import time

import serial

from SerialMuxProt import Server, Stream

################################################################################
# Variables
################################################################################

LED_CHANNEL_NAME = "LED"
""" Name of the channel of the ServerA firmware, see examples/SerialMuxChannels.h. """

LED_CHANNEL_DLC = 4
""" DLC of the LED channel: sizeof(int) on the ESP32. """

LED_SEND_PERIOD = 1000
""" Period of the LED data of the ServerA firmware in milliseconds. """

HEADER_LEN = 3
""" Length of the frame header in bytes. """

QUIET_TIME = 200
""" Time in milliseconds without a frame sent, after which the board has answered the last one. """

CLOCK_OFFSET_0XFF = 0xFF000000
""" Offset of the timestamp, which puts the byte 0xFF into every heartbeat. """

START_TIME = time.monotonic()
""" Start of the program. """

################################################################################
# Classes
################################################################################


class SerialStream(Stream):
    """
    Serial port stream, which records the traffic.
    """

    def __init__(self, port: serial.Serial) -> None:
        """ SerialStream Constructor.

        Parameters
        ----------
        port : serial.Serial
            Open serial port.
        """

        self.rx_count = 0
        self.tx_count = 0
        self.last_tx = 0
        self.traffic = []
        self.__port = port

    def available(self) -> int:
        """ Get the number of bytes available in the stream. """

        return self.__port.in_waiting

    def read_bytes(self, length: int) -> tuple[int, bytes]:
        """ Read a number of bytes from the stream. """

        data = self.__port.read(length)
        self.rx_count += len(data)
        self.traffic.append((millis(), "rx", bytes(data)))

        return len(data), data

    def write(self, payload: bytes) -> int:
        """ Write the payload to the stream. """

        self.tx_count += len(payload)
        self.last_tx = millis()
        self.traffic.append((self.last_tx, "tx", bytes(payload)))

        return self.__port.write(payload)

    def save(self, file_name: str, events: list) -> None:
        """ Save the recorded traffic and the sync events to a text file. """

        with open(file_name, "w", encoding="utf-8") as file:
            for timestamp, direction, data in self.traffic:
                text = "".join(chr(byte) if 32 <= byte < 127 else "." for byte in data)
                file.write(f"{timestamp:7d} {direction} {len(data):3d} {data.hex()}  |{text}|\n")

            file.write(f"events {events}\n")


class Report:
    """
    Collects and prints the results of the checks.
    """

    def __init__(self) -> None:
        self.__results = []

    def check(self, name: str, passed: bool, detail: str = "") -> None:
        """ Record and print the result of one check. """

        self.__results.append((name, passed))
        print(f"[{'PASS' if passed else 'FAIL'}] {name} {detail}", flush=True)

    def summary(self) -> int:
        """ Print the summary.

        Returns
        ----------
        Number of failed checks.
        """

        failed = [name for name, passed in self.__results if not passed]
        print(f"\n{len(self.__results) - len(failed)}/{len(self.__results)} passed")

        return len(failed)


################################################################################
# Functions
################################################################################


def millis() -> int:
    """ Get current program milliseconds. """

    return int((time.monotonic() - START_TIME) * 1000)


def run(server: Server, duration: int, until=None, clock=millis) -> bool:
    """ Process the server for a duration, or until a condition holds.

    Parameters
    ----------
    server : Server
        SerialMuxProt server to process.
    duration : int
        Maximum duration in milliseconds.
    until : callable
        Optional condition, which ends the processing.
    clock : callable
        Returns the timestamp in milliseconds, which is given to the server.

    Returns
    ----------
    True if the condition was met, or if the duration elapsed without a condition.
    """

    end = millis() + duration

    while millis() < end:
        server.process(clock())

        if (until is not None) and until():
            return True

        time.sleep(0.005)

    return until is None


def run_until_quiet(server: Server, stream: SerialStream, led: list, clock=millis) -> bool:
    """ Process the server until the clock given to the server can be changed.

    A change of the clock looks like a long pause to the server. It makes the next heartbeat due and
    discards a frame which is received partly. So the clock is changed only if the last heartbeat is
    answered and a frame of the board was just received completely.

    Parameters
    ----------
    server : Server
        SerialMuxProt server to process.
    stream : SerialStream
        Stream of the server.
    led : list
        Received LED frames.
    clock : callable
        Returns the timestamp in milliseconds, which is given to the server.

    Returns
    ----------
    True if the line got quiet.
    """

    led_count = len(led)

    def is_quiet() -> bool:
        nonlocal led_count

        frame_received = len(led) > led_count
        led_count = len(led)

        return frame_received and ((millis() - stream.last_tx) >= QUIET_TIME)

    return run(server, 3 * LED_SEND_PERIOD, until=is_quiet, clock=clock)


def parse_arguments() -> argparse.Namespace:
    """ Parse the command line arguments. """

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Serial port of the board, e.g. COM10 or /dev/ttyUSB0.")
    parser.add_argument("--baudrate", type=int, default=115200, help="Baudrate of the serial port.")
    parser.add_argument("--log", metavar="FILE", help="Save the traffic to a text file.")
    parser.add_argument("--no-reset", action="store_true",
                        help="Skip the desync test, which holds the board in reset through the RTS line.")

    return parser.parse_args()


def open_port(port_name: str, baudrate: int) -> serial.Serial:
    """ Open the serial port without resetting the board. """

    port = serial.Serial()
    port.port = port_name
    port.baudrate = baudrate
    port.timeout = 0.1

    # DTR and RTS drive the reset circuit of the ESP32 DevKit. Both released: the board keeps running.
    port.dtr = False
    port.rts = False
    port.open()

    # Wait for a gap between the frames of the board, then start with an empty buffer.
    time.sleep(0.3)
    port.reset_input_buffer()

    return port


def test_sync(report: Report, server: Server, stream: SerialStream, events: list) -> bool:
    """ The server syncs with the running board. """

    start = millis()
    synced = run(server, 5000, server.is_synced)

    report.check("A1 sync with the running board", synced,
                 f"after {millis() - start} ms, rx={stream.rx_count} B tx={stream.tx_count} B")
    report.check("A2 Synced callback called once", [name for _, name in events] == ["synced"], str(events))

    return synced


def test_led_data(report: Report, server: Server, events: list, led: list) -> None:
    """ The LED data of the board is received over two heartbeat periods. """

    start = millis()
    first = run(server, 15000, lambda: len(led) > 0)
    report.check("B0 first LED frame", first, f"{millis() - start} ms after the sync")

    # The parser may have delivered a backlog, measure the period afterwards.
    run(server, 2 * LED_SEND_PERIOD)
    led.clear()
    run(server, 12 * LED_SEND_PERIOD)

    payloads = [payload for _, payload in led]
    stamps = [timestamp for timestamp, _ in led]
    values = [struct.unpack("<i", payload)[0] for payload in payloads if len(payload) == LED_CHANNEL_DLC]
    gaps = [later - earlier for earlier, later in zip(stamps, stamps[1:])]

    report.check("B1 LED frames received", len(led) >= 10, f"count={len(led)}")
    report.check(f"B2 payload is bytes of DLC {LED_CHANNEL_DLC}",
                 (len(payloads) > 0) and
                 all(isinstance(payload, bytes) and (len(payload) == LED_CHANNEL_DLC) for payload in payloads))
    report.check("B3 LED state alternates between 0 and 1",
                 (len(values) > 1) and (set(values) <= {0, 1}) and
                 all(earlier != later for earlier, later in zip(values, values[1:])),
                 str(values))
    report.check(f"B4 period is {LED_SEND_PERIOD} ms",
                 (len(gaps) > 0) and all(abs(gap - LED_SEND_PERIOD) <= 100 for gap in gaps),
                 f"min={min(gaps, default=0)} max={max(gaps, default=0)} ms")
    report.check("B5 still synced after two heartbeats", server.is_synced() and (len(events) == 1), str(events))
    report.check("B6 one rx channel", server.get_number_rx_channels() == 1,
                 f"rx={server.get_number_rx_channels()}")


def test_channels(report: Report, server: Server, stream: SerialStream) -> None:
    """ A tx channel is created and used, an unknown channel is not subscribed. """

    payload = b"\x01\x02\x03\x04"
    number = server.create_channel("PY", len(payload))

    report.check("C1 create tx channel",
                 (number != 0) and (server.get_tx_channel_number("PY") == number) and
                 (server.get_number_tx_channels() == 1),
                 f"number={number}")

    tx_before = stream.tx_count
    sent = server.send_data("PY", payload)
    tx_bytes = stream.tx_count - tx_before

    report.check("C2 send data on the tx channel", (sent is True) and (tx_bytes == HEADER_LEN + len(payload)),
                 f"sent={sent} bytes={tx_bytes}")

    unknown = []
    server.subscribe_to_channel("NOPE", unknown.append)
    run(server, 2000)

    report.check("C3 unknown channel is not subscribed",
                 (server.get_number_rx_channels() == 1) and (len(unknown) == 0) and server.is_synced(),
                 f"rx={server.get_number_rx_channels()}")


def test_heartbeat_with_0xff(report: Report, server: Server, stream: SerialStream, events: list,
                             led: list) -> None:
    """ A heartbeat with the byte 0xFF in its timestamp is answered by the board. """

    event_count = len(events)

    def clock() -> int:
        return CLOCK_OFFSET_0XFF + millis()

    # The ESP32 delivers a frame with the byte 0xFF in two pieces to the firmware.
    # Every timestamp starts with 0xFF here, so every heartbeat of the server is such a frame.
    # The clock advances like the plain one, so that no received frame is discarded by a step of it.
    quiet = run_until_quiet(server, stream, led)
    run(server, 12000, clock=clock)
    quiet = run_until_quiet(server, stream, led, clock=clock) and quiet

    report.check("C4 heartbeat with 0xFF is answered",
                 quiet and server.is_synced() and (len(events) == event_count), f"quiet={quiet} {events}")


def test_desync(report: Report, server: Server, port: serial.Serial, events: list, led: list) -> None:
    """ The server desyncs while the board is held in reset and syncs again afterwards. """

    # RTS pulls the EN pin of the ESP32 DevKit low.
    port.rts = True
    start = millis()
    desynced = run(server, 15000, lambda: not server.is_synced())

    report.check("D1 desync while the board is held in reset", desynced, f"after {millis() - start} ms")
    report.check("D2 DeSynced callback called once",
                 [name for _, name in events] == ["synced", "desynced"], str(events))

    # The boot log of the ROM is garbage for the parser, the realignment takes a while.
    led.clear()
    port.reset_input_buffer()
    port.rts = False
    start = millis()
    resynced = run(server, 90000, server.is_synced)

    report.check("E1 sync again after the release", resynced, f"after {millis() - start} ms")
    report.check("E2 Synced callback called again",
                 [name for _, name in events] == ["synced", "desynced", "synced"], str(events))

    start = millis()
    resumed = run(server, 30000, lambda: len(led) >= 3)
    values = [struct.unpack("<i", payload)[0] for _, payload in led if len(payload) == LED_CHANNEL_DLC]

    report.check("E3 LED data resumes", resumed, f"after {millis() - start} ms, values={values}")


def main() -> int:
    """ The program entry point function.

    Returns
    ----------
    Number of failed checks.
    """

    arguments = parse_arguments()
    report = Report()
    port = open_port(arguments.port, arguments.baudrate)
    stream = SerialStream(port)
    server = Server(stream)
    events = []  # (timestamp, name)
    led = []     # (timestamp, payload)

    server.register_on_synced_callback(lambda: events.append((millis(), "synced")))
    server.register_on_desynced_callback(lambda: events.append((millis(), "desynced")))
    server.subscribe_to_channel(LED_CHANNEL_NAME, lambda payload: led.append((millis(), payload)))

    if test_sync(report, server, stream, events):
        test_led_data(report, server, events, led)
        test_channels(report, server, stream)
        test_heartbeat_with_0xff(report, server, stream, events, led)

        if not arguments.no_reset:
            test_desync(report, server, port, events, led)

    port.close()

    if arguments.log is not None:
        stream.save(arguments.log, events)

    return report.summary()

################################################################################
# Main
################################################################################


if __name__ == "__main__":
    sys.exit(main())
