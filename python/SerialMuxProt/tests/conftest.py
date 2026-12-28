"""Shared helpers for the SerialMuxProt tests."""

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

import warnings

import pytest

import SerialMuxProt
from SerialMuxProt import server as pure_python

################################################################################
# Variables
################################################################################

MAX_CHANNELS = 10

################################################################################
# Classes
################################################################################


class Pipe:
    """One end of an in-memory link. Has the methods of the Stream interface."""

    def __init__(self) -> None:
        self.rx = bytearray()
        self.peer = None
        self.read_requests = []

    def available(self) -> int:
        """Number of bytes waiting to be read."""
        return len(self.rx)

    def read_bytes(self, length: int):
        """Read up to length bytes."""
        self.read_requests.append(length)
        data = self.rx[:length]
        del self.rx[:length]
        return len(data), data

    def write(self, payload) -> int:
        """Write the payload to the other end of the link."""
        if self.peer is not None:
            self.peer.rx += payload
        return len(payload)


class Bus:
    """Runs servers against a common clock in milliseconds."""

    def __init__(self, *servers) -> None:
        self.servers = servers
        self.now = 1000

    def run(self, cycles: int = 20, step: int = 10) -> None:
        """Process all servers for a number of cycles."""
        for _ in range(cycles):
            for server in self.servers:
                server.process(self.now)
            self.now += step

    def advance(self, milliseconds: int) -> None:
        """Let time pass without processing."""
        self.now += milliseconds


################################################################################
# Functions
################################################################################


def link():
    """Create two connected pipes."""
    side_a = Pipe()
    side_b = Pipe()
    side_a.peer = side_b
    side_b.peer = side_a
    return side_a, side_b


def frame(channel: int, payload: bytes) -> bytes:
    """Build a raw frame with a valid checksum."""
    checksum = (channel + len(payload) + sum(payload)) % 255
    return bytes([channel, len(payload), checksum]) + bytes(payload)


def make_native(stream):
    """Create the native server."""
    return SerialMuxProt.Server(stream)


def make_pure_python(stream):
    """Create the deprecated pure Python server, used as reference implementation."""
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", DeprecationWarning)
        return pure_python.Server(MAX_CHANNELS, stream)


@pytest.fixture(params=[
    pytest.param((make_native, make_native), id="native-native"),
    pytest.param((make_native, make_pure_python), id="native-pure"),
    pytest.param((make_pure_python, make_native), id="pure-native"),
])
def pair(request):
    """Publisher and subscriber servers on a common link, with at least one native server."""
    make_publisher, make_subscriber = request.param
    stream_a, stream_b = link()
    publisher = make_publisher(stream_a)
    subscriber = make_subscriber(stream_b)
    return publisher, subscriber, Bus(publisher, subscriber)

################################################################################
# Main
################################################################################
