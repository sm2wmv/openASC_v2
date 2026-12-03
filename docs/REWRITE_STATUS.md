# Rewrite status

Baseline: openASC `f37df21`. Targets: existing ATmega2560 front panel and ATmega128
motherboard. Preserve bus and internal-link formats, commands, connector mappings,
configuration layouts and observable station-control functions.

| Area | State |
| --- | --- |
| Independent WMV protocol core | Implemented and host tested |
| Front-panel AVR bus adapter | Implemented, register-model tested, AVR built |
| Presence tracking | Rewritten and host tested |
| Legacy byte/slot comparison | Passing against unchanged downloaded firmware |
| Front-panel scheduler and event queue | Rewrite pending |
| Front-panel PTT sequencing and locks | Rewrite pending |
| Front-panel command dispatch | Rewrite pending |
| Antenna, band, rotator, radio/CAT, UI, EEPROM and Ethernet modules | Rewrite pending |
| Motherboard application, outputs and PS/2 | Rewrite pending |
| Internal/computer serial transports | Rewrite pending |
| Mixed old/new physical bus and full hardware regression | Pending hardware validation |

## Reconstructed behavior

The front panel owns station settings, band/antenna selection, interlocks, PTT
sequencing, radio CAT/BCD interaction, rotator and amplifier requests, power-meter
display, menu/LCD/LED state, EEPROM persistence and Ethernet/PC control. It talks
to remote devices over WMV and sends local relay/AUX commands to the motherboard.

The motherboard applies local relay/AUX outputs, reads BCD input, forwards PS/2
key events, handles the power button and supply latch, and exposes the computer
serial link. Its current makefile excludes several older `computer_*`, PS/2 and
remote-control source files in the folder; the executable behavior must be traced
through the active build, not inferred from filenames alone.

## Baseline and first integration

Using WinAVR GCC 4.3.3 with the legacy ABI flags and section garbage collection:

| Image | Baseline flash / static RAM | With new WMV bus |
| --- | --- | --- |
| Front panel | 73,416 / 5,814 bytes | 75,816 / 5,829 bytes |
| Motherboard | 7,496 / 1,926 bytes | unchanged at this stage |

Static RAM does not include stack use. Both full images build; inherited warnings
remain in application code. New protocol and adapter tests compile with warnings
as errors. The installed XC8 GCC wrapper is unsuitable here because its package
lacks the ATmega2560 header; the build selects WinAVR instead.

## Confirmed defects to address during application rewrite

* Relay command indexes can underflow or exceed the physical twelve outputs.
* Front-panel message handlers read short payloads without length validation.
* Front-panel event insertion can evict the last scheduled event when full.
* Timing and application work run inside the front-panel timer interrupt.
* Internal communication uses a single mutable receive staging buffer, ignores
  NACK due to a duplicate ACK condition, and sends blocking replies in an ISR.
* Motherboard PS/2 transmit delays run inside its timer interrupt; its power-button
  path blocks message service, and startup code clears the power-latch DDR bit.
* Several command IDs and critical-list entries are duplicated or omitted.

The rewrite is not complete until the pending application modules are replaced
and behavior tests cover their preserved functions. A compiling image alone is
not a release acceptance criterion.
