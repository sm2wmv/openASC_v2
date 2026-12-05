# openASC Configurator v2

The Configurator now uses Qt 6 SerialPort with one outstanding request at a time.
It can load INI files, program successive boxes without restarting, and read a
box's stored configuration into the GUI. File > Save then saves those values to
an INI file. It does not flash firmware.

INI serialization uses the computer's temporary directory, followed by an atomic
replacement in the chosen destination folder. This avoids requesting ownership of
a temporary directory on a Windows network share. A failed save keeps the existing
INI intact and reports the destination and file error.

## Use

1. On front-panel 2.0.5 or later, hold **Rotate + Sub** together for three seconds
   to enter configuration mode without a power cycle. Release PTT if prompted.
   The box selects no band, clears its routes and waits for acknowledgements
   before showing **Setup in progress**. Connect its configuration serial cable.
   Holding Sub during power-on remains available, including for an offline bus.
2. Select the serial device on the first tab. Refresh scans again; manual paths
   are supported. Choose Device > Connect.
3. Use File > Open to load an existing INI, or Device > Read settings from box
   to retrieve the stored configuration. A failed read leaves the existing GUI
   settings intact.
4. Review the GUI. File > Save writes an INI; Device > Send settings programs the
   box. Neither reading nor saving a file automatically programs it.
5. After a successful transfer, repeat as needed, or disconnect and select another
   box. Device > Exit conf mode sends the normal reset command and waits for ACK.

Live setup keeps PTT inhibited and rejects band/antenna/CAT control while settings
are being changed. Bus synchronization and the usual no-band PINGs continue if
the bus was running, including when this box is master. Exit conf mode still
performs a controlled restart to load the new settings; the shortcut removes
the need to restart merely to **enter** configuration mode. A failed relay
delivery does not time out into setup; the physical power button remains usable.

The chosen serial port is stored under `Configurator/SerialPort`. Loading a file
preselects that port if present; a missing port remains visible as a manual entry.
Port discovery uses `QSerialPortInfo`, including `/dev/ttyUSB*` paths on Linux.
The list shows only short device names such as `COM5` or `ttyUSB0`. Hover over
a list entry to see its device description and full port path.
Windows execution and both Windows/Linux port-selection fixtures are tested;
execution on a Linux desktop has not yet been tested.

Amplifier tuning is explicit: assign `Amp tune to segment 1` through `6` to the
desired buttons. The old generic `Amp tune` assignment keeps its stored numeric
value but is labelled unused and has no action in front-panel 2.0.2. Band and
antenna selection no longer send the automatic `TUNE` antenna notification.
While the amplifier reports mains OFF, only its power-on action is sent; segment,
standby/reset, band and terminal commands to it are blocked. The selected antenna
is included with each explicit segment command while mains is ON.

Readback supports versions 1, 2 (meter display settings), 3 (radio TX polling
policy), 4 (per-band meter scales) and 5 (TX/RX enable policy). Sending settings with this Configurator
requires front-panel 2.0.7 or later. An unsupported extension command
stops the upload before station records are sent. The motherboard does not handle
configuration readback and does not need updating for it. The WMV bus protocol
and legacy configuration write commands are unchanged. Older Configurators can
still write legacy settings, preserving extensions they do not write, but need
updating to read the latest extensions.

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

The three current example files generate 314–361 commands, including 24 explicit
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

## Power-meter display timing

The first tab's PowerMeter panel has four global timing controls and bar averaging. New configurations
default to a 100 ms text refresh, 50 ms live-bar refresh, 1,000 ms text peak hold
and 1,000 ms peak-bar hold. Existing INI files retain their refresh rates.
Both hold times are independent, use 100 ms steps, and range from 0 to 25,500 ms.
Zero disables that hold: text then follows live watts, or the peak bar is hidden.
The full-height peak marker is four pixels wide. **Bar averaging** selects a rolling
mean of the last 1–16 received samples for both filled graphs. The default of 1
preserves live response; 4 or 8 are useful starting points for a smoother graph.
This is a sample count, independent of the refresh interval: the smoothing time
depends on how often the meter sends readings. Startup averages only the samples
received so far. Redraws do not add samples. VSWR, protection, peak text and the
peak marker continue to use unsmoothed measurements, so averaging cannot hide a
brief peak from those functions. Forward and reflected power have separate histories.

