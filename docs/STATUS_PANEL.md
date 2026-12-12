# Compact Status Panel

The standalone Qt application follows the approved compact dark layout. It uses
either of the box's TCP sockets for status and operator commands, and the Raspberry
Pi bus analyzer's existing HTTP interface for measured forward power. It never
opens a serial port. No analyzer changes or extra WMV polling are required.

## First use

1. Install the accompanying **2.2.0-dev front-panel firmware**. Motherboard,
   driver firmware and EEPROM settings need no changes. Update any Controller
   clients too: this firmware no longer streams LCD images.
2. Extract the entire Status Panel package and run `openASC_StatusPanel.exe`.
   Right-click the panel to open **Connection and display settings**.
3. Enter the box host/IP and a free TCP port (normally 64335 or 64336).
4. Enter the bus analyzer URL, for example `http://raspberrypi:8765`.
   This is the same Raspberry Pi web service used by the bus debugger.
5. Optionally select your Controller's `rotator_settings.ini` for antenna names,
   tower labels, fixed bearings, switched-array directions and RX names.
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

## Optional support operator panel

Both panels now use a fixed 350-pixel width and reserve all four antenna rows.
Warnings occupy a permanent row, so selections, transmission, loss of connection
and PTT inhibit do not shift the antenna, RX ANT or power sections. Long warning
text is elided with the complete message in its tooltip. The power heading stays
"Output power / Peak"; expired readings still clear rather than showing old power.
The support panel omits the Main source row and keeps its TX indicator in the
station header.

Enable **Support operator panel** in Connection and display settings for a
station with a second listening operator. Enter that operator's own box host,
TCP port and label. Both front panels need 2.2.0-dev or later for the status
snapshot. The support box's main Controller port can remain connected normally.
The support window can be moved and pinned independently; closing it stops its
connection. It is off by default and can also be shown/hidden from the right-click menu.

The main-antenna feed is the complement of the main box's **RX antenna
combination** among the physical antennas defined in the main rotator INI.
For example, main RX A3 (4-SQ) leaves A1 + A2 (3/3el + 2/2el). Changing the main
box's separate RX ANT/Beverage switch does **not** change this feed. During TX,
the panel keeps showing the receive feed and lights a TX badge alongside the
main source. The badge has reserved space, so TX/RX changes do not move the
antenna feed, bearings or Beverage row.
It does not claim that a receiver is unmuted or that a relay has been measured.

The RX ANT name and ON/OFF indicator come from the **support box**, independently
of the main box. Live names take precedence; an optional support rotator INI
adds fallback names. Beverage coverage/start-stop angles are not displayed.
The complementary main feed remains visible alongside the support box's RX ANT
state when the support operator selects a Beverage. Different bands and missing status produce
explicit warnings; either connection can expire without borrowing the other's
antenna selection. This view does not send operator commands.

Use **Main antenna feed mapping** for alternate settings of one physical feed.
Normally each A1–A4 maps to itself. For SJ2W's 40 m 3/3el BOP, set **A4 to A1**:
selecting either A1 or A4 consumes that same feed, and it is listed only once
when available. Mapping is saved per band in the panel's own preferences. It
does not modify firmware configuration, antenna names or relay assignments.
The main layout must explicitly define all four `Exist` values for each band;
an incomplete or inconsistent layout shows an unavailable feed rather than
inventing an additional antenna.

The main connection is shared with the existing status panel. Only the support
box gets an additional subscription, using its existing bounded snapshot rate;
there are no extra WMV bus queries or additional analyzer/power requests.
`--demo --support` previews both windows without opening any connections.

Example layout files are in `c/openASC_StatusPanel/examples`. They are display
examples, **not Configurator files to send to a box**. The main example describes
40 m, including the A4 BOP variant; select the A4-to-A1 mapping above. Add other
bands using their Controller group names (`160m`, `80m`, `60m`, etc.). For custom
power scales, use your normal saved Configurator INI instead.

## Controls

- Click the band/Auto field to choose a band or return to Auto.
- Click TX or RX to toggle an antenna in that combination. The RX menu also
  contains Separate TX / RX, respecting the box's enable setting.
- Click RX ANT to select a dedicated RX antenna; ON/OFF toggles that function.
- Click a mechanical antenna's name to set a bearing or stop it. Click an
  array antenna's name to choose a configured direction.
- Hold the left mouse button and drag anywhere on a panel to move that window.
  Small mouse movements still count as a normal click; dragging from an antenna
  or band control cancels that click so it cannot change the station selection.
- Right-click anywhere on a panel for settings, **Keep on top**, and close.
  The main panel's menu also contains the support-panel toggle and demo options.
  The two windows retain independent positions and pin settings. Neither has a
  title bar, and the support panel omits the extra explanatory caption rows.

The display follows confirmed box state rather than optimistic button state.
Controls require recent status. Actions are not replayed on reconnect, and a
direction/antenna menu from an earlier connection or band context cannot send
an action into the new context. The existing firmware dispatcher retains the
PTT, routing, band-lock and setup/restart guards. Inhibit is separate from the
reported PTT outputs. A selected TX antenna can raise the rotation warning
while the station is receiving; shared rotators identify all affected slots.

## Power and freshness

The analyzer client, peak/averaging model and bar renderer are shared with the
[Controller power meter](CONTROLLER_POWER_METER.md). The Status Panel retains
its own connection settings and box-reported pickup selection.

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
fresh sample the live fill, marker and nonzero readings clear. A measured
zero stays visible for up to five seconds because idle pickups report every
two seconds. This allows for a missed report and normal delivery delays.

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
The current native Controller protocol, identical ports, change-driven snapshots,
menu commands and removal of LCD streaming are documented in
[ETHERNET_CONTROL.md](ETHERNET_CONTROL.md).


`uC/panel_protocol.h` defines version 1. `D0` subscribes once per connection (the previous `C1` remains accepted),
on either socket, using version + four client session bytes. `C2` carries one
44-byte snapshot with session, band context, raw selections/PTT, mode, inhibit,
RX selection, pickup address, segment, and all four direction records with
identity and source age. Existing framing remains unchanged. TCP provides
ordering; session and band-context checks prevent mixing old records.

Subscription is opt-in. Repeated subscribe requests cannot increase the
10 Hz publication rate. Snapshots replace superseded unsent snapshots; they
use the existing four-packet queue and shared 64-byte foreground SPI allowance.
Local controls, sequencing, bus/CAT and display run first. There are no power
measurements, framebuffer copies or extra bus queries in these snapshots.

Hardware timing/stack qualification is still pending. EEPROM layout 6 and
the WMV bus protocol remain unchanged.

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
