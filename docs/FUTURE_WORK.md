# Requested future work

These are follow-up features, not additions to the current firmware rewrite.

- Support more amateur-radio bands.
- Add frequency slots and their associated settings/selection behavior.
- Per-band power-meter bargraph scale: select either the meter's reported full
  scale or a configured full-scale power for that band (for example 3 kW or
  10 kW). Deferred until the current firmware has been tested; keep protection
  thresholds separate from this display-only setting.
- FinnPA controller improvements are a separate later project; its code remains
  untouched by the current front-panel/motherboard/driver review.
- Protection for unexpected front-panel resets during TX is deferred. Driver PTT
  inputs are wired to the panel's TX ACTIVE output. The current work implements
  controlled restart and startup recovery without adding per-PTT bus traffic.
- Driver-board cleanup of outputs owned by a box that stops sending PINGs.
  Explicitly deferred by the user on 2026-12-04 until after testing this version.
  Missing-PING cleanup remains disabled in the current firmware.

The driver cleanup needs a deliberately long timeout and a reviewed recovery path.
Silence on the bus is not evidence that RF has stopped: timeout alone must not
release relays during transmission. Before implementing it, define and test the
hardware interlocks, release sequencing and behavior when the PTT indication itself
is missing or faulty. Cleanup must affect only the absent owner's outputs and
combinations. Recovery of PINGs, bus congestion/SYNC loss, prolonged transmission,
clock wrap and restart must be covered before enabling automatic release.

Configurator readback is now implemented: read a box into the GUI and use the
normal Save command to create an INI. See [CONFIGURATOR.md](CONFIGURATOR.md).

Before increasing band/slot counts, review the on-wire band identifiers,
EEPROM layout, configurator format and measured RAM/stack budgets together.
The current rewrite retains the existing EEPROM record layouts and bus protocol.
Avoid allocating all future band configurations in RAM; load the active records
from EEPROM as the current firmware does.

The owner's reported EEPROM marking `4256BWP` is consistent with the ST M24256-BW:
32,768 bytes with 64-byte pages ([datasheet](https://www.st.com/resource/en/datasheet/m24256-bw.pdf)).
The current external EEPROM allocation reserves addresses 0..19071, leaving
13,696 bytes beyond those slots. The populated records themselves occupy at most
8,036 bytes; the difference is legacy slot padding and gaps. The MCU's separate
4,096-byte EEPROM is only used for the startup marker. Estimated allocation for
11 bands with four or five segments is 22,528 bytes with the existing slot approach,
which fits the external chip. RAM/stack headroom and format migration still need
review before that expansion; no bands, segments or EEPROM addresses change here.
