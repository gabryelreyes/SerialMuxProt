# Time-Based Receive Timeout Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A frame which reaches the stream in several pieces is received, and an incomplete frame is discarded after a time in milliseconds instead of after a number of `process()` calls.

**Architecture:** `processRxData()` gets the timestamp of `process()`. It reads whatever is available, up to the bytes the current frame still needs, and remembers the timestamp of the call which read the first byte of the frame. A frame which is still incomplete `SMP_RX_FRAME_TIMEOUT` milliseconds later is discarded, including a partial header. The change is internal to `SerialMuxProtServer`. The Python module gets it through the same header.

**Tech Stack:** C++11 header-only library, PlatformIO + Unity (`pio test --environment native`), pybind11, pytest, pyserial for the hardware test.

**Spec:** No separate spec document. The section "Design" below is the spec. It is a proposal of the planning session of 2026-12-28 and needs the confirmation of the maintainer.

## Design

### Problem, as measured on 2026-12-28 with an ESP32 DevKit and the ServerA example

1. The Arduino core of the ESP32 hands a frame to `Serial` in two pieces whenever the frame contains the byte `0xFE` or `0xFF`. An echo sketch reported `[19]` for a frame without these bytes, `[5][14]` with `0xFE` and `[4][15]` with `0xFF`. The second piece followed about 1.3 ms later. `Serial.setRxTimeout(20)` did not change this.
2. `MAX_RX_ATTEMPTS` counts calls of `process()`. With `MAX_DATA_LEN` 32 the limit is 35 calls. The loop of the ESP32 makes more than 35 calls in 1.3 ms, so the header is dropped before the payload arrives.
3. The late payload is then parsed as headers. One or two bytes stay in the stream, because a header is only read once 3 bytes are available. They shift the next frames, which are dropped as well.
4. Result: of 14 SYNC frames sent 3 times each, the 8 containing `0xFE` or `0xFF` were never answered, the 6 others always. A heartbeat with the timestamp 11006 (`0x2AFE`) or 11007 (`0x2AFF`) is such a frame. It desynced the Python server in 3 of 11 sessions which lasted 25 s or longer.
5. The same applies to any stream which delivers a frame in pieces: a frame written with two calls of `write()` from a PC was dropped as well. This affects `SMP_SEND_HEADER_SEPARATELY` of the branch `feature/send_performance`.

### Behavior

1. R1: A frame is received no matter how many calls of `process()` lie between its bytes, if it is complete less than `SMP_RX_FRAME_TIMEOUT` milliseconds after the call which read its first byte.
2. R2: An incomplete frame is discarded by the first call of `process()` whose timestamp is `SMP_RX_FRAME_TIMEOUT` milliseconds or more after the call which read its first byte. This includes a partial header of 1 or 2 bytes.
3. R3: The available bytes are read before the timeout is evaluated. A frame whose bytes have arrived is received, even if `process()` is called less often than the timeout.
4. R4: A header with a DLC of 0 or above `MAX_DATA_LEN` is discarded immediately, as today.
5. R5: At most one frame is handled per call of `process()`, as today.
6. R6: The time difference is calculated with `uint32_t` arithmetic, so the wrap of the timestamp does not matter.
7. R7: `readBytes()` of the stream is never asked for more bytes than `available()` returned in the same call. It may now be asked for a part of the header or of the payload.

### Decisions

1. Name and default: `SMP_RX_FRAME_TIMEOUT`, 100, in milliseconds, guarded by `#ifndef` like `SMP_SEND_HEADER_SEPARATELY`.
2. Why 100: the longest frame of 254 bytes takes 22 ms at 115200 baud, and a frame of 35 bytes takes 36 ms at 9600 baud. 100 ms leaves room for the period of `process()`. It is far below the heartbeat period of 1000 ms, so a discarded frame is gone before the next heartbeat of the other side arrives.
3. A slow link with long frames needs a higher value: 254 bytes take 265 ms at 9600 baud. The README states the rule: transmission time of the longest frame plus the period of `process()`.
4. `MAX_RX_ATTEMPTS` stays defined and is no longer used. Removing it would change the public macros.
5. The pure Python server `server.py` is deprecated and is not changed.
6. Not part of this plan: a CMake option for the timeout of the Python module, the timeout as a Python constant, and a frame delimiter. Garbage without a pause of `SMP_RX_FRAME_TIMEOUT` can still keep the parser misaligned.

### Algorithm of `processRxData(currentTimestamp)`

