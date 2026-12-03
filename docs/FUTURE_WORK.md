# Requested future work

These are follow-up features, not additions to the current firmware rewrite.

- Support more amateur-radio bands.
- Add frequency slots and their associated settings/selection behavior.
- Add readback to the Qt openASC configurator: retrieve the front panel's
  stored settings and save them to a settings file. The current configurator
  only writes settings to the panel. Keep write compatibility, define a
  versioned file format, and transfer settings in bounded chunks to fit AVR RAM.

Before increasing band/slot counts, review the on-wire band identifiers,
EEPROM layout, configurator format and measured RAM/stack budgets together.
The current rewrite retains the existing EEPROM record layouts and bus protocol.
Avoid allocating all future band configurations in RAM; load the active records
from EEPROM as the current firmware does.
