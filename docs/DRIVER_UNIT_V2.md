# Driver unit v2 review

Target: the existing 14.7456 MHz ATmega128 board, with twenty outputs, seven PTT
inputs, external address switches and the original active-high/active-low jumper.
Command numbers and output numbering are unchanged. The front panel and
driver now use [numbered WMV2](WMV_PROTOCOL.md). The frame format and
acknowledgements changed. Follow the [migration guide](BUS_UPDATES.md)
before connecting either board to an existing station.

## Testing with existing driver firmware

Use the [December 17 release](https://github.com/sm2wmv/openASC_v2/releases/tag/v2.2.3-9adx.20261217)
to test the front panel and motherboard with original WMV drivers. Those
drivers cannot communicate with this branch's WMV2 front panel.

The mixed-version regression runs the current route worker with the legacy
codec against
the original WMV receiver and driver command/PTT handlers from `6440242`. It checks
all normal output groups and twenty GPIO outputs, local/external output changes,
TX/RX selections, PTT-edge switching, startup clears and original acknowledgements.
It also verifies the retained-TX/RX limitation below. The host test does not emulate
AVR instruction timing or fix the original AVR integer-width and PTT-edge bugs.

Menus, display, settings, CAT, Ethernet, sequencing and local motherboard behavior
can be tested with original drivers using the December 17 release. The existing driver's
bugs remain, and full startup/restart recovery requires the rewritten driver.
For a clean initial test with old drivers, power-cycle the affected drivers while
idle. If TX/RX combinations are used, do this again after a panel-only restart:
the old driver can retain combinations and mode flags even after its outputs clear.

## Corrected behavior

- A complete command is validated before any output or table changes. Outputs
  must be 1..20; source addresses and PTT input indices are bounded. Invalid output
  zero can no longer index memory before the output table. PING inputs are 1..7
  (zero means none); the legacy `SET_PTT_SETTINGS` command uses indices 0..6.
- Output masks use explicit 32-bit shifts, including outputs 17..20. GPIO updates
  preserve unrelated pins and the driver-type input pull-up.
- Disabling one radio's TX/RX mode clears only that radio's saved combinations.
  Individual combination clears also check ownership. Moving a PTT mapping removes
  the previous mapping, and mode enable immediately selects the current state.
- All changed PTT bits are handled in a single sample, rather than recognizing
  only samples in which exactly one bit changed. All old outputs are cleared
  before new ones activate; outputs common to TX and RX remain energized.
- Foreground service samples PTT before applying received mutations. A queued
  transmit-path mutation waits while its owner or an affected output owner is transmitting.
  The frame remains in the receive queue; interrupts continue bus timing and
  reception. Critical ACKs wait until the command can be consumed and applied.
  Identical retries share the pending entry instead of filling the queue; reply
  backpressure leaves it pending. Lost SYNC discards it, and a changed queue head
  cannot be mistaken for the previously checked command. Mapping changes cannot
  bypass the PTT check. Long interlocks may exhaust the sender's unchanged retry
  limit, leaving a new panel inhibited rather than reporting false success.
- Dedicated RX antenna and RX-band commands can operate while transmitting.
  They remain separate from RX combinations in the main TX antenna bank, which
  retain their interlocks. A receive-only request cannot take over or open an
  output that is currently assigned to an active transmitter's TX path.
- Timer0 only advances time; PTT and application work run in the foreground.
  The board retains its original master-at-address-1 behavior and WMV timer2 cadence.
  The master-capable B3 loader can maintain the same 25-slot schedule during
  individual and group updates. Older loaders at address 1 need one ISP installation.
  See the [bench procedure](START-HERE.txt).
  Timer0 averages 1 ms using the same clock helper as the motherboard.
- A shutdown announcement clears only the sender's outputs, combinations and
  mapping, after PTT has released.

The old disabled temperature/status-query and automatic missing-PING cleanup
paths remain inactive. No behavior was invented for those unfinished features.
The user explicitly deferred missing-PING cleanup until after testing this version;
the requirements are recorded in [future work](FUTURE_WORK.md).

## Checks and limits

The host tests exercise every output pin, malformed output values 0..255, all
normal output groups, per-radio ownership, simultaneous PTT edges, polarity,
mapping changes and deferred commands. An integrated test connects the production
front-panel route worker to the WMV/internal-serial transports and both motherboard
and driver output handlers. It checks delayed/lost ACKs, cross-link ordering,
settling and TX/RX setup without a preceding PING. A regression reproduces the
early-ACK bug with a physically held driver PTT input while its bus IRQs continue.

Both USART adapters pass register tests for initialization, SYNC echo/rephasing,
UART errors, final transmit completion and abort. The ATmega128 image compiles with
warnings as errors: 9,610 bytes flash and 911 bytes static RAM. Stack and electrical
timing still require hardware measurement; no hardware was programmed.

Legacy ACKs confirm queue acceptance. The new driver delays critical ACKs until
the command is ready for foreground application; this still does not measure relay
contact position. Correct unique PTT-input assignments and the configured sequencer
delays remain essential.

Old driver firmware retains the ownership and PTT-edge bugs described above even
when connected to the December 17 panel. Updating the driver is necessary to
fix those bugs. Plan the full bus migration first.

The front panel now performs startup recovery using one acknowledged `0x21` clear
per discovered/used output receiver, before applying new routes. This driver clears
only that sender's outputs, saved TX/RX combinations and mode flags. It retains
other radios' state, including while another radio transmits. The legacy command's
packet format is unchanged, and the broken legacy global mode-off cleanup is not
used for recovery. Old drivers need updating for complete TX/RX recovery.

On 2026-12-04 the user confirmed that these PTT inputs are driven by the front
panel's TX ACTIVE signal. Controlled restarts now wait for PTT release and full
sequencer tails; unexpected resets during TX remain deliberately outside this
change. A crashing panel can drop TX ACTIVE before its RF path has finished
releasing. No off-delay, per-transmission bus handshake or missing-PING cleanup
was added. Validate startup and controlled restart on hardware before relying on
them; software ACKs do not measure relay contacts or RF.

Build with `python tools/build.py driver_unit_v2` (or `all`). Output stays in the
ignored build directory. No distribution package or flashing step is performed.