```text
expected = remaining bytes of the header, or of the payload if the header is complete
read min(expected, available) bytes
    if this read stores the first byte of the frame: m_rxStartTimestamp = currentTimestamp
if the header was completed by this read:
    if the DLC is 0 or above MAX_DATA_LEN: clear the buffer, return
    read min(DLC, available) bytes
if the frame is complete: check the checksum, call the callback, clear the buffer, return
if (0 < m_receivedBytes) and ((currentTimestamp - m_rxStartTimestamp) >= SMP_RX_FRAME_TIMEOUT):
    clear the buffer
```

## Global Constraints

1. No public signature or type of `src/SerialMuxProtServer.hpp` and `src/SerialMuxProtCommon.hpp` changes. No macro is removed or renamed. `SMP_RX_FRAME_TIMEOUT` is the only added macro.
2. Every behavior change gets a test which is seen failing before the change.
3. Commit messages follow Conventional Commits 1.0.0. No attribution lines of any kind.
4. MinGW-w64 is the default compiler on Windows.
5. Text files are stored with CRLF line endings (`.gitattributes`). Source lines are at most 120 characters (`.clang-format`).
6. Nothing is pushed by an agent.
7. C++ tests run with `pio test --environment native`. Python tests run with `pip install ".[test]"` followed by `pytest`, from the repository root. On the machine of the maintainer PlatformIO is `~/.platformio/penv/Scripts/pio.exe`.
8. Branch: `fix/rx_frame_timeout` from `feature/hardware_test`, which contains `hw_test.py`.

## Review Focus

1. `process()` called less often than the timeout while the bytes have already arrived: the frame is expected to be received, not discarded. Pinned in Task 1 by `testRxAvailableBytesAreReadBeforeTimeout`.
2. One or two stale bytes in front of a frame, e.g. after a glitch on the line: they are expected to be gone after a pause, so the next frame is received. Pinned in Task 1 by `testRxPartialHeaderIsDiscardedAfterTimeout`.
3. A frame which arrives while the timestamp wraps from `0xFFFFFFFF` to 0: it is expected to be received, and an incomplete one to be discarded on time. Pinned in Task 1 by `testRxTimeoutAcrossTimestampWrap`.
4. A caller which passes the same timestamp to every `process()`: a frame in pieces is expected to be received. An incomplete frame is never discarded in this case, which the README states. Pinned in Task 1 by `testRxFrameSplitAfterHeader`, which uses one timestamp for all calls.
5. A frame which takes as long as the timeout: 1 ms below it is expected to be received, at the timeout it is discarded. Pinned in Task 1 by `testRxIncompletePayloadIsDiscardedAfterTimeout`.

---

## File Map

| File | Task | Responsibility of the change |
|------|------|------------------------------|
| `src/SerialMuxProtCommon.hpp` | 1 | `SMP_RX_FRAME_TIMEOUT`, its compile-time check, note on `MAX_RX_ATTEMPTS` |
| `src/SerialMuxProtServer.hpp` | 1 | `process`, `processRxData`, `clearLocalRxBuffers`, `m_rxStartTimestamp` |
| `test/test_SerialMuxProt/test_SerialMuxProt.cpp` | 1 | unit tests of the receive timeout |
| `python/SerialMuxProt/tests/test_native_server.py` | 1 | a frame in pieces through the binding |
| `README.md` | 1 | compiler switch `SMP_RX_FRAME_TIMEOUT` |
| `python/SerialMuxProt/examples/hw_test/hw_test.py` | 2 | check with `0xFF` in the heartbeat |
| `python/SerialMuxProt/examples/README.md` | 2 | description of the new check |

---

### Task 1: Receive timeout of the library

**Files:**
- Modify: `src/SerialMuxProtCommon.hpp` (macros around `MAX_RX_ATTEMPTS`, line 98)
- Modify: `src/SerialMuxProtServer.hpp` (`process` line 113, `processRxData` line 485, `clearLocalRxBuffers` line 583, member `m_rxAttempts` line 842)
- Modify: `README.md` (after the paragraph on `MAX_DATA_LEN`, line 290)
- Test: `test/test_SerialMuxProt/test_SerialMuxProt.cpp`
- Test: `python/SerialMuxProt/tests/test_native_server.py`

**Interfaces:**
- Produces: macro `SMP_RX_FRAME_TIMEOUT` (milliseconds, default `(100U)`), private `void processRxData(const uint32_t currentTimestamp)`, private member `uint32_t m_rxStartTimestamp`.

The C++ tests use `SerialMuxProtServer<1U>` on `gTestStream` and these two frames:

