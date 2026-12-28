# Examples

## serial

Subscribes to the `LED` channel of a board over a serial port and prints the received payloads.

## hw_test

Hardware test of the Python bindings against a board, which runs the [ServerA](../../../examples/ServerA/main.cpp) example firmware.

### Setup

- Flash the ServerA example onto an ESP32 DevKit, see the [examples of the library](../../../examples/README.md).
- Install the Python package and pyserial:

```bash
pip install .
pip install pyserial
```

### Run

```bash
python python/SerialMuxProt/examples/hw_test/hw_test.py COM10
```

The exit code is the number of failed checks.

| Argument | Description |
| - | - |
| `port` | Serial port of the board. |
| `--baudrate` | Baudrate of the serial port. Default: 115200. |
| `--log FILE` | Save the traffic with timestamps to a text file. |
| `--no-reset` | Skip the desync test. |

### Checks

| Checks | Description |
| - | - |
| A | The server syncs with the running board. |
| B | The `LED` data is received as `bytes` with the DLC and the period of the firmware. The server stays synced over two heartbeats. |
| C | A tx channel is created and data is sent. A channel unknown to the board is not subscribed. A heartbeat with the byte `0xFF` in its timestamp is answered. The ESP32 delivers such a frame in two pieces to the firmware. |
| D | The server desyncs while the board is held in reset. |
| E | The server syncs again after the reset is released and the `LED` data resumes. |

The desync test holds the board in reset through the RTS line of the serial port, as wired on the ESP32 DevKit boards. Use `--no-reset` with other boards.
