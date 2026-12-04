# Driver unit v2 review

Target: the existing 14.7456 MHz ATmega128 board, with twenty outputs, seven PTT
inputs, external address switches and the original active-high/active-low jumper.
The original WMV framing, command numbers and output numbering are unchanged.
The front-panel and driver USART adapters share the tested WMV transport.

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
  mutation waits while its owner or an affected output owner is transmitting.
  The frame remains in the receive queue; interrupts continue bus timing and
  reception. Critical ACKs wait until the command can be consumed and applied.
  Identical retries share the pending entry instead of filling the queue; reply
  backpressure leaves it pending. Lost SYNC discards it, and a changed queue head
  cannot be mistaken for the previously checked command. Mapping changes cannot
  bypass the PTT check. Long interlocks may exhaust the sender's unchanged retry
  limit, leaving a new panel inhibited rather than reporting false success.
- Timer0 only advances time; PTT and application work run in the foreground.
  The board retains its original master-at-address-1 behavior and WMV timer2 cadence.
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
when connected to a new panel. Updating the driver is necessary to fix those bugs;
communication compatibility alone does not correct old receiver behavior.

Warm-restart reconciliation is still outstanding. Resetting the panel alone loses
its route history while a separately powered motherboard/driver may retain outputs.
Automatic cleanup must account for the old driver's owner-isolation bug in mode-off
and the lack of an implemented status query; an indiscriminate mode reset can disturb
another radio. Cold-start affected output boards for qualification and after uncertain
relay delivery. Do not treat clearing an error or restarting only the panel as proof
that retained external outputs have been cleared.

Build with `python tools/build.py driver_unit_v2` (or `all`). Output stays in the
ignored build directory. No distribution package or flashing step is performed.