```cpp
/* SYNC with the timestamp 0x12345678 and the SYNC_RSP which answers it. */
static const uint8_t syncFrame[controlChannelFrameLength]    = {0x00, 0x10, 0x25, 0x00, 0x78, 0x56, 0x34, 0x12};
static const uint8_t syncRspFrame[controlChannelFrameLength] = {0x00, 0x10, 0x26, 0x01, 0x78, 0x56, 0x34, 0x12};
```

"Answered" means: `gTestStream.flushOutputBuffer()` before the call of `process()`, and `TEST_ASSERT_EQUAL_UINT8_ARRAY(syncRspFrame, gTestStream.m_outputBuffer, controlChannelFrameLength)` after it. Each test starts with `gTestStream.flushInputBuffer()`. Timestamps stay below 1000, except in the wrap test, so that no heartbeat is written in the call which is expected to answer.

- [ ] **Step 1: Write the failing C++ tests**

Add the prototypes, the `RUN_TEST` lines and these tests:

1. `testRxFrameSplitAfterHeader`: push `syncFrame[0..2]`. Call `process(10U)` 100 times. Push `syncFrame[3..18]`. `process(10U)` is answered.
2. `testRxFrameSplitAtEveryPosition`: for `split` from 1 to 18, with a new server each: push the first `split` bytes, call `process(10U)` 100 times, push the rest. `process(11U)` is answered.
3. `testRxIncompletePayloadIsDiscardedAfterTimeout`:
   1. Kept below the timeout: push the first 10 bytes, `process(10U)`, `process(10U + SMP_RX_FRAME_TIMEOUT - 1U)`, push the other 9 bytes. `process(10U + SMP_RX_FRAME_TIMEOUT - 1U)` is answered.
   2. Discarded at the timeout, with a new server: push the first 10 bytes, `process(10U)`, `process(10U + SMP_RX_FRAME_TIMEOUT)`, push the complete `syncFrame`. `process(11U + SMP_RX_FRAME_TIMEOUT)` is answered.
4. `testRxPartialHeaderIsDiscardedAfterTimeout`: push the 2 bytes `{0x00, 0x10}`, `process(10U)`, `process(10U + SMP_RX_FRAME_TIMEOUT)`, push the complete `syncFrame`. `process(11U + SMP_RX_FRAME_TIMEOUT)` is answered.
5. `testRxAvailableBytesAreReadBeforeTimeout`: push `syncFrame[0..2]`, `process(10U)`, push `syncFrame[3..18]`. `process(10U + (5U * SMP_RX_FRAME_TIMEOUT))` is answered.
6. `testRxTimeoutAcrossTimestampWrap`, with `start = UINT32_MAX - 5U`:
   1. Received: push `syncFrame[0..2]`, `process(start)`, push `syncFrame[3..18]`. `process(start + 10U)` is answered.
   2. Discarded, with a new server: push the first 10 bytes, `process(start)`, `process(start + SMP_RX_FRAME_TIMEOUT)`, push the complete `syncFrame`. `process(start + SMP_RX_FRAME_TIMEOUT + 1U)` is answered.

Tests 3 to 6 need `#ifndef SMP_RX_FRAME_TIMEOUT` / `#define SMP_RX_FRAME_TIMEOUT (100U)` at the top of the test file until Step 5 defines the macro, so that the file compiles and the tests fail by their assertions. Remove these lines in Step 5.

- [ ] **Step 2: Write the failing Python test**

```python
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
```

The last assertion pins R7 for this case: the header and the payload are each read with one request.

- [ ] **Step 3: Run the C++ tests to verify they fail**

Run: `pio test --environment native`
Expected: FAIL in `testRxFrameSplitAfterHeader`, `testRxFrameSplitAtEveryPosition` (from `split` 3), `testRxIncompletePayloadIsDiscardedAfterTimeout` (part 2), `testRxPartialHeaderIsDiscardedAfterTimeout` and `testRxTimeoutAcrossTimestampWrap` (part 2). `testRxAvailableBytesAreReadBeforeTimeout` passes already and guards R3.

- [ ] **Step 4: Run the Python test to verify it fails**

Run: `pip install ".[test]"` then `pytest -k test_frame_delivered_in_pieces_is_received`
Expected: FAIL, `peer.rx` is empty.

- [ ] **Step 5: Add `SMP_RX_FRAME_TIMEOUT` to `src/SerialMuxProtCommon.hpp`**

