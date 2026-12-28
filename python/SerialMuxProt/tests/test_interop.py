"""Protocol tests between two servers. The pure Python server acts as reference implementation."""

# MIT License
#
# Copyright (c) 2023 - 2026 Gabryel Reyes <gabryelrdiaz@gmail.com>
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

import struct

import SerialMuxProt

################################################################################
# Functions
################################################################################


def test_servers_sync(pair):
    """Both servers reach the synced state."""
    publisher, subscriber, bus = pair

    assert publisher.is_synced() is False
    assert subscriber.is_synced() is False

    bus.run()

    assert publisher.is_synced() is True
    assert subscriber.is_synced() is True


def test_subscriber_receives_published_payload(pair):
    """Data sent on a channel reaches the callback of the subscriber."""
    publisher, subscriber, bus = pair
    received = []

    assert publisher.create_channel("LED", 4) == 1
    subscriber.subscribe_to_channel("LED", received.append)
    bus.run()

    assert subscriber.get_number_rx_channels() == 1
    assert publisher.send_data("LED", struct.pack("<HH", 7, 9)) is True
    bus.run(5)

    assert [bytes(payload) for payload in received] == [struct.pack("<HH", 7, 9)]


def test_channels_are_numbered_in_creation_order(pair):
    """Channel numbers start at 1 and are found by name."""
    publisher, _, _ = pair

    assert publisher.get_number_tx_channels() == 0
    assert publisher.create_channel("FIRST", 1) == 1
    assert publisher.create_channel("SECOND", 2) == 2
    assert publisher.get_number_tx_channels() == 2
    assert publisher.get_tx_channel_number("SECOND") == 2
    assert publisher.get_tx_channel_number("UNKNOWN") == 0


def test_invalid_channels_are_not_created(pair):
    """Channel creation returns 0 for an invalid name or payload length."""
    publisher, _, _ = pair

    assert publisher.create_channel("", 1) == 0
    assert publisher.create_channel("NAME_TOO_LONG", 1) == 0
    assert publisher.create_channel("ZERO", 0) == 0
    assert publisher.create_channel("TOO_BIG", max(SerialMuxProt.MAX_DATA_LEN, 32) + 1) == 0
    assert publisher.get_number_tx_channels() == 0


def test_send_before_sync_is_rejected(pair):
    """Nothing is sent while the servers are not synced."""
    publisher, _, _ = pair

    publisher.create_channel("LED", 1)

    assert publisher.send_data("LED", b"\x01") is False


def test_send_with_wrong_payload_length_is_rejected(pair):
    """The payload must have the length the channel was created with."""
    publisher, _, bus = pair

    publisher.create_channel("LED", 4)
    bus.run()

    assert publisher.send_data("LED", b"\x01\x02") is False


def test_send_on_unknown_channel_is_rejected(pair):
    """Sending on a channel which was not created fails."""
    publisher, _, bus = pair

    bus.run()

    assert publisher.send_data("UNKNOWN", b"\x01") is False

################################################################################
# Main
################################################################################
