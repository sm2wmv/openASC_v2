# openASC Configurator v2

The Configurator now uses Qt 6 SerialPort with one outstanding request at a time.
It can load INI files, program successive boxes without restarting, and read a
box's stored configuration into the GUI. File > Save then saves those values to
an INI file. It does not flash firmware.

## Use

1. Put the openASC front panel in configuration mode and connect its serial cable.
2. Select the serial device on the first tab. Refresh scans again; manual paths
   are supported. Choose Device > Connect.
3. Use File > Open to load an existing INI, or Device > Read settings from box
   to retrieve the stored configuration. A failed read leaves the existing GUI
   settings intact.
4. Review the GUI. File > Save writes an INI; Device > Send settings programs the
   box. Neither reading nor saving a file automatically programs it.
5. After a successful transfer, repeat as needed, or disconnect and select another
   box. Device > Exit conf mode sends the normal reset command and waits for ACK.

The chosen serial port is stored under `Configurator/SerialPort`. Loading a file
preselects that port if present; a missing port remains visible as a manual entry.
Port discovery uses `QSerialPortInfo`, including `/dev/ttyUSB*` paths on Linux.
Windows execution and both Windows/Linux port-selection fixtures are tested;
execution on a Linux desktop has not yet been tested.

Readback requires front-panel firmware 2.0.0 from this rewrite. The motherboard
does not handle configuration readback and does not need updating for it. The
WMV bus protocol and legacy configuration write commands are unchanged. Mixed
old/new board operation still needs physical testing.

The box never stored desktop-only rotator names or stack-editor labels. Readback
reconstructs rotators from their address, subaddress, starting heading and travel;
their generated names are editable. Unreferenced rotators cannot be recovered.
Runtime preferences such as backlight/last selected antenna are outside the
Configurator's settings model and are not exported or overwritten by this flow.

Invalid output routes are rejected before any programming commands are queued.
Structurally readable old INI files with invalid routes open for correction.
Output `0` is invalid, including the unused `0@5` combinations in the supplied
older radio-4 file. The examples themselves are not modified or bundled.

A cancelled, disconnected or failed write may have saved earlier records.
Reconnect and resend the complete configuration before operating the box. The
legacy EEPROM layout has no second configuration bank for whole-device atomic
commit. NACK, damaged replies and timeout stop the transfer; writes are not
automatically retried.

## Transfer timing

The legacy desktop transport polled a worker thread, slept between iterations
and called blocking `FlushFileBuffers` after every Windows serial write. The new
transport uses asynchronous Qt notifications, with no added delay between ACK and
the next command. It retains stop-and-wait ordering for old firmware compatibility.

The three current example files generate 313–360 commands, but only 23 explicit
save/table commands. Other commands assemble values in RAM. Including ACKs, their
raw serial traffic takes about 0.41–0.51 seconds at 115200 baud/8N1, before EEPROM,
USB adapter, driver, scheduling and other processing delays. These are calculated
wire times, not measured hardware upload times. Hundreds of round trips can
therefore matter even though EEPROM is saved in blocks.

Record saves compare data with EEPROM one 64-byte page segment at a time. An
identical segment is skipped; a changed segment writes from its first changed
byte through its last changed byte. Page boundaries and surrounding records are
preserved. The firmware polls for write completion before returning success.
Read or write failures stop the save. This reduces write cycles on repeat uploads
and small edits; comparison reads add overhead for completely different data.
I2C remains at its existing 100 kHz rate. No EEPROM layout or bus timing change
is needed. The comparison buffer is 64 bytes on the stack, with no added static
RAM. The Configurator reports elapsed read/write time for hardware comparisons.

## Readback protocol, version 1

This is the dedicated serial setup protocol, **not WMV bus traffic**. Framing is
unchanged: `FE FE command length8 payload FD`. Binary payloads may contain FE/FD.

| Command | Request payload | Successful reply payload |
| --- | --- | --- |
| `0x20` READ_INFO | Empty | Version=1, chunk=32, bands=9, RX=12, TX=4, record kinds=8; eight big-endian 16-bit sizes; CRC16 |
| `0x21` READ_RECORD | Kind8, index8, offset16 big-endian, count8 | Echo of five request bytes, requested record bytes, CRC16 |