```cpp
#ifndef SMP_RX_FRAME_TIMEOUT
/**
 * Time in milliseconds after which an incomplete frame is discarded.
 * It starts with the call of process() which reads the first byte of the frame.
 * It must be longer than the transmission of the longest frame plus the period of process().
 */
#define SMP_RX_FRAME_TIMEOUT (100U)
#endif /* SMP_RX_FRAME_TIMEOUT */

static_assert((0U < SMP_RX_FRAME_TIMEOUT) && (HEATBEAT_PERIOD_UNSYNCED > SMP_RX_FRAME_TIMEOUT),
              "SMP_RX_FRAME_TIMEOUT must be above 0 and below HEATBEAT_PERIOD_UNSYNCED.");
```

Change the comment of `MAX_RX_ATTEMPTS` to: `Not used anymore, see SMP_RX_FRAME_TIMEOUT. Kept for compatibility.`

- [ ] **Step 6: Implement `void processRxData(const uint32_t currentTimestamp)` in `src/SerialMuxProtServer.hpp`**

Follow the algorithm of the section "Design". `process()` passes its timestamp. Replace the member `uint8_t m_rxAttempts` by `uint32_t m_rxStartTimestamp`, initialized with `0U`. `clearLocalRxBuffers()` resets `m_receivedBytes` only.

- [ ] **Step 7: Run all tests to verify they pass**

Run: `pio test --environment native`
Expected: all tests pass, including the 16 existing ones.

Run: `pip install ".[test]"` then `pytest`
Expected: all tests pass.

- [ ] **Step 8: Run the static analysis**

Run: `pio check --environment native --fail-on-defect=medium --fail-on-defect=high`
Expected: no defect of medium or high severity.

- [ ] **Step 9: Document the switch in `README.md`**

Add a paragraph after the one on `MAX_DATA_LEN`: the name, the default of 100 ms, the build flag `-DSMP_RX_FRAME_TIMEOUT=300`, the rule "transmission time of the longest frame plus the period of `process()`" with the example of 254 bytes at 9600 baud (265 ms), and the note that the timestamp given to `process()` must advance for an incomplete frame to be discarded.

- [ ] **Step 10: Commit**

```bash
git add src test/test_SerialMuxProt/test_SerialMuxProt.cpp python/SerialMuxProt/tests/test_native_server.py README.md
git commit -m "fix: discard an incomplete frame after a time instead of after a number of calls"
```

### Task 2: Hardware check with `0xFF` in the heartbeat

Needs an ESP32 DevKit on a serial port, `<PORT>` below. On the machine of the maintainer it is `COM10`. The board runs the ServerA example built before Task 1 when the task starts.

**Files:**
- Modify: `python/SerialMuxProt/examples/hw_test/hw_test.py`
- Modify: `python/SerialMuxProt/examples/README.md` (table "Checks")

**Interfaces:**
- Consumes: `run(server, duration, until)`, `Report.check()` and `millis()` of `hw_test.py`, the library of Task 1.
- Produces: `run(server, duration, until=None, clock=millis)`, `test_heartbeat_with_0xff(report, server, events)`.

- [ ] **Step 1: Add the check**

`run()` gets the parameter `clock`, a callable which returns the timestamp for `process()`. `test_heartbeat_with_0xff()` runs the server for 12000 ms with `clock=lambda: millis() | 0xFF`, so that every heartbeat of the server carries `0xFF` in its timestamp. Afterwards it sleeps 0.3 s, so that the plain clock is past the last timestamp. Check `C4 heartbeat with 0xFF is answered`: `server.is_synced()` and no event was added during the 12000 ms. `main()` calls it after `test_channels()`.

- [ ] **Step 2: Run it against the firmware without Task 1 to verify it fails**

Run: `python python/SerialMuxProt/examples/hw_test/hw_test.py <PORT>`
Expected: `[FAIL] C4 heartbeat with 0xFF is answered`, with a `desynced` event.

- [ ] **Step 3: Build and flash ServerA with Task 1**

```bash
pio ci examples/ServerA/main.cpp --lib . --lib examples/SerialMuxChannels.h -c platformio.ini -e esp32dev --keep-build-dir --build-dir <BUILD_DIR>
pio run -d <BUILD_DIR> -e esp32dev -t upload --upload-port <PORT>
```

Expected: `SUCCESS` for both commands.

- [ ] **Step 4: Run the hardware test 3 times**

Run: `python python/SerialMuxProt/examples/hw_test/hw_test.py <PORT>`
Expected: 18/18 passed in each run.

- [ ] **Step 5: Commit**

```bash
git add python/SerialMuxProt/examples
git commit -m "test: check a heartbeat with 0xFF in the hardware test"
```
