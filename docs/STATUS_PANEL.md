# Compact Status Panel

The standalone Qt application follows the approved compact dark layout. It uses
the box's second TCP socket for status and operator commands, and the Raspberry
Pi bus analyzer's existing HTTP interface for measured forward power. It never
opens a serial port. No analyzer changes or extra WMV polling are required.

## First use

1. Install the accompanying **2.1.6-dev front-panel firmware**. Motherboard,
   driver firmware, existing Controller and EEPROM settings need no changes.
   The original Controller continues using the main Ethernet port.
2. Extract the entire Status Panel package and run `openASC_StatusPanel.exe`.
   Use the `...` menu to open **Connection and display settings**.
3. Enter the box host/IP and second port (main port + 1, normally 64336).
4. Enter the bus analyzer URL, for example `http://raspberrypi:8765`.
   This is the same Raspberry Pi web service used by the bus debugger.
5. Optionally select your Controller's `rotator_settings.ini` for antenna names,
   tower labels, fixed bearings, switched-array directions and RX coverage.
   The file is read without modification. RX names also arrive from the box.
6. If using custom power scales, select the matching Configurator INI.
   `Settings/PowerMeterFullScale[n]` supplies the per-band scale; otherwise
   the scale follows the pickup type. Reflected-power trip limits are never
   used as display scales. The box supplies the currently selected pickup
   address, including a manual override; the analyzer supplies its samples.

Window position, pin state and connection/display preferences are saved in the
application's own per-user settings. Station INIs are not bundled. The demo
menu or `--demo` / `--demo --tx` displays synthetic data and connects to nothing;
its connection indicator explicitly says Demo.

## Controls

- Click the band/Auto field to choose a band or return to Auto.
- Click TX or RX to toggle an antenna in that combination. The RX menu also
  contains Separate TX / RX, respecting the box's enable setting.
- Click RX ANT to select a dedicated RX antenna; ON/OFF toggles that function.
- Click a mechanical antenna's name to set a bearing or stop it. Click an
  array antenna's name to choose a configured direction.
- Drag the header to move the window. Pin keeps it above other applications.

The display follows confirmed box state rather than optimistic button state.
Controls require recent status. Actions are not replayed on reconnect, and a
direction/antenna menu from an earlier connection or band context cannot send
an action into the new context. The existing firmware dispatcher retains the
PTT, routing, band-lock and setup/restart guards. Inhibit is separate from the
reported PTT outputs. A selected TX antenna can raise the rotation warning
while the station is receiving; shared rotators identify all affected slots.

## Power and freshness

The analyzer is queried asynchronously, with one outstanding bounded HTTP
request. `/api/station` supplies capture state, clock and cursor; filtered
`/api/records` supplies each retained valid `0x70` sample from the selected
pickup. It does not depend on the older station overview's band decoding or
its scale mapping. This also supports 60m and 6m.

Requests are normally spaced by at least 100 ms. Failures back off to ten
seconds. Capture must report live mode, not demo or replay. Disconnects,
capture gaps, band/pickup changes and new box sessions clear the meter.
Source timestamps and a local monotonic clock determine age; HTTP replies or
box heartbeats do not refresh an old measurement. After two seconds without a
fresh sample, the value is unavailable and both live fill and marker clear.

The bar has 80 segments, turning amber at 75% and red at 90%. One optional
1–16-sample averaging stage affects only the fill. The marker and number hold
the maximum of received forward-power samples, independently of repainting;
hold is configurable in 100 ms steps, default 500 ms. This is labelled Peak,
not PEP: the original sensor may already process/hold its reported values, and
the panel cannot reconstruct RF peaks absent from the source samples.

Box status expires after three seconds; mechanical bearings expire after five
seconds of source age. Missing headings read Unknown, not stopped. Array
directions are the local selected direction, not mechanical motion.

## Firmware contract and local priority

`uC/panel_protocol.h` defines version 1. `C1` subscribes once per connection,
only on socket 1, using version + four client session bytes. `C2` carries one
44-byte snapshot with session, band context, raw selections/PTT, mode, inhibit,
RX selection, pickup address, segment, and all four direction records with
identity and source age. Existing framing remains unchanged. TCP provides
ordering; session and band-context checks prevent mixing old records.

Subscription is opt-in. Repeated subscribe requests cannot increase the
10 Hz publication rate. Snapshots replace superseded unsent snapshots; they
use the existing four-packet queue and shared 64-byte foreground SPI allowance.
Local controls, sequencing, bus/CAT and display run first. There are no power
measurements, framebuffer copies or extra bus queries in these snapshots.

The extension adds **28 bytes static RAM**, taking the front panel to 6,394
bytes, and uses 104,668 bytes flash. Hardware timing/stack qualification is
still pending. EEPROM layout 6 and the WMV bus protocol remain unchanged.

## Validation and building

Firmware tests cover snapshot bounds and raw fields, opt-in and invalid
subscriptions, primary/secondary separation, repeat-subscribe floods,
disconnect resets, age saturation/wrap and band-context invalidation. The full
host suite includes routing, sequencing and legacy motherboard/driver tests.
Qt tests use local fake TCP and HTTP servers to verify split frames, sessions,
reconnects, stale-command blocking, sample peaks, source/band invalidation,
INI scales and receiving/transmitting/offline renders at normal/high DPI.
No station control commands are sent by the tests.

Configure with CMake and Qt 6 Widgets/Network/Test, then build and run CTest:

```text
cmake -S c/openASC_StatusPanel -B build/status-panel -DCMAKE_PREFIX_PATH=<Qt path>
cmake --build build/status-panel
ctest --test-dir build/status-panel --output-on-failure
python tools/build.py front_panel
```

The application has no Windows-specific networking or serial dependency.
Windows distribution includes matching Qt/MinGW runtimes; Linux builds require
the normal Qt 6 development/runtime packages. Linux operation has not yet been
tested on a station PC. A movable multi-panel Controller replacement and
DXLog/MOAS integration remain separate future work.
