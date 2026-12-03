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
| Antenna/band output routing | Rewrite pending; active configuration no longer changes during band permission checks |
| Setup/configurator dispatcher and radio/CAT | Rewrite pending; retain existing write protocol and EEPROM layout |
| Remaining application/menu/input paths | Audit and further rewrite in progress |
| Physical bus, LCD, relay, PS/2, Ethernet validation | Not performed; hardware required |

## Measured build sizes

WinAVR GCC 4.3.3, legacy AVR ABI flags and section garbage collection:

| Image | Original flash | Current flash | Original static RAM | Current static RAM |
| --- | ---: | ---: | ---: | ---: |
| Front panel | 73,416 | 72,780 | 5,814 | 4,794 |
| Motherboard | 7,496 | 5,660 | 1,926 | 1,855 |

Front-panel static RAM is reduced by 1,020 bytes. These values exclude stack and
heap; remaining legacy radio/configurator allocations still need removal. The
current RAM total is not a guarantee of stack headroom. There are inherited
compiler warnings in application modules still being rewritten.

The full rewrite remains in progress. Passing software tests and compiling images
do not replace hardware qualification or establish that all legacy bugs are fixed.