Both replies use the request command. Errors use the existing `0xFB` NACK. CRC is
CRC-16/CCITT-FALSE (polynomial 0x1021, initial 0xFFFF, no reflection or final XOR),
over the reply payload before its final two CRC bytes, stored most significant
byte first. The largest reply payload is 39 bytes and its frame is 44 bytes.

| Kind | Record | Size | Index |
| --- | --- | ---: | --- |
| 1 | Device settings | 120 | 0 |
| 2 | RX antennas | 346 | 0 |
| 3 | Radio interface | 11 | 0 |
| 4 | PTT sequencers | 27 | 0 |
| 5 | Band antennas | 258 | Band 0–8 |
| 6 | Band limits/routes/locks | 44 | Band 0–8 |
| 7 | Vertical array submenu | 123 | Band * 4 + antenna, 0–35 |
| 8 | Stack submenu | 129 | Band * 4 + antenna, 0–35 |

The record bytes use the existing packed AVR layout: little-endian 16-bit words.
Each starts with its stored 16-bit structure size. Firmware assertions check
sizes and field offsets under the actual AVR ABI. An ABI change requires a new
readback version; the desktop rejects unknown versions/layouts. Requests must
stay inside a record and use 1–32 bytes. Inactive/wrong-type submenu slots and
damaged EEPROM table pointers cannot be read as valid records. Readback neither
writes EEPROM nor loads these records into the live antenna/relay state.

## Build and validation

Install matching Qt 6 Widgets, Network, SerialPort and Test modules, CMake and a
C++17 compiler. Do not mix QtSerialPort DLLs from another Qt version or compiler.

```text
cmake -S c/openASC_Configurator -B build/configurator-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<Qt installation>
cmake --build build/configurator-release
ctest --test-dir build/configurator-release --output-on-failure
python tools/test.py
python tools/build.py all
```

The qmake project is also retained. On this workstation Qt 6.5.0's SerialPort
module was missing. The official archive used to build it was
`https://download.qt.io/archive/qt/6.5/6.5.0/submodules/qtserialport-everywhere-src-6.5.0.zip`
with SHA-256 `b003554aa3557bcda02c24d1df4af18de249748991c62be7a7873fa0052dcdb0`.
It was built using the same Qt/MinGW installation and installed inside ignored
`build/qt-serialport/`. Pass
`-DQt6SerialPort_DIR=<repository>/build/qt-serialport/lib/cmake/Qt6SerialPort`
when configuring against that installation. Add its `bin` to PATH for tests.

For the Windows portable package:

```text
python tools/package_configurator.py --qt-bin C:/Qt/6.5.0/mingw_64/bin --compiler-bin C:/Qt/Tools/mingw1120_64/bin --serialport-bin build/qt-serialport/bin --qt-licenses build/qt-serialport-source/qtserialport-everywhere-src-6.5.0/LICENSES
```

It copies matching Qt DLLs/plugins, compiler runtimes, icons and license notices,
checks PE imports recursively, and creates a ZIP plus revision/hash manifest.
It refuses to overwrite an existing package. Extract the whole ZIP and launch
`openASC_Configurator.exe`; no separate Qt installation is needed.

Tests cover fragmented/binary replies, CRC/offset/schema failures, disconnect,
cancel, NACK, timeout/reconnect, successive uploads, complete read → GUI → INI →
load → transmit round trips, numeric/blank RX names, radio/rotator state,
submenu cancellation/inactive entries, Windows/Linux port selection and invalid
INI bounds. Local `conf_examples/*.ini` files are optional test inputs, never
published. Tests export actual outgoing frames into ignored
`build/tests/configurator-frames/`; `tools/test.py` feeds those through the real
firmware configuration dispatcher. Storage tests cover all page offsets,
unchanged writes, one-byte edits, partial pages, busy/missing devices and failures.

The first panel test should verify readback/save/reload, two consecutive uploads,
an upload after reconnecting another box, and the reported upload times for
unchanged and edited settings. Software tests do not establish physical serial,
EEPROM, relay or mixed-firmware behavior.
