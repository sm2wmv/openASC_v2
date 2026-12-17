# Rewrite status

Baseline: openASC `6440242`. Targets: existing ATmega2560 front panel and ATmega128
motherboard and driver unit v2. Original Git history and amplifier-control reference are unchanged.

| Area | State |
| --- | --- |
| WMV core, AVR USART2/timer adapter, presence | Rewritten; full address range within fixed capacity, overflow inhibit, host/register tests, oversized-frame isolation and original-source comparison pass |
| Internal and PC serial links | Rewritten; ordered ACK/NACK FIFO, bounded queues, interrupt TX, malformed-frame isolation and preamble timeout tests pass |
| Scheduler and foreground runtime | Rewritten; zero/one-period paths avoid division; bounded elapsed-time catch-up, accurate average millisecond clocks, stable deadlines and wrap tests pass |
| PTT sequencing | Dedicated four-output state machine; delayed polls preserve configured gaps; explicit inhibits stop active sequences; 256 profiles and wrap tests pass |
| Display ownership, GLCD, LCD driver | Editors follow knob focus; hidden status updates avoid redraws; TX/RX zero-selection, changed-range meter writes, separate rates, LCD recovery and pixel-equivalence tests pass |
| Power meter | Per-band meter-reported or custom full scales, configurable 1–16-sample filled bars, full-height raw peak bars, separate text/marker holds, per-sample capture, integer scaling, raw protection, source/band/PTT resets and pixel-equivalence tests pass |
| EEPROM/TWI, RTC configuration | Bounded transfers/page writes; corrupt table addresses block writes; cached band-lock masks retain live peer checks and fault guards; no RTC polling |
| Submenus | Shared union storage, bounded counts/strings, empty-record shortcut handling, division-free wrapping, unchanged knob notification suppression and route checks; tests pass |
| W5100 Ethernet | Two independent read/write clients share a bounded work budget after local controls/display; neither port streams the LCD and Local mode is removed; register/ring-buffer, flood fairness, snapshots and session recovery tests pass |
| Motherboard application, relays, power latch, PS/2 | Rewritten; controller, decoder and interrupt-adapter tests include damaged frames, overflow, release recovery and deferred scan-enable |
| Qt Controller v2 | Network and receive dispatcher rewritten; asynchronous DNS, cancellation, errors, preserved inactivity timer; Rotate, TX/RX and RX A1-A4 click handlers connected; Qt 6.5 release build and socket/UI tests pass |
| Qt Configurator | Qt 6 SerialPort transport; repeat uploads, port discovery/persistence, INI validation and box → GUI → INI readback; Qt tests and firmware packet interoperability pass |
| Setup readback and EEPROM updates | Layout 6 supports eleven bands, five segments and RX 60 m; readback v8 adds radio power/status in 19 spare bytes after v7 CAT options; desktop imports v1–8; capability checks precede writes and incomplete uploads remain in setup; CRC/round-trip tests pass |
| USB CAT and MAIN preamp | Standalone Qt tray bridge with per-user autostart, pause/reconnect and bounded raw forwarding; USB source on the existing front-panel UART; FTDX101/K3 original-setting restore, MAIN/SUB and band/path ownership, K3 AMP2 fallback, TX deferral and BCD independence tested |
| Radio band features | Opt-in FTDX101/K3 band-power verification with an independent PTT inhibit; global menu enable/current-band watts; temporary/permanent frequency status, AUX segment selection, BCD-authoritative bands with matching CAT segments; host and Configurator round trips pass |
| Antenna/band output routing | Band segment deltas retain common outputs using legacy commands; TX-path releases require both links' ACKs and 5 ms; final PTT holdoff remains 200 ms; dedicated RX changes do not inhibit; lost TX-path delivery latches inhibit |
| Driver unit v2 | Validated output commands, 32-bit masks, owner-specific TX/RX cleanup, simultaneous PTT edges and critical ACKs deferred until PTT permits application; ATmega128 USART1 adapter and host tests pass |
| Setup/configurator dispatcher and radio/CAT | Integrated TX profiles for MP/MKV/2000/FTDX101/K3/TS-590/Icom, private reply ownership, configurable TX polling pause and ten-window missing-radio timeout; manual Controller bands retain radio-off monitoring; real UART/parser, route guards and backpressure tested |
| Main menu | Rewritten; bounded rendering/editors, error paging with bus destination/command/reason, no-band/transmit guards and prompt refresh after the final PTT tail tested |
| Application policy and bus events | Separated from board startup; actual sequencer/error/dispatcher integration tests include legacy amplifier packets and independent rotator faults |
| Local/remote inputs, LEDs, station discovery | Shared validated actions; Configurator TX/RX enable policy applies to panel/keypad/remote; one-press RX ANT disable after direct selection; chooser buttons/LEDs follow focus; unchanged selections preserve routes; restart STOP, debounce and live peer interlocks tested |
| Quadrature encoder | Interrupt capture with a 32-event, four-byte direction FIFO; bounded foreground batches before button actions; half-step direction/response, bounce, reversals, startup and overflow tested |
| Rotator commands and AUX releases | Bounded stop retry queue retains physical destinations; AUX releases survive selection changes; failed starts remain visible and are not replayed; shutdown waits for pending stops |
| Shutdown | Dedicated state machine waits for PTT release, relay cleanup and bus completion; offline deadline and configuration-mode tests pass |
| Startup recovery and controlled restart | Owner-specific clears once per discovered/used receiver; pending knob previews cancelled; held-PTT, ACK failures, settling, other-radio ownership and UART-drain tests pass; no per-PTT bus traffic |
| Physical bus, LCD, relay, PS/2, Ethernet validation | Partial operator checks reported, including live setup entry on 2026-12-05; complete hardware qualification remains pending |

