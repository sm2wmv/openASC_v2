# Rewrite status

Baseline: openASC `f37df21`. Targets: existing ATmega2560 front panel and ATmega128
motherboard. Original Git history and amplifier-control reference are unchanged.

| Area | State |
| --- | --- |
| WMV core, AVR USART2/timer adapter, presence | Rewritten; full address range within fixed capacity, overflow inhibit, host/register tests, oversized-frame isolation and original-source comparison pass |
| Internal and PC serial links | Rewritten; ordered ACK/NACK FIFO, bounded queues, interrupt TX, malformed-frame isolation and preamble timeout tests pass |
| Scheduler and foreground runtime | Rewritten; bounded elapsed-time catch-up, accurate average millisecond clocks, stable deadlines and wrap tests pass |
| PTT sequencing | Dedicated four-output state machine; overlap, release, re-key, lock and wrap tests pass |
| Display ownership, GLCD, LCD driver | Rewritten; actual-renderer and failed-LCD tests pass |
| Power meter | Integer scaling; live pickup types, saturation, source/band sample reset and PTT view release tested |
| EEPROM/TWI, RTC configuration | Bounded transfers/page writes; corrupt table addresses block writes; explicit recovery and storage tests pass; no RTC polling |
| Submenus | Shared union storage, bounded counts/strings, route checks; tests pass |
| W5100 Ethernet | Nonblocking socket engine; register/ring-buffer tests pass; oversized command isolation and terminal-session reset tested |
| Motherboard application, relays, power latch, PS/2 | Rewritten; controller, decoder and interrupt-adapter tests include damaged frames, overflow, release recovery and deferred scan-enable |
| Qt Controller v2 | Network and receive dispatcher rewritten; asynchronous DNS, cancellation, errors, preserved inactivity timer; Qt 6.5 release build and socket/UI tests pass |
| Qt Configurator | Qt 6 SerialPort transport; repeat uploads, port discovery/persistence, INI validation and box → GUI → INI readback; Qt tests and firmware packet interoperability pass |
| Setup readback and EEPROM updates | Versioned CRC-checked chunks retain the AVR EEPROM ABI; unchanged page segments skip writes; storage/error tests pass |
| Antenna/band output routing | Rewritten; bounded queued routing, break-before-make groups, sparse RX slots and PTT guards tested |
| Setup/configurator dispatcher and radio/CAT | Rewritten; validated legacy writes, allocation-free UART bridge, Kenwood/Icom parsers and backpressure tested |
| Main menu | Rewritten; bounded rendering/editors, error paging, no-band and transmit guards tested |
| Application policy and bus events | Separated from board startup; actual sequencer/error/dispatcher integration tests include legacy amplifier packets and independent rotator faults |
| Local/remote inputs, LEDs, station discovery | Shared validated actions, independent debounce, dirty-state coalescing, own-station reservation; interlocks include peers beyond the display list; tests pass |
| Quadrature encoder | Interrupt capture with a 32-event, four-byte direction FIFO; original half-step direction/response retained; bounce, reversals, startup and overflow tested |
| Rotator commands and AUX releases | Bounded stop retry queue retains physical destinations; AUX releases survive selection changes; failed starts remain visible and are not replayed; shutdown waits for pending stops |
| Shutdown | Dedicated state machine waits for PTT release, relay cleanup and bus completion; offline deadline and configuration-mode tests pass |
| Physical bus, LCD, relay, PS/2, Ethernet validation | Not performed; hardware required |

## Measured build sizes

WinAVR GCC 4.3.3, legacy AVR ABI flags and section garbage collection:

| Image | Original flash | Current flash | Original static RAM | Current static RAM |
| --- | ---: | ---: | ---: | ---: |
| Front panel | 73,416 | 69,108 | 5,814 | 5,196 |
| Motherboard | 7,496 | 6,246 | 1,926 | 1,863 |

Front-panel static RAM is reduced by 618 bytes and flash by 4,308 bytes. The
linked image no longer contains malloc/free; fixed UART rings replace the old
radio/configurator allocation. RAM values exclude the stack, so the current RAM
total is not a guarantee of stack headroom. Both AVR builds now treat warnings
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
external driver units provide that function.

The software rewrite is ready for hardware qualification. Passing software tests
and compiling images do not establish that all legacy bugs are fixed. Radio-sense
callbacks and amplifier segment-selection-only actions remain legacy no-ops;
their intended hardware behavior needs specification. More bands and frequency slots
remain planned features in FUTURE_WORK.md. Configurator readback is implemented;
see CONFIGURATOR.md for firmware requirements and hardware validation steps.
