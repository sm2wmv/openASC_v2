# Requested future work

These are follow-up features, not additions to the current firmware rewrite.

- Fix the horizontal position of the Controller power meter’s **SWR** label.
  Reserve a separate value column wide enough for the longest supported VSWR
  reading, with a visible gap at normal and high DPI.
- In the front panel’s **Antenna status** menu, show the configured antenna name
  beside the checkbox on the current band. Keep the name visible when disabled.
  Show an unused slot such as A4 as `[ ] N/A` and skip it when turning the knob.
  Verify that disabling an active antenna still disconnects it.
- The Controller now uses native antenna/status text and PC menu pages without
  LCD streaming. Both TCP ports provide identical status and control;
  see [ETHERNET_CONTROL.md](ETHERNET_CONTROL.md). Further separation into movable
  panels for individual tasks remains possible future work. The compact Status
  Panel provides analyzer power and an optional support-operator window;
  see [STATUS_PANEL.md](STATUS_PANEL.md).
- A possible buttonless openASC v2 box would retain radio/bus interfaces and
  autonomous sequencing/PTT protection, with external buttons and PC control.
  Local control responsiveness takes priority over remote display/update rates.
  Hardware design and removing the existing panel controls are later projects.

- Support further amateur-radio bands beyond the eleven currently implemented.
- Add frequency slots and their associated settings/selection behavior.
- Improve access to multiple antenna submenu types on the same band, so array
  direction and stack phasing can be controlled independently. SJ2W currently
  uses 40 m A4 (3/3el BOP) as a phasing variant of A1 because of the submenu
  limitation. Review the existing per-antenna submenu storage and local/remote
  selection paths before changing the interface; preserve old configurations.
  The Status Panel can already group A1/A4 as one physical support-operator feed.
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

The `codex/radio-band-features` branch implements the 2026-12-05 suggestions:
per-band radio power with verified PTT release (FTDX101D/MP and K3), a global
menu enable and current-band power editor, permanent/temporary frequency status,
AUX previous/next segment with a temporary range display, and BCD band selection
with independent CAT segments/preamp/power. See
[RADIO_BAND_FEATURES.md](RADIO_BAND_FEATURES.md) for behavior and validation.
Its matching 2.1.3 test package is based on the preserved 2.1.2 package.
Additional power-control radio profiles remain future work.

The `codex/bands-segments` branch implements 60 m, 6 m and a per-band count of
1–5 segments. See [BANDS_AND_SEGMENTS.md](BANDS_AND_SEGMENTS.md) for EEPROM
layout 6, mixed-firmware behavior and validation. Frequency-slot expansion beyond
this remains future work; continue to cache only the active records in RAM.

The owner's reported EEPROM marking `4256BWP` is consistent with the ST M24256-BW:
32,768 bytes with 64-byte pages ([datasheet](https://www.st.com/resource/en/datasheet/m24256-bw.pdf)).
The new allocation uses 19,712 bytes, leaving 13,056 bytes beyond its slots.
The MCU's separate EEPROM still stores only the startup marker. Stack headroom
must also be checked on hardware before adding substantially more runtime state.

## Controller follow-ups deferred on 2026-12-09

Finish the disconnect fix before changing these controls:

- SUB should open a small window showing the selected antenna's submenu choices,
  such as 4-SQ direction or a stack's vertical lobe, separate from the Box menu.
- An unconfigured antenna button should show only its label (for example TX A2),
  without a heading or any additional text.

Additional changes implemented during the 9 December testing session:
- SUB is inactive when the current band's antenna metadata contains no submenu.
- Segment and amplifier status occupy the Controller footer's right side;
  peer entries configured with bus address 0 remain blank.
- Status and support panels reserve their warning and four antenna rows and
  keep fixed dimensions. The support mapping dialog uses dark table headers.
- Clearing errors retains No bus sync and its PTT lock while the transport
  remains unsynchronized. It can be acknowledged once synchronization returns.

The reported analyzer capture interruptions were reproduced with the Controller
power meter enabled and stopped when it was disabled. The selected source was
Legacy bus gateway; the Pi analyzer requires Raspberry Pi analyzer and its HTTP
URL. No bus-transmit change has been attributed to that report. Validate the
HTTP-source selection at the station before pursuing a firmware timing change.
