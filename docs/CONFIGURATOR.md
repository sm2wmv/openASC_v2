# openASC Configurator v2

The Configurator now uses Qt 6 SerialPort with one outstanding request at a time.
It can load INI files, program successive boxes without restarting, and read a
box's stored configuration into the GUI. File > Save then saves those values to
an INI file. With the [paired bootloaders](FIRMWARE_UPDATES.md) installed,
**Device > Update firmware** programs the front panel or motherboard over
the same front-panel USB port. **Device > Enter setup remotely** uses USB1 DTR
to request setup while CAT owns the serial port. Enter live setup before
selecting the image. The Configurator automatically [checks bus firmware](FIRMWARE_UPDATES.md#checking-the-bus)
and shows boards needing updates or manual verification before USB programming.
**Device > Scan bus** and **Device > Update firmware > Bus unit** start a
read-only WMV2 scan through a running panel in live setup. Select one Driver V2,
General I/O, rotator or power meter follower. Ctrl-click or Shift-click to
select several that use the same file, including the same pickup calibration.
Only Driver V2 at address 1 with the master-capable B3 loader can be
updated while supplying SYNC. Use a follower panel as the gateway. When a serial rotator is present, isolate
motor power independently and leave its controller on for feedback. Group updates require B3 loaders on the selected
boards and a group-capable station. The Main box and other participants
are included automatically in the station hold. Verify the list before
starting. See [the bench procedure](BUS_UPDATES.md) for the coordinated WMV2
migration, image selection and recovery steps.

**FinnPA** at address 13 shows **Hold only** when ready. Keep the controller
powered and leave its row unselected. Shut down the amplifier mains, let
cooldown finish and release PTT and the buttons. **No hold** blocks the
transfer. Older FinnPA firmware requires a [one-time ISP update](BUS_UPDATES.md#finnpa-at-address-13).

The desktop editor uses a dark theme and opens at 860 pixels wide. Numeric inputs fit their maximum value,
units and special values; dropdowns fit their choices. Extra window space stays
outside the inputs. All tabs use layouts and fit without page scrollbars; RX
band outputs sit beside the twelve antenna rows. Antenna names have room for
their full stored length. The unused Multiband checkboxes have been removed;
existing files still load and their legacy flag bits are preserved on round-trip.
This appearance update does not change the INI, EEPROM or bus formats.
The antenna submenu uses one mode selector for both the displayed editor and
the saved type, and its fields now follow the same layout sizing rules.

For offline UI review, build the optional `configurator_preview` CMake target
and run it with an output-directory argument. It captures all eight tabs and
both submenu editors using synthetic settings without opening a device.
The unused Debug tab is removed; transfer messages remain in the status bar and
errors still appear in dialogs.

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
   box. Device > Exit setup sends the normal reset command and waits for ACK.

Live setup keeps PTT inhibited and rejects band/antenna/CAT control while settings
are being changed. Bus synchronization and the usual no-band PINGs continue if
the bus was running, including when this box is master. Exit setup still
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

For an amplifier-only recall, assign `Amp tune to segment 1` through `6` to
the desired buttons. To select the box's relay segment as well, assign
**Select segment** and enable **AMP TUNE** on that segment. Both actions use
the **Antenna presets** setting below. The old generic `Amp tune` assignment
keeps its stored numeric value and is labelled unused. While the amplifier
reports mains OFF, the box sends only its power-on action.

Readback supports versions 1–12. In **TX Antennas** select the band and set
**Segments in use** to 1–6. Inactive rows retain their values.
See [Bands and segments](BANDS_AND_SEGMENTS.md) for examples and memory use.

Uploads need version 10 or later, version 11 for band followers and version
12 for S6, including a retained sixth row or a **Select segment 6** action.
The Configurator checks the panel before writing. Back up your INI first.
A full configuration upload is required when upgrading from a pre-layout-6
release. Existing layout-6 settings remain valid; the CAT options default
to disabled preamp control and the radio connector. Automatic power and temporary
frequency status default off. Configure the new options
only when wanted. Older INIs
and older box readbacks can still be imported into this Configurator. The
motherboard and driver bus commands are unchanged; those boards do not need
updating for this feature. Older Configurators must not program layout 6.

The box never stored desktop-only rotator names or stack-editor labels. Readback
reconstructs rotators from their address, subaddress, starting heading and travel;
their generated names are editable. Unreferenced rotators cannot be recovered.
Runtime preferences such as backlight are outside the Configurator's export
model. Ordinary uploads preserve them; replacing an older or damaged EEPROM
layout resets them to defaults.

Invalid output routes are rejected before any programming commands are queued.
Structurally readable old INI files with invalid routes open for correction.
Output `0` is invalid, including the unused `0@5` combinations in the supplied
older radio-4 file. The examples themselves are not modified or bundled.

A cancelled, disconnected or failed write may have saved earlier records.
Reconnect and resend the complete configuration before operating the box. The
EEPROM layout has no second configuration bank for whole-device atomic
commit. An upload clears the ready marker until all required records have been
saved; an incomplete upload returns to setup after restart. NACK, damaged replies and timeout stop the transfer; writes are not
automatically retried.

## Transfer timing

The legacy desktop transport polled a worker thread, slept between iterations
and called blocking `FlushFileBuffers` after every Windows serial write. The new
transport uses asynchronous Qt notifications, with no added delay between ACK and
the next command. It retains stop-and-wait ordering for old firmware compatibility.

The earlier nine-band example uploads generated 314–361 commands. Layout 6
adds records for two bands. Uploads send five slots per band, or six for
S6 configurations, so inactive rows survive box readback. Most commands assemble values in
RAM; explicit saves write each record. Hundreds of serial round trips, USB adapter
latency and EEPROM writes can therefore contribute to transfer time.

Record saves compare data with EEPROM one 64-byte page segment at a time. An
identical segment is skipped; a changed segment writes from its first changed
byte through its last changed byte. Page boundaries and surrounding records are
preserved. The firmware polls for write completion before returning success.
Read or write failures stop the save. This reduces write cycles on repeat uploads
and small edits; comparison reads add overhead for completely different data.
I2C remains at its existing 100 kHz rate. Page comparison itself does not change
bus timing; the separate band expansion uses layout 6. The comparison buffer is 64 bytes on the stack, with no added static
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

Each value is saved as `Settings/PowerMeterFullScale[0]` through `[10]`. Older INIs
and firmware readbacks default missing bands to From power meter. Sending uses
`0x15` with subcommand `0x08` and eleven big-endian 16-bit watt values (23-byte
payload), following the read-only layout compatibility check.

The front panel caches only the active band's scale (two bytes of static RAM).
The 27-byte extension occupies addresses 8184–8210: size LE16=27, record
version=1, eleven LE16 watt values, CRC16 BE over the first 25 bytes. An absent
or invalid extension uses From power meter without writing defaults. I2C
failures still fault. The legacy 23-byte record is decoded on old-box readback.

## TX/RX mode availability

The **TX Antennas** tab has an **Enable TX/RX mode** checkbox. It applies to the
whole box on every band and is saved as `Settings/TXRXEnabled`. Old files and
older firmware readbacks default to enabled. Disabling it prevents the physical
button, assigned keypad buttons and remote commands from entering TX/RX mode.
The Controller greys out TX/RX when the box reports it disabled. Separate RX
antenna selections 1–12 and RX ANT remain available. Existing PTT/interlock
requirements still apply when the option is enabled.

The setup command is `0x15`, payload `[0x09, enabled, sk3w]`, with each option
encoded as 0 or 1. The previous `[0x09, enabled]` form is still accepted and
disables SK3W behavior. It is sent after the layout check and table creation.
Normal setup exit/restart applies the policy.

The six-byte EEPROM record uses addresses 8217–8222: size LE16=6, record
version=2, flags (bit 0 TX/RX enabled, bit 1 SK3W buttons), CRC16 BE over the first
four bytes. Version-1 records with enabled=0/1 remain valid. Missing or damaged
records preserve the previous enabled behavior without writing EEPROM; an I2C
failure still faults. Readback exports the effective value.

## SK3W antenna buttons

Enable **SK3W buttons** on the **TX Antennas** tab to use the two most recent
accepted antenna-button presses on each TX/RX row. For example, with A1 selected,
pressing A2 selects A1+A2. Pressing A2 again selects A2 alone. A1, A2, A3 in order
ends with A2+A3. There is no double-click timing limit.

TX and RX rows have independent histories. The option also applies to keypad and
Controller commands that invoke those antenna buttons. It does not change the
separate RX antenna selections 1–12. TX/PTT guards, disabled antennas and allowed
combinations remain enforced. If a pair is forbidden, the clicked antenna alone
is used when permitted; a rejected press does not alter the history. Band changes
start a new history using that band's selected/default antenna.

This box-wide option is stored in `Settings/SK3WButtons`. Old INIs and old EEPROM
records default to off. The existing six-byte extension is reused: EEPROM layout
6 and its occupied size do not change. Only the setup/readback capability version
increases to 9; WMV bus messages and driver firmware requirements are unchanged.

## CAT connection and RX preamp

Front-panel **2.1.4-dev** also allows changing the RX preamp choice in its
**RX preamp** menu. This updates the same stored setting, so reading the box
returns the menu's saved choice. No INI format or EEPROM layout change is needed.

The first tab's **CAT connection** chooses **Radio connector** (default) or
**USB via PC bridge**. The second choice uses the existing front-panel USB port
with the independent [background CAT Bridge utility](USB_CAT_BRIDGE.md), not a
running Configurator. The utility must release the USB port before configuration.

The **RX Antennas** tab offers **Radio preamp with RX ANT**, for MAIN/VFO A on
FTDX101D/MP and K3. Disabled is the default; IPO/off, AMP 1 and AMP 2 restore
the previous setting when RX ANT is disabled. K3 uses AMP 1 if AMP 2 is unavailable.
See [MAIN preamp behavior](RADIO_CAT.md#main-preamp-with-rx-ant) for band/path
ownership, TX deferral and communication limits.

INI keys are `RadioInterface/radioRXPreamp` (0–3) and
`RadioInterface/radioCATConnection` (0 radio connector, 1 USB). Upload command
`0x14` subcommand `0x04` carries two bytes: preamp mode and connection choice.
Readback v7 adds record kind 13, six bytes at EEPROM 8223–8228: size LE16=6,
version=1, options (preamp in bits 0–1, USB in bit 2), CRC16 BE over bytes 0–3.
Absent/corrupt records supply defaults without EEPROM writes. Other layout-6
addresses, its ready marker and WMV bus messages are unchanged.

## Radio power and frequency status

The **Radio features** tab holds per-band radio watts and the global enable,
plus temporary frequency/segment status durations (0 disables them). The box
menu has **Radio power** ON/OFF and **Band power** for the selected band; menu
edits are included in stored-settings readback. **Unchanged** means no automatic
power command for that band. Power control is opt-in and requires FTDX101D/MP or
K3 CAT plus successful readback before its PTT inhibit clears. Later changes on
the radio are left alone. See [RADIO_BAND_FEATURES.md](RADIO_BAND_FEATURES.md).

For permanent frequency select **Misc → Status field → Radio CAT frequency**
(stored status index 8). Under **External control**, assign **Previous band
segment** (action 66) / **Next band segment** (67) to AUX inputs. Existing action
numbers are unchanged. Choose BCD band decoding and enable CAT independently
for BCD-authoritative band selection with matching CAT segment selection.

New INIs use `Format/Version=3`. The new `RadioInterface` keys are `PowerEnabled`,
`FrequencyPopupSeconds`, `SegmentPopupSeconds` and `BandPowerW[0]` through `[10]`.
The watt indexes retain band-ID order: 160, 80, 40, 30, 20, 17, 15, 12, 10, 60,
6 m. Old INIs default to disabled power, zero watts, no frequency popup and a
three-second segment popup. Older Configurators reject format 3.

Setup `0x14` subcommand `0x05` carries `[enabled, frequency_seconds,
segment_seconds, watts[11]]`; limits are 0/1, 0–60 seconds and 0–200 W. The
19-byte record at 8229–8247 is size LE16=19, version=1, enabled, frequency seconds,
segment seconds, eleven watt bytes, and CRC16 BE over the preceding 17 bytes.
Recognizable corrupt records fault storage instead of silently disabling power
protection. Allocation, physical layout version 6 and the ready marker remain
unchanged. No complete configuration resend is needed just to boot this firmware
over an existing layout-6 configuration.

## AMP TUNE per band segment

Each active row in **TX Antennas → Band segments** has an **AMP TUNE** checkbox,
off by default. Entering a checked segment with fresh CAT data queues the matching
amplifier preset. Switching from Standby to Operate does the same for the current
checked segment. Mains must be on and Operate selected. If the box changes
bands before CAT catches up, it waits for a fresh frequency matching the new
band and segment. This includes moves such as 20 m/S1 to 15 m/S1. A later
band or segment selection replaces any unsent request.

### Antenna presets

The **Antenna presets** checkbox in the amplifier settings determines which
stored preset the box requests for both automatic and manual segment recalls.

- **Unchecked (default)** uses the A1 preset for every TX antenna combination
  on the same band and segment. For example, on 15 m/S2 with A2 and A3 selected,
  the box recalls 15 m/S2/A1. The relays still select A2 and A3. Switching TX
  antennas alone keeps the amplifier on the same preset, and an A1 report
  matches the request.
- **Checked** uses a separate preset for each TX combination of A1–A4.
  Changing the TX combination recalls its preset on the amplifier's current
  segment. RX selections and submenu positions share the same TX preset.

The checkbox uses bit 5 of the existing `AmpFuncStatus` word. The front panel
selects the preset using the existing FinnPA command. The same INI, upload
and readback formats apply to both settings.

For the original three-preset FinnPA (`43a9aa3`), set **Band segments** to
**3** and leave **Antenna presets** unchecked. That firmware supports S1–S3
and uses one preset per band and segment. It treats the antenna-only command's
segment value `99` as a table index. Use a matching original WMV front panel
with that firmware. This integration build requires WMV2 on all bus devices.

### Recall and confirmation

For **AMP TUNE** and TX antenna changes, the box waits for PTT and held
sequencer inputs to release, relay routes to settle and the bus to become idle.
It combines pending changes into one `BUS_CMD_AMPLIFIER_TUNE` command with
the requested preset combination.

While the amp reports TUNING, a new checked segment from CAT or a key can
redirect the tune. Pressing the same numbered key requests a retry. The box
sends the latest pending selection once the path is clear. Repeated TUNING
reports alone never request a tune. PTT stays inhibited until READY confirms
the latest band, segment and preset combination when reported. Simultaneous
antenna and segment changes can use one recall.

In LOCAL, a FinnPA may ignore a bus tune command. If CAT returns to the
checked segment already selected on the amp, READY feedback for that band and
segment can complete the superseded automatic recall. The box checks again
at least one status interval after the first match with the bus idle. When
the amplifier reports a combination, it must match the requested preset.
An explicit keypad recall still waits for the requested preset.

Assign **Select segment 1** through **Select segment 6** to the keypad or AUX
buttons to override CAT for the current band. Pressing a numbered key selects
the relay segment even with live CAT. If **AMP TUNE** is checked, the box
requests that amplifier preset. Press the same key again to retry. The selection
also applies when switching from Standby to Operate. CAT frequency reporting and
automatic band changes continue. If radio band data drops out, the box releases
the outputs and remembers the selection for that band. Selecting a different
band or explicitly choosing **None** clears the override. Existing **Amp tune**
assignments still address the amplifier only.

The front panel marks a manual segment with an asterisk. In the amplifier
segment status field, `S3* Amp S2` means the operator selected S3 and the
amplifier still reports S2. The Controller's Auto label refers to band control.

Set the amplifier segment count to cover every segment with **AMP TUNE**
checked. The Configurator excludes 60 m and 6 m from automatic recalls.
FinnPA supports S1–S3 on 160, 80, 40, 20, 15 and 10 m. Enable **AMP TUNE**
only on bands and segments supported by the installed amplifier.

INI values are `Segments/<row>/AmpTune` inside each band group. Missing values
default off. The new record occupies EEPROM **8248–8263**: LE16 size=16,
version=1, eleven mask bytes, then CRC16 BE. Versions 10–11 use bits 0–4.
Version 12 also uses bit 5 for S6. Existing layout-6 records
stay at their old addresses. Recognizable damaged records fault storage; absent
records default off. Setup command `0x14` accepts `[0x06, mask1, …, mask11]`.
Readback v10 adds record kind 15. Use the updated Configurator to upload this
policy; previous firmware settings remain readable.

Local mode has been removed from the Configurator and physical Ethernet menu.
Old INI/EEPROM values are ignored; the reserved EEPROM bytes remain in place.
Neither native Controller port streams the LCD.

## Readback protocol, versions 1–12

This is the dedicated serial setup protocol, **not WMV bus traffic**. Framing is
unchanged: `FE FE command length8 payload FD`. Binary payloads may contain FE/FD.

| Command | Request payload | Successful reply payload |
| --- | --- | --- |
| `0x20` READ_INFO | Empty | Version=12, chunk=32, bands=11, RX=12, TX=4, record kinds=15; fifteen big-endian 16-bit sizes; CRC16. Versions 1/2/3/4 have eight/nine/ten/eleven kinds; versions 5/6 have twelve, version 7 has thirteen, versions 8/9 have fourteen. |
| `0x21` READ_RECORD | Kind8, index8, offset16 big-endian, count8 | Echo of five request bytes, requested record bytes, CRC16 |

Both replies use the request command. Errors use the existing `0xFB` NACK. CRC is
CRC-16/CCITT-FALSE (polynomial 0x1021, initial 0xFFFF, no reflection or final XOR),
over the reply payload before its final two CRC bytes, stored most significant
byte first. The largest reply payload is 39 bytes and its frame is 44 bytes.

| Kind | Record | Size | Index |
| --- | --- | ---: | --- |
| 1 | Device settings | 112 (legacy 120) | 0 |
| 2 | RX antennas | 357 (legacy 346) | 0 |
| 3 | Radio interface | 11 | 0 |
| 4 | PTT sequencers | 27 | 0 |
| 5 | Band antennas | 258 | Band 0–10 |
| 6 | Band limits/routes/locks | 125 (v6–11 use 105, v1–5 use 44) | Band 0–10 |
| 7 | Vertical array submenu | 123 | Band * 4 + antenna, 0–43 |
| 8 | Stack submenu | 129 | Band * 4 + antenna, 0–43 |
| 9 | Meter display settings (readback version 2) | 8 | 0 |
| 10 | Radio TX polling policy (readback version 3) | 6 | 0 |
| 11 | Per-band meter scales (readback version 4) | 27 (legacy 23) | 0 |
| 12 | TX/RX enable policy (version 5), plus SK3W buttons (version 9) and band followers (version 11) | 6 | 0 |
| 13 | CAT connection and MAIN preamp options (readback version 7) | 6 | 0 |
| 14 | Radio power and status durations (readback version 8) | 19 | 0 |
| 15 | Per-band AMP TUNE segment masks (readback version 10) | 16 | 0 |

Versions 1–5 have nine bands and submenu indexes 0–35. READ_INFO reports
capabilities even with an invalid EEPROM layout; actual record reads still fail
on invalid storage. The record bytes use the versioned packed AVR layout: little-endian 16-bit words.
Each starts with its reported 16-bit structure size. A v12 panel expands a
105-byte band record in the reply and clears the unused sixth row. Firmware assertions check
sizes and field offsets under the actual AVR ABI. An ABI change requires a new
readback version; the desktop rejects unknown versions/layouts. Requests must
stay inside a record and use 1–32 bytes. Inactive/wrong-type submenu slots and
damaged EEPROM table pointers cannot be read as valid records. Readback neither
writes EEPROM nor loads these records into the live antenna/relay state.

The eight-byte meter record occupies EEPROM addresses 8176–8183, immediately
after the device settings. Its bytes are: size LE16=8, record version=2, text hold in
100 ms units, marker hold in 100 ms units, averaging samples (1–16), CRC16 BE over
the first six bytes. The earlier record version 1 has reserved=0 in byte 5 and
means one sample. Both meter record versions are accepted in readback envelopes
2–10; its internal version remains independent of the overall layout. An absent/invalid
extension uses one-second holds and one sample; readback exports those
effective defaults. An I2C failure still latches the normal storage fault and
fails readback. The firmware does not write defaults merely by booting or reading.

The six-byte radio policy record uses addresses 8211–8216. Its bytes are size LE16=6,
record version=1, no-poll-during-TX (0 or 1), and CRC16 BE over the first four
bytes. An absent or damaged record defaults to 1 without writing EEPROM; readback
exports that effective value. An I2C failure still fails readback and inhibits
operation. AVR assertions ensure the record cannot overlap other structures.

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