## Current branch: radio band features

The `codex/status-panel` branch adds the compact standalone Status Panel and
front-panel **2.1.6-dev** opt-in status snapshots. Controls use the second socket;
forward-power samples come from the existing Raspberry Pi bus analyzer HTTP
interface. No additional bus polling or LCD stream is introduced. Static RAM
is 6,394 bytes (+28), flash 104,668 bytes. See [STATUS_PANEL.md](STATUS_PANEL.md)
for operation, protocol, freshness and validation. The tested 2.1.5 package
remains available as the preceding build; EEPROM settings are unchanged.

Front-panel **2.1.3-dev** on `codex/radio-band-features` adds the requested
per-band radio power, frequency/segment status display, AUX segment steps and
BCD plus CAT segment selection. It starts from packaged commit `6862c9a`.
The Configurator has a separate Radio features tab and imports/saves INI format 3.
The box menu has Radio power ON/OFF and Band power for the currently selected
band. See [RADIO_BAND_FEATURES.md](RADIO_BAND_FEATURES.md).

BCD still owns the band when selected; CAT loss or disagreement retains it and
the last selected segment. Per-band power remains opt-in and requires confirmed
radio acceptance before releasing its own PTT inhibit. Subsequent radio power
adjustments remain untouched. Existing WMV commands, motherboard and driver
behavior are unchanged. The new 19-byte record fits in unused layout-6 space;
existing configurations boot with defaults. Uploads require matching readback 8.

Validation: full host suite including original-driver compatibility, focused
power/radio/UART/display/routing/menu tests, EEPROM defaults/CRC and generated
Configurator upload frames, and 22 Configurator tests including the private
station INIs pass. All AVR targets compile with warnings as errors. The test
package also includes the unchanged Controller and standalone bridge with Qt
runtimes. Package-specific validation is recorded in its BUILD_INFO.json.
Power/preamp hardware verification remains pending; hardware is not programmed
automatically. The user's FTDX101/MK2R+ capture confirms frequency replies arrive
with Router's Forward autoinformation enabled. Requests continue with it off,
but no replies reach the bridge. The setup notes now record that working setting.

