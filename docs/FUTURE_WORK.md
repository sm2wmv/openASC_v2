# Requested future work

These are follow-up features, not additions to the current firmware rewrite.

- Support more amateur-radio bands.
- Add frequency slots and their associated settings/selection behavior.
- Frequency in the front-panel status field (requested 2026-12-05): offer
  current CAT frequency as a normal status-field choice, or show it temporarily
  for a configurable number of seconds after a frequency change, then restore
  the configured default (for example amplifier standby/power status). Repeated
  changes should refresh the temporary display deadline. Missing/stale CAT data
  must not be presented as a live frequency. Respect menu ownership and existing
  priority messages; this is not a request to restore the removed Controller
  main-window status bar.
- Manual band segments without CAT (requested 2026-12-05): configurable AUX
  button functions for previous/next segment, limited to the active band's
  configured 1–5 segments. Briefly show the selected segment's frequency range
  for the configured status-display duration, then return to the default.
  Use the existing segment-change path, relay deltas, sequencing and TX guards.
  This supplies local segment selection on a box with no CAT connection; it
  does not send a radio frequency command. Defer implementation until after the
  current USB CAT bridge/preamp work.
- Hybrid BCD + CAT (discussed 2026-12-05): keep BCD authoritative for band
  selection, with CAT independently supplying frequency for segment selection
  and future radio power commands. A CAT frequency may select a segment only
  when it belongs to the BCD-selected band; missing/disagreeing CAT must never
  replace or clear a valid BCD band. Define segment fallback on initial band
  entry and CAT loss, and retain all TX/relay guards. An enabled power-setting
  policy still requires verified radio acceptance before releasing its inhibit.
  The current preamp feature already supports CAT enabled with BCD decoding;
  its transactions do not block motherboard BCD polling. Automatic CAT segment
  selection in BCD mode remains future work.
- Set radio transmit power once at each band change (requested 2026-12-05).
  Configure a power level for each band in both the front-panel menu and the
  Configurator, with a front-panel menu option to disable this feature. When
  enabled, inhibit PTT while sending the new level and reading it back. A
  rejected command, missing reply or mismatched level must leave this feature's
  PTT inhibit active; a successful confirmation releases only its own inhibit.
  After confirmation, do not monitor or enforce power: changes made directly
  on the radio remain untouched until the next band change. Turning the feature
  off must remove only its own inhibit, preserving all other transmit guards.
  Defer implementation until after the USB CAT bridge/preamp work. Define
  model-specific power ranges and units, bounded verification, behavior during
  TX and rapid band changes, and startup/None behavior before implementation.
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
