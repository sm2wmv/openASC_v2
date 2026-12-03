# Requested future work

These are follow-up features, not additions to the current firmware rewrite.

- Support more amateur-radio bands.
- Add frequency slots and their associated settings/selection behavior.

Configurator readback is now implemented: read a box into the GUI and use the
normal Save command to create an INI. See [CONFIGURATOR.md](CONFIGURATOR.md).

Before increasing band/slot counts, review the on-wire band identifiers,
EEPROM layout, configurator format and measured RAM/stack budgets together.
The current rewrite retains the existing EEPROM record layouts and bus protocol.
Avoid allocating all future band configurations in RAM; load the active records
from EEPROM as the current firmware does.
