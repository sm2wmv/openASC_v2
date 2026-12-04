# Firmware 2.0.1 development review

These source changes improve routing, sequencing, encoder, rotator, power-meter
and peer handling in the front panel, PS/2 recovery in the motherboard, and output
control in driver unit v2. The original bus packet formats, internal serial
commands and existing EEPROM records are unchanged. Peak holds and bar averaging use a separate
eight-byte extension. The radio TX polling option uses a six-byte extension and
version 3 setup readback; use the updated Configurator for these settings and
readback. It also reads older v1/v2 firmware. The Controller remains compatible.
The front-panel version is 2.0.1;
the motherboard and driver images are identified by source commit and SHA-256.
Compiler checks have been run, but no new distribution package has been created.

## Changes

- The completed CAT branch is integrated: FT-1000MP/MKV, FT-2000, FTDX101D/MP,
  K3, TS-590S/SG and Icom CI-V TX profiles resolve TX frequency, including split
  and supported TX offsets. Logger reply isolation and existing profile IDs are
  retained; FT-1000D and Flex remain deferred. See [CAT details](RADIO_CAT.md).
- **Don't poll radio during TX** defaults on in the Configurator and persists
  through box readback and INI files. Turning it off permits read-only polls,
  while all band/antenna changes retain their PTT guards. Ten unanswered response
  windows (normally 20 seconds) clear the AUTO band; PTT restarts the allowance
  after release. Passive monitoring is excluded. No new heartbeat or forced
  retries are sent, and stale selector-only replies do not keep a frequency live.

- The quadrature encoder captures both phase edges in short interrupts instead
  of relying on foreground polling. Completed half-steps are consumed by the
  foreground in arrival order, preserving the original direction and sensitivity.
  The state table filters contact bounce and resynchronizes after ambiguous
  transitions. Up to
  32 completed steps are buffered; further steps are dropped until space is free.
  The direction buffer uses four bytes. Including the subsequent routing and
  startup recovery, display, band-permission, peak-hold, averaging and CAT changes,
  static RAM is 637 bytes above the previous 2.0.0 build.
- Releasing PTT exits the transient power-meter view even if its source was
  changed during transmission. Band/source changes clear old meter samples and
  scale, so readings from the previous source are not used on the new selection.
  Open menus retain display ownership.
- Power-meter text and bars now honor their separate update rates and write only
  changed LCD ranges. The regression's representative updates write 62 text bytes
  or 29 bar bytes rather than a full 1,024-byte frame; unchanged values write none.
  This adds 29 bytes of static RAM, with no second framebuffer. Large reflected
  power/VSWR values fit without overlap, and shrinking/blank values clear correctly.
- Live power graphs now have a separate full-height peak bar. Forward/reflected
  watt text hold their peaks independently of the bars and live protection values. Text
  and peak-bar holds default to one second; the Configurator sets each in 100 ms
  steps, including off, and preserves them through box readback and INI files.
  New configurations use 50 ms bar and 100 ms text refresh intervals. Existing
  INI refresh rates are retained. Peak capture, display caching and hold settings
  add 28 bytes of static RAM; no additional WMV packets are sent.
- The Configurator's Bar averaging option smooths filled forward/reflected graphs
  over the last 1–16 received samples. Default 1 retains live response. Text peaks,
  marker peaks, VSWR and protection remain unsmoothed. It uses 75 bytes of fixed
  RAM, preserves fractional power through scaling, and resets history on a new
  transmission or changed source/band/range. Readback/INI round trips include the
  setting, and the previous peak-hold EEPROM record remains readable.
- A failed physical LCD no longer freezes the remote display. Recovery stays
  limited to one attempt per second and restores a full physical frame. Cleared
  errors and released restart/PTT prompts now refresh; repeated identical
  amplifier status packets no longer force unnecessary redraws.
- Display ownership now follows knob focus when rotator/submenu modes are retained.
  RX selection no longer leaves a heading/submenu screen stuck in front, and the
  multi-rotator chooser shows antennas. A suspended chooser releases TX buttons
  and blinking LEDs, and can resume through AUTO focus. In TX/RX mode, no selected
  RX antenna is displayed as no highlight, rather than the TX selection.
- Background rotator headings and antenna status text no longer redraw unrelated
  screens. Amplifier updates repaint only their visible menu page or antenna status
  field. This preserves meter refresh intervals and avoids unnecessary full-frame
  LCD writes while other screens are open.
- Array/stack shortcuts skip empty submenu records. Single-entry knob turns do
  not send redundant position notifications, and submenu wrapping avoids division.
- Controlled restart cancels pending RX/submenu knob previews when input service
  stops, preventing an indefinite wait for an uncommitted selection. Accepted
  relay commands and PTT release tails still complete before reset.
- CAT band-portion changes refresh PTT permission even for identical or empty
  output routes. Selecting RX `None` releases RX knob focus without disturbing
  an unrelated editor.
- Re-selecting the active band preserves antenna choices and the current band
  portion, avoiding unnecessary EEPROM reloads and PINGs. Only a changed RX/submenu
  knob selection resets its deferred timer; unrelated or ineffective turns cannot
  postpone a pending route change. Remote STOP remains accepted while controlled
  restart waits, including mapped button/keypad STOP commands.
- Common scheduler ticks avoid software division when zero or one interval has
  passed. Longer delays retain the bounded catch-up calculation and correct phase.
- Repeated band-permission checks reuse the requested band's two-byte lock mask
  instead of rereading its whole 44-byte EEPROM record. Peer occupancy remains
  live on every check; configuration writes invalidate the cache, and storage
  faults still block permission. The cache uses three bytes of static RAM.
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

