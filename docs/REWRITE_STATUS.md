# Rewrite status

Baseline: openASC `f37df21`. Targets: existing ATmega2560 front panel and ATmega128
motherboard. Original Git history and amplifier-control reference are unchanged.

| Area | State |
| --- | --- |
| WMV core, AVR USART2/timer adapter, presence | Rewritten; host/register tests and original-source comparison pass |
| Internal and PC serial links | Rewritten; bounded queues, interrupt TX, retry/timeout tests pass |
| Scheduler and foreground runtime | Rewritten; stable deadlines, overflow handling, wrap tests pass |
| PTT sequencing | Dedicated four-output state machine; overlap, release, re-key, lock and wrap tests pass |
| Display ownership, GLCD, LCD driver | Rewritten; actual-renderer and failed-LCD tests pass |
| Power meter | Integer scaling; live pickup type changes and saturation tested |
| EEPROM/TWI, RTC configuration | Bounded transfers and page writes; mock EEPROM tests pass; no RTC polling |
| Submenus | Shared union storage, bounded counts/strings, route checks; tests pass |
| W5100 Ethernet | Nonblocking socket engine; simulated register/ring-buffer tests pass |
| Motherboard application, relays, power latch, PS/2 | Rewritten; controller/PS2 decoder tests pass |
| Qt Controller v2 | Network and receive dispatcher rewritten; Qt 6.5 builds; socket/UI tests pass |
| Antenna/band output routing | Rewritten; bounded queued routing, break-before-make groups, sparse RX slots and PTT guards tested |
| Setup/configurator dispatcher and radio/CAT | Rewritten; validated legacy writes, allocation-free UART bridge, Kenwood/Icom parsers and backpressure tested |
| Main menu | Rewritten; bounded rendering/editors, error paging, no-band and transmit guards tested |
| Remaining application/input/shutdown paths | Audit and further rewrite in progress |
| Physical bus, LCD, relay, PS/2, Ethernet validation | Not performed; hardware required |

## Measured build sizes

WinAVR GCC 4.3.3, legacy AVR ABI flags and section garbage collection:

| Image | Original flash | Current flash | Original static RAM | Current static RAM |
| --- | ---: | ---: | ---: | ---: |
| Front panel | 73,416 | 66,632 | 5,814 | 5,173 |
| Motherboard | 7,496 | 5,660 | 1,926 | 1,855 |

Front-panel static RAM is reduced by 641 bytes and flash by 6,784 bytes. The
linked image no longer contains malloc/free; fixed UART rings replace the old
radio/configurator allocation. RAM values exclude the stack, so the current RAM
total is not a guarantee of stack headroom. Inherited application warnings remain.

The legacy bootloader entry expression is retained. AVR disassembly shows its
function pointer truncates to word address 0xfe00 with EIND=0; the installed
bootloader image and intended entry address must be verified before that feature
can be qualified. No bootloader image was found in the repository. Local
motherboard TX/RX combination commands remain unsupported as in the original;
external driver units provide that function.

The full rewrite remains in progress. Passing software tests and compiling images
do not replace hardware qualification or establish that all legacy bugs are fixed.
