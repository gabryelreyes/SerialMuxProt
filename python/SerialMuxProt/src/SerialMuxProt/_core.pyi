"""Type information of the native module SerialMuxProt._core."""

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

from typing import Any, Callable, overload

MAX_CHANNELS: int
MAX_DATA_LEN: int
CHANNEL_NAME_MAX_LEN: int

class Server:
    """SerialMuxProt Server. Wraps the C++ library."""

    @overload
    def __init__(self, stream: Any) -> None: ...
    @overload
    def __init__(self, max_configured_channels: int, stream: Any) -> None: ...
    def process(self, current_timestamp: int) -> None: ...
    def send_data(self, channel_name: str, payload: bytes | bytearray | memoryview) -> bool: ...
    def create_channel(self, name: str, dlc: int) -> int: ...
    def subscribe_to_channel(self, name: str, callback: Callable[[bytes], Any]) -> None: ...
    def get_tx_channel_number(self, channel_name: str) -> int: ...
    def is_synced(self) -> bool: ...
    def get_number_tx_channels(self) -> int: ...
    def get_number_rx_channels(self) -> int: ...
    def register_on_synced_callback(self, callback: Callable[[], Any]) -> None: ...
    def register_on_desynced_callback(self, callback: Callable[[], Any]) -> None: ...