The CAT Bridge follow-up adds a separate live traffic window with timestamps,
openASC/radio directions, byte counters, escaped text/hex, connection events and
copy/save. Capturing is limited to the visible window and retains a bounded
history. Thirteen bridge tests pass, including byte preservation with capture
enabled and diagnostics under partial writes/failure. This desktop-only update
does not change firmware, EEPROM or WMV traffic; see
[USB_CAT_BRIDGE.md](USB_CAT_BRIDGE.md#live-cat-traffic-diagnostics).

Front-panel **2.1.4-dev**: live frequency uses the compact `14.250.33`
format (10-Hz resolution), with no prefix or unit. The Radio power and Band power
menus omit `Select ON to retry` and `Next band change`. Failed band-power checks
retry after five seconds in RX, retaining PTT inhibit until full verification,
and stop retrying after success or cancellation. Menu edits do not change a
pending band-entry target. Nothing is reapplied after successful verification.
Six affected host suites pass, including repeated timeouts, TX/preamp deferral,
cancellation, clock wrap, real USB request ownership and recovery, and forwarded
Router reply formats. AVR front-panel compile passes with warnings as errors:
99,728 bytes flash and 6,068 static RAM, with no added static RAM or EEPROM.
The packaged 2.1.3 firmware remains unchanged.

Version 2.1.4 also adds the RX preamp menu: Disabled, IPO / Preamp off, AMP 1
and AMP 2. Its saved choice uses the existing CAT-options record and readback.
Live changes retain the radio's original band/path snapshots, and Disabled
restores them while receiving. The five affected host suites pass, covering
menu bounds/TX guards, EEPROM preservation, restart, live changes and delayed
replies on real UART paths. The subsequent AVR compile uses 100,282 bytes flash
and the same 6,068 static RAM. See [RADIO_CAT.md](RADIO_CAT.md#main-preamp-with-rx-ant).

Version 2.1.4 also serializes FTDX101 USB FT/IF/OI queries with
one outstanding request and a 100 ms reply-to-request gap. The MK2R+/DXLog
sharing problem recurred in a hardware retest with automatic-information
forwarding disabled on both ports. Router received every FT reply promptly but
classified it A-RX. The user then confirmed operation with forwarding enabled;
keep that checkbox enabled on the port used by the bridge. The older working power utility
uses different FA/PC queries, also back-to-back. See [USB_CAT_BRIDGE.md](USB_CAT_BRIDGE.md).

Manual selection of a rejected band now stays Manual instead of restoring
Auto through the internal None fallback. A regression test reproduces this
with the previous band controller and passes with the fix. BAND IN USE covers
rejected requests and clears from current ownership/selection, without clearing
unrelated faults or re-keying a held footswitch. BCD's shared 40/60 code now
uses fresh CAT to distinguish 60 m and otherwise falls back to 40 m; K3 zero
falls back to None. Decoder, routing, warning, menu, remote, input, runtime,
restart and UART/CAT integration checks pass. No EEPROM or wire-format changes
are needed. The final AVR compile uses 101,368 bytes flash and 6,073 bytes static
RAM (five extra RAM bytes across these follow-ups). This revision is the source
for the requested 2.1.4 test package; its BUILD_INFO.json records packaging and
validation results. EEPROM layout 6/readback 8 are unchanged, so a box already
configured with 2.1.3 does not need another settings upload.

Version **2.1.5-dev**: frequency status now includes the selected segment and
TX label, for example `S1 TX: 3.503.33`. Segment changes refresh this field even
at an unchanged frequency; no selected/valid segment displays `S-`.

The same update shortens FTDX101 USB preamp reply gaps from 100 ms to
25 ms and prioritizes preamp actions over unsent routine frequency queries.
An in-flight request or band-power context cannot be interrupted. Both fresh
MAIN-band checks, previous-setting restoration, TX deferral and write readback
are retained. The usual four-step switch removes 225 ms of deliberate gaps;
Router/radio delays still apply. Ordinary polls, power checks, K3 and inline
CAT retain their existing timing. The seven affected host suites pass,
including exact 24/25 ms boundaries, complete enable/restore transactions,
in-flight/partial replies, power-context priority, inline quiet periods,
segment status refresh and the existing TX/band/path guards. The front-panel
AVR compile passes with warnings as errors: 101,524 bytes flash and unchanged
6,073 bytes static RAM. No EEPROM or WMV protocol changes are needed. This is
included in 2.1.5; its BUILD_INFO.json records the package validation results.

BAND IN USE now shows the conflicting peer's band, for example
`Band in use (17m)`, and its openASC bus address. These details come from
existing pings, including cross-band path locks, and refresh when the blocker
changes without re-opening the menu. Once the conflict clears, an automatically
opened warning closes if no other errors remain. Manually opened/navigated
menus stay open. Application, menu, input and display tests pass, including
peer changes, expired ownership and unrelated faults. The AVR compile uses
102,226 bytes flash and 6,076 static RAM (three additional bytes).

Controller map labels now list a station once per shared rotator, even when
it selects several antennas on that tower or receives duplicate peer entries.
Band changes refresh the labels immediately. A TCP-fed UI regression covers
`B1 C`, changes of antenna, duplicates and None. Controller networking, UI
and high-DPI checks pass; the rotator window remains 800 by 600.

Version 2.1.5 also implements a second read/write Ethernet socket,
without LCD frames, on the primary port plus one. Local control/display work
precedes the shared 64-byte network work slice. Clients have independent queues,
parsers, terminal destinations and connection recovery. Initial status/names,
peer selections and cached directions are sent independently. The full host
suite and AVR compile pass: 103,868 bytes flash, 6,366 static RAM. See
[ETHERNET_CONTROL.md](ETHERNET_CONTROL.md) for the protocol, tests and remaining
hardware qualification. No EEPROM or WMV format changes are needed.

## Last test-package changes

The **2.1.8-dev** package combines the no-band antenna-control fix with the
approved dark Controller and compact Configurator. RX ANT stays available at
None; SUB, Rotate, TX/RX and the band's TX/RX antenna buttons are inactive.
The Controller includes restored target markers and the aligned larger radio
status text; its rotator window remains 800 x 600. Only a front-panel update
is needed for the no-band fix, with no EEPROM migration or settings resend.
See [FIRMWARE_2_1_8.md](FIRMWARE_2_1_8.md).

The preceding **2.1.2-dev** package added front-panel USB CAT and MAIN RX preamp
override/restoration for FTDX101D/MP and K3, with the independent background
CAT Bridge, sign-in startup option and configuration pause. It also improved
Configurator field heights and the radio/network groups. These features remain
included in the **2.1.4-dev** test package retained during cleanup. Older distribution
packages were removed during the requested cleanup; their settings were backed
up under `build/retained_build_settings/2026-12-06` before removal. Source and
current build/toolchain directories were retained. See
[USB_CAT_BRIDGE.md](USB_CAT_BRIDGE.md).

The Ethernet menu shows IP, gateway and TCP-port details only after actual
W5100 startup detection. The `codex/bands-segments` branch now adds 60 m/6 m,
configurable 1–5 segments per band, a consolidated TX segment editor and RX 60 m
routing. Controller selection/status, meter settings and map configuration include
the new bands; the rotator window remains 800×600. Missing map entries now clear
old-band state, and rotator indexes/timers are initialised and bounded.

See [BANDS_AND_SEGMENTS.md](BANDS_AND_SEGMENTS.md) for the branch checkpoint,
selective legacy-driver commands, layout migration and detailed validation.
Full configuration is required when upgrading from a pre-layout-6 release.
The 2.1.0-dev package introduced these changes; 2.1.1-dev retains layout 6, so
settings already configured with 2.1.0-dev do not need to be sent again.

The manual-band follow-up applies Manual before loading the requested band,
so CAT data for another band cannot choose its initial relay segment. It also
records whether the radio was already offline when Manual was selected: that
existing state no longer cancels the choice on the next poll. A subsequent
online-to-offline transition still selects None and restores the configured
default after TX releases. Auto, None and restart retain their existing policy;
PTT, setup, shutdown and band-lock checks still reject unsafe selections.
Regression coverage now feeds Controller-format TCP frames through the actual
remote dispatcher and band/relay logic, followed by BCD/CAT polling. Controller
UI tests also click the popup while status arrives from the box.

## Measured build sizes

WinAVR GCC 4.3.3, legacy AVR ABI flags and section garbage collection:

Front-panel 2.1.4-dev includes radio band features, USB CAT/preamp and eleven-band/five-segment
changes on the feature branch. Motherboard and driver source behavior is
unchanged by these features.

| Image | Original flash | Last measured flash | Original static RAM | Last measured static RAM |
| --- | ---: | ---: | ---: | ---: |
| Front panel | 73,416 | 101,368 | 5,814 | 6,073 |
| Motherboard | 7,496 | 6,516 | 1,926 | 1,865 |
| Driver unit v2 | Not measured | 10,446 | Not measured | 917 |

The feature build uses **6,073 bytes static RAM**, leaving **2,119 bytes** for
stack/runtime use, and **101,368 bytes flash**. This adds five bytes RAM and 1,768
bytes flash over packaged 2.1.3 (6,068 RAM / 99,600 flash). MAIN band lookup and
exact Hz are cached per completed CAT frame, avoiding repeated division and
table scans in the idle loop. EEPROM allocation remains 19,712 of 32,768 bytes;
maximum populated record data is 10,430 bytes. Only the active band's complete
segment record is cached. These are compiler/linker measurements, not a hardware
stack high-water measurement.

For comparison, packaged 2.0.7 used 5,843 bytes static RAM and 87,732 bytes flash.
Its flash was 14,316 bytes above the original with integrated CAT profiles,
peak holds, bar averaging, setup support and input/display fixes. Startup
recovery/restart added 92 bytes of static RAM, including two address bitmaps and
the restart display text. Partial display updates and the associated state add
another 29 bytes: 16 for changed ranges and 13 for displayed values/prompts. A
three-byte band-lock cache avoids repeated EEPROM reads and the 44-byte temporary
band record during permission checks. Peak tracking, hold settings and cached
marker positions add another 28 bytes; averaging adds 75 bytes for two histories,
running sums and indices. The focus/background-redraw fixes add no static RAM.
The CAT merge, TX polling option and missing-radio timeout together add 382 bytes
relative to the preceding 75,282-byte flash / 5,431-byte RAM front-panel build.
The 2.0.2 receive-switching/amplifier-policy fixes and first-failure bus diagnostics
add 1,358 bytes of flash and six bytes of static RAM over the 2.0.1 test build.
The 2.0.3 scale extension adds 992 bytes of flash and two bytes of static RAM;
the nine-band scale table stays in EEPROM and only the active value is cached.
The 2.0.4 amplifier power-off label adds 26 bytes of flash and no static RAM.
Live setup entry in 2.0.5 adds 796 bytes of flash and 16 bytes of static RAM.
The 2.0.6 encoder batching fix adds 78 bytes of flash and no static RAM.
The 2.0.7 Local mode restart default and menu prompt fixes add 30 bytes of flash
and no static RAM. Those 2.0.x changes kept the legacy EEPROM layout. The 2.1
feature uses layout 6 while retaining WMV framing and relay commands.
The linked image no longer contains
malloc/free; fixed UART rings replace the old
radio/configurator allocation. RAM values exclude the stack, so the current RAM
total is not a guarantee of stack headroom. All three AVR builds treat warnings
as errors. The Qt build retains some Qt 5 API deprecation warnings under Qt 6.

Programmer's Notepad projects now list the active source files used by the build.
Unused motherboard sources remain grouped as legacy reference, not active code.
The two encoder vectors share one compiled handler and avoid an out-of-line
capture call; this reduces duplicate code and interrupt register saves.
Discovery no longer sorts the station list under a table-wide interrupt lock on
every ping. Foreground list construction and interlock checks take short per-peer
snapshots; the redundant six-byte address cache is removed.

The default builds use ISP. The [paired bootloader build](FIRMWARE_UPDATES.md)
adds Configurator updates for both boards. The unsupported legacy setup bootloader
command now returns NACK instead of using the old truncated function-pointer
jump. Normal reset still waits for the physical completion of its ACK. Local
motherboard TX/RX combination commands remain unsupported as in the original;
the front panel now rejects those routes and inhibits PTT instead of treating
ignored local commands as successful switching. External drivers provide that function.

Startup output reconciliation and controlled restart are implemented and covered
by host integration tests. Complete TX/RX cleanup requires the rewritten driver.
Hardware qualification and unexpected resets during TX remain pending by agreement:
driver PTT inputs depend on the resetting panel's TX ACTIVE signal. See DRIVER_UNIT_V2.md.
Passing software tests
and compiling images do not establish that all legacy bugs are fixed. Radio-sense
callbacks and amplifier segment-selection-only actions remain legacy no-ops;
their intended hardware behavior needs specification. More bands and frequency slots
remain planned features in FUTURE_WORK.md. Missing-PING driver cleanup is explicitly
deferred until after the user's initial tests; it remains disabled. Configurator readback is implemented;
see CONFIGURATOR.md for firmware requirements and hardware validation steps.