A received equal or higher peak restarts its hold timer. Lower readings and
screen redraws do not extend it. At expiry the field returns to the current reading;
the next received sample starts a new hold. Source, band, pickup-range and new-PTT
changes clear old peaks and averaging history. Menu ownership and the automatic return from the meter
view on PTT release are retained. The Controller's mirrored LCD shows the same
peak display; its separate power-meter window is unchanged.

INI keys `Settings/PowerMeterTextHoldMs` and `Settings/PowerMeterMarkerHoldMs`
store milliseconds; files without them default to 1,000 ms.
`Settings/PowerMeterBarSamples` stores the integer sample count; a missing key
defaults to 1. Box readback populates these GUI fields and normal Save includes them.
Reading a version 1 box shows both holds off and one sample, matching that
firmware's capabilities. The earlier peak-hold record also reads as one sample.
The settings use setup command `0x15` with payload
`06 text100ms marker100ms samples`; no WMV traffic is added. Firmware also accepts
the previous three-byte payload `06 text100ms marker100ms`, setting averaging to 1.

## Radio polling during TX

**Don't poll radio during TX** is on the first tab and defaults to checked.
Unchecking it permits openASC's read-only CAT polls during PTT; it never enables
relay/band changes during TX or suppresses logger traffic. INI files use
`RadioInterface/radioNoPollDuringTX`; older INIs and v1/v2 readbacks default to
checked. The firmware's missing-radio allowance restarts after TX under either
policy. See [CAT timeout and monitoring behavior](RADIO_CAT.md#missing-radio-timeout).

The Configurator sends command `0x14` payload `03 <0-or-1>` after the per-band
scale extension, ahead of meter timing and station records. Unsupported
firmware NACKs with a clear upgrade message before station records are written.
The existing nine-byte radio-settings command remains unchanged.

## Per-band bargraph full scale

On the first tab, select the band in PowerMeter and set **Bar full scale**.
Zero is shown as **From power meter** and uses the pickup's reported range.
Enter 1–65535 watts for a custom forward scale, for example 3000 W on one band
and 10000 W on another. **All bands** applies the displayed value to every band.
The reflected bar retains its existing one-third full scale. Filled bars and
peak markers use the selected scale; numeric power, calibration, peak capture,
SWR and reflected-power protection remain unchanged.

Each value is saved as `Settings/PowerMeterFullScale[0]` through `[8]`. Older INIs
and older firmware readbacks default to From power meter. Box readback populates
these controls and normal Save writes them to the INI. Sending uses command
`0x15` with subcommand `0x08` and nine big-endian 16-bit watt values (19-byte
payload). It is sent with the other extension settings before station records,
so older firmware can reject an unsupported option early.

The front panel caches only the active band's scale (two bytes of static RAM).
The 23-byte extension occupies unused addresses 8288–8310 inside the existing
radio-settings slot: size LE16=23, record version=1, nine LE16 watt values, CRC16
BE over the first 21 bytes. Existing table entries/records retain their sizes
and addresses; no forced configuration is required. An absent/invalid extension
uses From power meter without writing defaults. I2C failures still fault.

## TX/RX mode availability

The **TX Antennas** tab has an **Enable TX/RX mode** checkbox. It applies to the
whole box on every band and is saved as `Settings/TXRXEnabled`. Old files and
older firmware readbacks default to enabled. Disabling it prevents the physical
button, assigned keypad buttons and remote commands from entering TX/RX mode.
The Controller greys out TX/RX when the box reports it disabled. Separate RX
antenna selections 1–12 and RX ANT remain available. Existing PTT/interlock
requirements still apply when the option is enabled.

The new setup command is `0x15`, payload `[0x09, enabled]`, where enabled is 0 or
1. It is the first extension sent after creating the EEPROM table; older firmware
rejects it before any station records are sent. Update the front panel to 2.0.7
before using this Configurator to upload settings. Normal setup exit/restart
applies the new policy.

The six-byte EEPROM record uses unused addresses 8282–8287: size LE16=6,
record version=1, enabled (0/1), CRC16 BE over the first four bytes. Missing or
damaged records preserve the previous enabled behavior without writing EEPROM;
an I2C failure still faults. Legacy records and table addresses are unchanged,
and forced configuration is not required. Readback exports the effective value.

## Readback protocol, versions 1–5

This is the dedicated serial setup protocol, **not WMV bus traffic**. Framing is
unchanged: `FE FE command length8 payload FD`. Binary payloads may contain FE/FD.

| Command | Request payload | Successful reply payload |
| --- | --- | --- |
| `0x20` READ_INFO | Empty | Version=5, chunk=32, bands=9, RX=12, TX=4, record kinds=12; twelve big-endian 16-bit sizes; CRC16. Versions 1/2/3/4 have eight/nine/ten/eleven kinds. |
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
| 9 | Meter display settings (readback version 2) | 8 | 0 |
| 10 | Radio TX polling policy (readback version 3) | 6 | 0 |
| 11 | Per-band meter scales (readback version 4) | 23 | 0 |
| 12 | TX/RX enable policy (readback version 5) | 6 | 0 |

The record bytes use the existing packed AVR layout: little-endian 16-bit words.
Each starts with its stored 16-bit structure size. Firmware assertions check
sizes and field offsets under the actual AVR ABI. An ABI change requires a new
readback version; the desktop rejects unknown versions/layouts. Requests must
stay inside a record and use 1–32 bytes. Inactive/wrong-type submenu slots and
damaged EEPROM table pointers cannot be read as valid records. Readback neither
writes EEPROM nor loads these records into the live antenna/relay state.

The new eight-byte record occupies EEPROM addresses 9720–9727, the unused gap
between legacy device settings and runtime settings. Existing records keep their
sizes and addresses. Its bytes are: size LE16=8, record version=2, text hold in
100 ms units, marker hold in 100 ms units, averaging samples (1–16), CRC16 BE over
the first six bytes. The earlier record version 1 has reserved=0 in byte 5 and
means one sample. Both meter record versions are accepted in readback envelopes
2–4; no existing record is reinterpreted. An absent/invalid
extension uses one-second holds and one sample; readback exports those
effective defaults. An I2C failure still latches the normal storage fault and
fails readback. The firmware does not write defaults merely by booting or reading.

The six-byte radio policy record uses addresses 8314–8319, at the end of the
original radio-settings slot and before PTT settings. Its bytes are size LE16=6,
record version=1, no-poll-during-TX (0 or 1), and CRC16 BE over the first four
bytes. An absent or damaged record defaults to 1 without writing EEPROM; readback
exports that effective value. An I2C failure still fails readback and inhibits
operation. AVR assertions ensure the record cannot overlap legacy structures.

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
Meter tests cover independent holds, all 16 averaging windows, startup and ring
wrap, maximum-value arithmetic, unsmoothed peak/protection values, source/PTT
resets, full/partial pixel equivalence, INI defaults/ranges/steps, version 1
readback, both extension record versions, version 2 read → GUI → INI → send, and an early unsupported-command
rejection. Radio-policy tests cover both checkbox values, INI round trips and
old-file defaults, all three readback versions, corrupt/unknown policy records,
and early NACK before station writes. Offscreen screenshot checks on Windows can use
`QT_QPA_FONTDIR=C:/Windows/Fonts` so controls render with installed fonts.

The first panel test should verify readback/save/reload, two consecutive uploads,
an upload after reconnecting another box, and the reported upload times for
unchanged and edited settings. Software tests do not establish physical serial,
EEPROM, relay or mixed-firmware behavior.