The full host regression suite and all three AVR builds pass with warnings treated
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
Follow-up regressions cover restart with pending knob selections, CAT transitions
without output commands, RX knob focus, cache invalidation, storage faults and
changing peer occupancy. The five changed production modules also pass host GCC
analysis without diagnostics.
The subsequent input/scheduler and bar-averaging changes pass the full host suite,
front-panel AVR build, Configurator build/tests and actual Configurator-frame
dispatch tests. Host GCC analysis also passes for eight changed production modules.
The Configurator layout was checked using its rendered window.
The display-focus follow-up reproduced six failures before its fixes and now
passes the full host suite, front-panel AVR build and host analysis of all seven
changed production modules. Tests cover retained editor focus, TX/RX zero-selection
pixels, menu/PTT return, hidden status updates, suspended chooser buttons/LEDs,
empty submenu shortcuts and every array count from one through eight. This
follow-up adds 116 bytes of flash and no static RAM.

## Band, antenna and sequencing follow-up

- Relay clears on the internal UART and WMV bus must both be acknowledged before
  the existing 200 ms settling interval runs and any replacement route activates.
  The normal final 200 ms PTT holdoff remains. Rapid changes retain the latest
  requested route. Failed critical delivery or a physical-link abort retains an
  inhibit after the error is acknowledged; it cannot be mistaken for success.
- Sequencer deadlines preserve their configured gaps when foreground service is
  late. Distinct steps no longer collapse into simultaneous GPIO changes. Equal
  release deadlines remove radio drive before amplifier PTT; TX-active releases
  last. An explicit inhibit, including amplifier-not-ready status, releases an
  active sequence and requires the held PTT source to be released before rearming.
- Before enabling TX/RX mode, the panel sends the existing acknowledged PTT-input
  setup command. It no longer relies solely on broadcast PING reception. Invalid
  input numbers are rejected during setup/startup, and unsupported local motherboard
  TX/RX routes inhibit PTT. The meter menu stops at valid peer address 254.
- Driver-unit output validation, ownership, 32-bit masks and PTT switching are
  covered in [the driver review](DRIVER_UNIT_V2.md). Its new USART1 adapter uses
  the same WMV core as the front panel; no packet identifiers or EEPROM layouts change.
  Critical ACKs wait until PTT permits the driver to apply the command. Repeated
  requests share the pending entry; an early ACK can no longer release the panel's
  route barrier while the driver's old output remains interlocked.

The switching test connects production routing to real serial/WMV decoders and
motherboard/driver output handlers. It delays and drops ACKs, changes selection
while waiting, and checks held-PTT suppression and TX/RX setup without PINGs.
It also keeps the driver's bus service running while physical PTT delays a command.
Sequencer tests check 256 profiles, enabled-output combinations, minimum step gaps
and clock wrap under irregular polling. The ten changed control/transport modules
also pass host GCC analysis without diagnostics.

Startup recovery now clears only this panel's outputs and TX/RX state on each
discovered/used receiver, then waits for both links and settling before new routes.
It uses existing commands and sends no extra cleanup for repeated PINGs or normal
PTT cycles. Controlled restart waits for held sources, sequencer tails, critical
delivery and physical UART completion. Configurator restart preserves freshly
written settings. A failed restart can still be changed into power-off with the
power button. These behaviors have integrated retained-output, other-radio-TX,
lost-ACK, held-input, clock-wrap and UART register tests.

For hardware qualification, scope both link traffic and radio/amplifier/TX-active
outputs during band and antenna changes, including delayed replies and rapid
selection changes. Test controlled restart while updated output boards remain
powered, and verify that another radio's outputs are retained. The complete TX/RX
cleanup requires the rewritten driver firmware. Unexpected panel resets during
TX remain deferred: its TX ACTIVE signal supplies the driver interlock. This
development review is not a release or hardware qualification claim.

The front-panel image can be tested with the old motherboard firmware. Update
the motherboard as well to test the PS/2 recovery changes. Program via ISP,
retaining the existing hardware fuse settings and station EEPROM settings.

The driver boards do not need reprogramming to test the updated front-panel and
motherboard box. Normal band, antenna, submenu and TX/RX commands remain supported
by the original driver. A mixed-version regression exercises its original bus and
command handlers. For a clean starting state, power-cycle old drivers while idle;
repeat after a panel-only restart when using TX/RX combinations. Complete restart
cleanup and fixes inside the driver require updating that board separately. See
[mixed firmware testing](DRIVER_UNIT_V2.md#testing-the-box-with-existing-driver-firmware).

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
6. On a band with multiple rotators, press Rotate, then RX Ant. Verify the TX
   buttons select antennas and the LEDs show those selections. Leave RX selection
   and verify the pending rotator chooser can resume; also switch between a
   heading editor, submenu, RX selection and an open menu during PTT.
7. In TX/RX mode, deselect all RX antennas and check that none is highlighted while
   receiving. The configured TX selection should still appear during radio PTT
   when the antenna view is visible.

| Image | MCU | Flash bytes | Static RAM bytes |
| --- | --- | ---: | ---: |
| Front panel | ATmega2560 | 83,696 | 5,813 |
| Motherboard | ATmega128 | 6,468 | 1,865 |
| Driver unit v2 | ATmega128 | 9,610 | 911 |

Static RAM excludes stack use. Hardware testing and loaded interrupt/stack
measurements remain pending. The previous `firmware-2.0.0-163b850` bundle is
preserved alongside this candidate for comparison.
