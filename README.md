# Serial Multiplexer Protocol (SerialMuxProt)

Communication Protocol based on Streams. Uses Multiplexing to differentiate data channels.
It is originally being developed for the communication between the [RadonUlzer](https://github.com/BlueAndi/RadonUlzer) and the [DroidControlShip](https://github.com/BlueAndi/DroidControlShip) projects.

## Table of Contents

- [Installation](#installation)
- [Network Architecture](#network-architecture)
- [Frame](#frame)
- [Control Channel](#control-channel-channel-0)
  - [SYNC](#sync)
  - [SYNC_RSP](#sync)
  - [SCRB](#scrb)
  - [SCRB_RSP](#scrb)
- [Internal Architecture](#internal-architecture)
- [SerialMuxChannels](#serialmuxchannels)
- [Maximum Data Length](#maximum-data-length)
- [Sending the Header Separately](#sending-the-header-separately)
- [Receive Timeout](#receive-timeout)
- [Python Server](#python-server)

---

## Installation

- Using PlatformIO CLI:

```bash
pio pkg install --library "gabryelreyes/SerialMuxProt@^2.0.0"
```

- Adding library to `lib_deps` manually:

```ini
lib_deps =
    gabryelreyes/SerialMuxProt@^2.0.0
```

### Python Installation

The Python package wraps the C++ library with [pybind11](https://github.com/pybind/pybind11).

- Install the package from PyPI. Wheels are provided for Windows, Linux and macOS, so no compiler is needed:

```bash
pip install SerialMuxProt
```

Installing from source compiles the native module, so CMake and a C++14 compiler are required. This is needed for other limits than the default ones, or on a platform without a wheel. On Windows, MinGW-w64 is the default compiler: `gcc` and `mingw32-make` must be in the `PATH`.

- Install the package from the root of the repository using `pip`:

```bash
pip install .
```

- The number of channels and the maximum data length are fixed at build time. The defaults are 255 channels and 251 bytes, the maxima of the protocol, so that the module works with every firmware configuration. Other values can be set:

```bash
pip install . -C cmake.define.SMP_MAX_CHANNELS=20 -C cmake.define.SMP_MAX_DATA_LEN=36
```

- Another CMake generator can be selected, for example on Windows without MinGW:

```bash
pip install . -C cmake.args="-GNinja"
```

## Network Architecture

- Server-Client Architecture
- One-to-one. One Server to one client.

---

## Frame

The Protocol sends and received Frames of the following form:

```cpp
/** Data container of the Frame Fields */
typedef union _Frame
{
    /** Frame Fields */
    struct _Fields
    {
        /** Header */
        union _Header
        {
            /** Header Fields Struct */
            struct _HeaderFields
            {
                /** Channel ID */
                uint8_t m_channel;

                /** Channel DLC */
                uint8_t m_dlc;

                /** Frame Checksum */
                uint8_t m_checksum;

            } __attribute__((packed)) headerFields; /**< Header Fields */

            /** Raw Header Data*/
            uint8_t rawHeader[HEADER_LEN];

        } __attribute__((packed)) header; /**< Header */

        /** Payload */
        struct _Payload
        {
            /** Data of the Frame */
            uint8_t m_data[MAX_DATA_LEN];

        } __attribute__((packed)) payload; /**< Payload */

    } __attribute__((packed)) fields; /**< Frame Fields */

    /** Raw Frame Data */
    uint8_t raw[MAX_FRAME_LEN] = {0U};

} __attribute__((packed)) Frame; /**< Frame */
```

### Header

#### Channel Field

- Length: 1 Byte.
- Channel on which the data is being sent.
- [Channel 0](#control-channel-channel-0) is reserved for the server.
- Channels 1 to 255 are "Data Channels".
- The Application can publish or subscribe to any of these channels using the channel's name.
- Client suscribes to a channel using [Channel 0](#control-channel-channel-0).

#### Data Length Code (DLC) Field

- Contains the size of the payload contained by the frame.

#### Checksum Field

- checksum = sum(Channel + DLC + Data Bytes) % UINT8_MAX

### Payload Field

- Data Length: Set by the DLC Field.
- Contains Application Data Bytes.

---

## Control Channel (Channel 0)

- Control Channel: Exchange of Commands. Can not be used to send data.
- Channel 0 has no **external** Callback. The state of the server can be polled by the application through getter functions ( or similar depending on the implementation).
- D0 (Data Byte 0) is used as a Command Byte. Defines the command that is being sent.
- Even-number *Commands* in D0 are used as Commands, while uneven-number *Commands* are used as the response to the immediately previous (n-1) command.

### SYNC

- D0 = 0x00
- Server sends SYNC Command with current timestamp.
- Client responds with [SYNC_RSP](#sync).
- Server can calculate Round-Trip-Time.
- SYNC Package must be sent periodically depending on current [State](#state-machine). The period is also used as a timeout for the previous SYNC.
- Used as a "Heartbeat" or "keep-alive" by the client.

### SYNC_RSP

- D0 = 0x01
- Client Response to [SYNC](#sync).
- Data Payload is the same timestamp as in SYNC Command.

### SCRB

- D0 = 0x02
- Client sends the name of the channel it wants to suscribe to.
- Server responds with the number and the name of the requested channel, if it is found and valid. If the channel is not found, the response has channel number = 0.

### SCRB_RSP

- D0 = 0x03
- Server Response to [SCRB](#scrb).
- Channel Number on Data Byte 1 (D1).
- Channel Name on the following bytes

---

## Internal Architecture

### Data

- Information is sent directly from application to the Serial Driver. No queueing or buffering.
- A Frame has a maximum of 254 Bytes: 3 Bytes of Header and up to 251 Bytes of Payload.

### Channels

```cpp
/**
 * Channel Definition.
 */
struct Channel
{
    char            m_name[CHANNEL_NAME_MAX_LEN]; /**< Name of the channel. */
    uint8_t         m_dlc;                        /**< Payload length of channel */
    ChannelCallback m_callback;                   /**< Callback to provide received data to the application. */

    /**
     * Channel Constructor.
     */
    Channel() : m_name{0U}, m_dlc(0U), m_callback(nullptr)
    {
    }
};
```

- Channel has 3 members: Name, DLC, and callback function.

### Channel Creation and Subscription

![CreateSubscribeSequence](http://www.plantuml.com/plantuml/proxy?cache=no&src=https://raw.githubusercontent.com/gabryelreyes/SerialMuxProt/main/doc/SubscribeSequence.puml)

#### Channel Creation

- Application initializes a channel with a name and a DLC, protocol looks for a free channel number and returns its channel number to the application.
- If no channel is free, it returns 0 as it is an invalid Data Channel.

#### Channel Subscription

- Application can subscribe to a remote data channel by its name and a callback to the function that must be called when data is received in said channel.
- Function has no return value, as the response from the server is asynchron.

### Callback

```cpp
/**
 * Channel Notification Prototype Callback.
 * Provides the received data in the respective channel to the application.
 *
 * @param[in] payload       Received data.
 * @param[in] payloadSize   Size of the received data.
 * @param[in] userData      User data provided by the application.
 */
typedef void (*ChannelCallback)(const uint8_t* payload, const uint8_t payloadSize, void* userData);
```

- Callback passes only a pointer to the received Buffer. Data must be copied by application.
- Memory is freed by the protocol after the callback is done.
- DLC is passed as payloadSize to the application.
- The `userData` pointer specified in the constructor is passed to the application.

### State Machine

#### Out-of-Sync

- Client is disconnected/does not respond to SYNC Command.
- No external data is sent in this state.
- SYNC Period set to 1 second.

#### Synced

- Client is connected and responds to SYNC Commands.
- SYNC Period set to 5 seconds.

### Event Callbacks

It is possible to register `EventCallback` callbacks for the Synced and DeSynced events. These will be called once an event is triggered to notify the user.

Each callback is called once per change of the state: the Synced callback when the server changes from Out-of-Sync to Synced, the DeSynced callback when it changes from Synced to Out-of-Sync. A callback registered while the server is already in that state is called with the next change.

```cpp
/**
 * Event Notification Prototype Callback.
 * Provides a notification to the application on the event it is registered to.
 *
 * @param[in] userData  User data provided by the application.
 */
typedef void (*EventCallback)(void* userData);

/* Called on Sync. */
bool registerOnSyncedCallback(EventCallback callback);

/* Called on DeSync. */
bool registerOnDeSyncedCallback(EventCallback callback);
```

---

## SerialMuxChannels

The `SerialMuxChannels.h` file should be used to define the structures and channel information to be shared between two instances of the SerialMuxServer.
This file defines the Channel Names, DLCs, and the data structures of the payloads.
It is important to note that the structs must include the `packed` attribute in order to ensure the access to the data correctly.
A sample file can be found in [here](examples/SerialMuxChannels.h).

---

## Maximum Data Length

Per default, the `MAX_DATA_LEN` is set in `src\SerialMuxProtCommon.hpp` to a reasonable value of 32 bytes. If your application requires a larger frame size, you can redefine this variable using compiler defines. The maximum is 251 bytes.

```bash
-DMAX_DATA_LEN=100
```

---

## Sending the Header Separately

Per default, a frame is copied into a buffer and written to the stream with one call of `write()`. With the following compiler define, the header and the payload are written with two calls of `write()` instead. The payload is then written directly from the buffer of the application, which saves the copy of the payload and the memory of a frame on the stack.

```bash
-DSMP_SEND_HEADER_SEPARATELY=1U
```

- Use it only if the performance is needed and the stream may split a frame, as a UART or USB CDC does.
- Do not use it for streams which send every write as one packet or message, e.g. UDP.
- If the stream takes the header but not the payload, the header alone is on the stream. `sendData()` returns `false` in this case. The other side discards the incomplete frame, and can lose the following frame with it.
- The bytes on the stream are the same in both cases. Both sides can use different settings.

---

## Receive Timeout

A frame may reach the stream in several pieces. An incomplete frame is discarded `SMP_RX_FRAME_TIMEOUT` milliseconds after the call of `process()` which read its first byte. The default in `src\SerialMuxProtCommon.hpp` is 100 ms. It can be redefined using compiler defines:

```bash
-DSMP_RX_FRAME_TIMEOUT=300
```

- The timeout must be longer than the transmission time of the longest frame plus the period of `process()`. Example: a frame of 254 bytes takes 265 ms at 9600 baud and 22 ms at 115200 baud.
- The timeout must be below 1000 ms, the period of the heartbeat of an unsynced server.
- The timestamp given to `process()` must advance, otherwise an incomplete frame is never discarded.
- After a pause on the stream which is longer than the timeout plus the period of `process()`, the next byte is taken as the start of a frame.

---

## Python Server

`SerialMuxProt.Server` is the C++ server of this library, wrapped for Python. See [Python Installation](#python-installation).

```python
import time
from SerialMuxProt import Server


class Robot:
    def __init__(self, stream):
        self.smp = Server(stream)
        self.smp.create_channel("LED", 1)
        self.smp.subscribe_to_channel("STATUS", self.on_status)
        self.smp.register_on_synced_callback(self.on_synced)

    def on_status(self, payload: bytes) -> None:
        print(payload.hex())

    def on_synced(self) -> None:
        self.smp.send_data("LED", b"\x01")


robot = Robot(stream)

while True:
    robot.smp.process(round(time.monotonic() * 1000))
```

- The stream is any object with the methods `available()`, `read_bytes(length)` and `write(payload)`, for example a class derived from `SerialMuxProt.Stream`. The server keeps a reference to it.
- Callbacks are any Python callable, including bound methods and lambdas. No user data pointer is needed.
- Channel callbacks receive the payload as `bytes` with the length of the channel.
- Exceptions raised by the stream or by a callback are raised by `process()`, or by `send_data()` for the frame it writes.
- If the server is synced, `subscribe_to_channel()` writes the subscription request to the stream and raises the exception of the stream. The subscription is kept and requested again with the next sync.
- `subscribe_to_channel()` raises `ValueError` for an invalid channel name and `RuntimeError` if all subscriptions are in use. `create_channel()` returns 0 if the channel cannot be created.
- `SerialMuxProt.MAX_CHANNELS` and `SerialMuxProt.MAX_DATA_LEN` are the limits the module was built with.
- `Server(max_configured_channels, stream)` is accepted for compatibility with the pure Python server, as long as the channel count does not exceed `MAX_CHANNELS`.

The pure Python server `SerialMuxProt.server.Server` is deprecated and will be removed.

### Python Tests

```bash
pip install ".[test]"
pytest
```
