# Requested future work

These are follow-up features, not additions to the current firmware rewrite.

- Support more amateur-radio bands.
- Add frequency slots and their associated settings/selection behavior.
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
Per-band bargraph scales are implemented in front-panel 2.0.3 and the matching
Configurator, with meter-reported or custom watt scales and unchanged protection.

The `codex/bands-segments` branch implements 60 m, 6 m and a per-band count of
1–5 segments. See [BANDS_AND_SEGMENTS.md](BANDS_AND_SEGMENTS.md) for EEPROM
layout 6, mixed-firmware behavior and validation. Frequency-slot expansion beyond
this remains future work; continue to cache only the active records in RAM.

The owner's reported EEPROM marking `4256BWP` is consistent with the ST M24256-BW:
32,768 bytes with 64-byte pages ([datasheet](https://www.st.com/resource/en/datasheet/m24256-bw.pdf)).
The new allocation uses 19,712 bytes, leaving 13,056 bytes beyond its slots.
The MCU's separate EEPROM still stores only the startup marker. Stack headroom
must also be checked on hardware before adding substantially more runtime state.
