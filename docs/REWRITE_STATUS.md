# Rewrite status

Baseline: openASC `f37df21`. Targets: existing ATmega2560 front panel and ATmega128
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
| W5100 Ethernet | Nonblocking socket engine; Local mode suppresses only display transmission and restart restores the Configurator default; RX selection changes send status without waiting for the heartbeat; register/ring-buffer, change coalescing and session tests pass |
| Motherboard application, relays, power latch, PS/2 | Rewritten; controller, decoder and interrupt-adapter tests include damaged frames, overflow, release recovery and deferred scan-enable |
| Qt Controller v2 | Network and receive dispatcher rewritten; asynchronous DNS, cancellation, errors, preserved inactivity timer; Rotate, TX/RX and RX A1-A4 click handlers connected; Qt 6.5 release build and socket/UI tests pass |
| Qt Configurator | Qt 6 SerialPort transport; repeat uploads, port discovery/persistence, INI validation and box → GUI → INI readback; Qt tests and firmware packet interoperability pass |
| Setup readback and EEPROM updates | Layout 6 supports eleven bands, five segments and RX 60 m; readback v7 adds CAT source/preamp options in six spare bytes; desktop imports v1–7; capability checks precede writes and incomplete uploads remain in setup; CRC/round-trip tests pass |
| USB CAT and MAIN preamp | Standalone Qt tray bridge with per-user autostart, pause/reconnect and bounded raw forwarding; USB source on the existing front-panel UART; FTDX101/K3 original-setting restore, MAIN/SUB and band/path ownership, K3 AMP2 fallback, TX deferral and BCD independence tested |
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

## Current source changes (not yet packaged)

Front-panel **2.1.2-dev** adds CAT through the existing front-panel USB port and
MAIN RX preamp override/restoration for FTDX101D/MP and K3. The separate
`openASC_CAT_Bridge` tray application connects that port to microHAM Router's
2nd CAT port, can start at sign-in, and releases both ports when paused for
configuration. The Configurator selects the CAT source and RX preamp option;
its first page now uses normal-height controls and distinct radio, configuration
connection and WMV-network groups. See [USB_CAT_BRIDGE.md](USB_CAT_BRIDGE.md)
and [RADIO_CAT.md](RADIO_CAT.md).

BCD still owns the band when selected, including while CAT changes the preamp;
preamp transactions no longer delay BCD polling. CAT segments alongside BCD,
per-band radio power and frequency/segment status display remain on the
[future-work list](FUTURE_WORK.md). The radio/controller WMV protocol, motherboard
and driver firmware are unchanged. EEPROM allocation and layout-6 ready marker
are unchanged; a six-byte extension holds the new options. Existing layout-6
settings boot with the new options off/default, and the matching Configurator
uses readback protocol 7 when sending new settings.

Validation: full host suite including original-driver compatibility, focused
radio/UART/decoder/preamp integration, EEPROM defaults/CRC and Configurator
upload frames, 21 Configurator tests (including the private station INIs), nine
background bridge tests and executable startup/single-instance checks pass.
ATmega2560 compilation passes with warnings as errors. Real radio/MK2R+ tests
remain pending. No new distribution package or Windows startup registration
was created during development.

## Last test-package changes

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

Front-panel 2.1.2-dev includes the USB CAT/preamp and eleven-band/five-segment
changes on the feature branch. Motherboard and driver source behavior is
unchanged by these features.

| Image | Original flash | Last measured flash | Original static RAM | Last measured static RAM |
| --- | ---: | ---: | ---: | ---: |
| Front panel | 73,416 | 94,318 | 5,814 | 6,009 |
| Motherboard | 7,496 | 6,516 | 1,926 | 1,865 |
| Driver unit v2 | Not measured | 10,446 | Not measured | 917 |

The feature build uses **6,009 bytes static RAM**, leaving **2,183 bytes** for
stack/runtime use, and **94,318 bytes flash**. USB CAT/preamp support adds 59 bytes
RAM and 4,128 bytes flash over packaged 2.1.1 (5,950 RAM / 90,190 flash). MAIN
band lookup is cached per completed CAT frame, avoiding repeated division and
table scans in the idle loop. EEPROM allocation remains 19,712 of 32,768 bytes;
maximum populated record data is 10,411 bytes. Only the active band's complete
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

The boards are programmed via ISP. The unsupported legacy setup bootloader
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
