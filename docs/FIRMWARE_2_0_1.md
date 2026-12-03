# Firmware 2.0.1 development review

These source changes improve encoder, rotator, power-meter and peer handling in
the front panel, and PS/2 receive recovery in the motherboard. The original bus protocol, internal serial
commands and EEPROM layout are unchanged. The existing Qt Configurator readback
and Controller packages remain compatible. The front-panel version is 2.0.1;
the motherboard image is identified by the build's source commit and SHA-256.
Compiler checks have been run, but no new distribution package has been created.

## Changes

- The quadrature encoder captures both phase edges in short interrupts instead
  of relying on foreground polling. Completed half-steps are consumed by the
  foreground in arrival order, preserving the original direction and sensitivity.
  The state table filters contact bounce and resynchronizes after ambiguous
  transitions. Up to
  32 completed steps are buffered; further steps are dropped until space is free.
  The direction buffer uses four bytes. Including the additional rotator fixes,
  the front-panel changes add 20 bytes of static RAM over the previous 2.0.0 build.
- Releasing PTT exits the transient power-meter view even if its source was
  changed during transmission. Band/source changes clear old meter samples and
  scale, so readings from the previous source are not used on the new selection.
  Open menus retain display ownership.
- Damaged or incomplete PS/2 frames and FIFO overflow invalidate the pending
  release prefix. A subsequent key press cannot be mistaken for that release.
  Periodic scan-enable waits for an idle receive/delivery path.
  Tests include a flipped start, stop, parity or data bit followed by another key.
- AUX rotation buttons remember the physical rotator selected when pressed.
  Releasing a button stops that target even after the selection or band changes.
  Stop requests are retained across bus backpressure; failed movement commands
  are reported and never deferred past a subsequent stop. A failed heading
  command keeps the editor open. Shutdown releases held AUX controls and waits
  for pending stops within its existing timeout. The stop queue has six unique
  destination slots; overflow reports an error without overwriting accepted
  stops, and local AUX release requests keep retrying if staging is full.
- Oversized Ethernet, serial and WMV frames are discarded to their declared
  end. Their payload cannot be interpreted as a fresh control command or SYNC.
  A stray serial preamble expires instead of consuming the next valid packet.
- Ethernet reconnects clear the old terminal destination. Direct remote actions
  wake the display, and heading decoding treats both bytes as unsigned.
- Discovery accepts any configured address from 1 through 254 within the existing
  25-peer table. Band interlocks check every tracked radio, including those outside
  the six-entry display list. Short or invalid mainbox PINGs cannot erase a known
  band. If the table fills, it retains existing peers, reports `Bus receive full`
  and inhibits PTT until restart; clearing the error menu cannot override this.
  Expired slots are reusable after their timeout has been reported.
- Regular pings and expiry no longer rebuild a sorted display list with
  interrupts disabled. The foreground sorts short per-peer snapshots when needed;
  removing the duplicate list also saves six bytes of static RAM.
- Startup rejects a corrupted radio-model identifier. Existing identifiers and
  configuration layouts remain unchanged. Editor projects now list the active
  implementation and label unused motherboard sources as legacy reference.

## Validation and weekend checks

The full host regression suite and both AVR builds pass with warnings treated
as errors. Tests cover encoder direction, half-steps, bounce, reversals, startup
phases, invalid transitions, queue wrap and overflow; PS/2 damaged frames,
timeouts, overflow and delivery backpressure; meter source/band/PTT changes;
and rotator stop retries, AUX target retention and shutdown drain behaviour.
Malformed-stream tests exercise every oversized length and embedded-frame offset.
They also check that embedded ACKs cannot acknowledge pending transmissions.
Discovery tests cover every valid address, radio-list ordering, peers beyond the
display limit, malformed status, capacity overflow and safe slot reuse.
Host GCC analysis completed without diagnostics for 35 production modules; the
hardware-specific SPI adapter was checked by the AVR build rather than that host
analysis, whose register mock does not include SPI.
Software tests do not establish physical timing or mechanical behaviour.

The front-panel image can be tested with the old motherboard firmware. Update
the motherboard as well to test the PS/2 recovery changes. Program via ISP,
retaining the existing hardware fuse settings and station EEPROM settings.

1. Turn the encoder slowly and quickly in both directions. Check direction and
   steps per detent in menus, RX selection, submenus and rotator-heading editing.
   Reverse near an editor limit and repeat while the LCD, Ethernet and bus are busy.
2. Leave a menu open while meter traffic arrives and PTT changes. It must remain
   in the menu. Change the meter source to AUTO with no band meter configured,
   then release PTT and close the menu; the power view must not remain stuck.
3. Change band or meter source and confirm that the previous readings disappear
   until the selected source reports fresh data.
4. With the new motherboard image, check keypad/keyboard releases and reconnect
   the keyboard. Confirm there are no unrelated commands and that keys still
   work across the periodic scan-enable interval.
5. Hold an AUX rotation button, change the selected antenna or band, then release
   it. Confirm the original rotator stops. Repeat under bus load and while
   requesting shutdown. Check that a rejected heading command keeps its editor
   open for retry.

| Image | MCU | Flash bytes | Static RAM bytes |
| --- | --- | ---: | ---: |
| Front panel | ATmega2560 | 69,108 | 5,196 |
| Motherboard | ATmega128 | 6,246 | 1,863 |

Static RAM excludes stack use. Hardware testing and loaded interrupt/stack
measurements remain pending. The previous `firmware-2.0.0-163b850` bundle is
preserved alongside this candidate for comparison.
