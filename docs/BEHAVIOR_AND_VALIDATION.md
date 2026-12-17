# Behavior and validation

## Display ownership

One foreground view controller selects the screen. Shutdown and configuration
have highest priority, then an open menu, screensaver, focused editor and normal
operating views. Power-meter updates cannot replace an open menu. Closing the menu
resolves the appropriate current operating view instead of replaying view history.
Retained rotator/submenu modes only own the screen while they own knob focus.
Switching to RX selection shows the antenna view; PTT can still show the meter,
and closing the menu returns to the current focused control. A rotator chooser
shows antennas even if a submenu was previously active. Empty submenu records
cannot claim an editor view. In TX/RX mode a zero RX mask highlights no receiving
antenna, rather than incorrectly highlighting the TX selection.
The screensaver displays the existing openASC / SM2WMV bitmap. RTC polling and
periodic clock repaints are removed; the legacy setup command for setting the RTC
remains accepted for configurator compatibility.

Drawing is clipped. View changes commit a full frame; power-meter updates commit
only changed byte ranges within each LCD page. Sixteen bytes track those ranges,
with no second framebuffer. Text and bar rates are independent, identical readings
cause no writes or mirrored frame, and one completed update publishes at most one
remote frame. A representative regression writes 29 bar bytes or 62 text bytes
instead of 1,024; these are byte counts, not measured hardware timings. Shrinking
values and blank VSWR clear their old pixels. Secondary meter fields use a smaller
font and separate bounds so maximum readings cannot overlap labels or the bar.

Power-meter bars follow a configurable rolling mean of 1â€“16 received samples
(default 1, live readings) and show a separate full-height 4-by-8 peak bar.
Forward and reflected watt text use independent peaks from the live protection
values; VSWR remains live. Configurator controls set separate text/marker holds in
100 ms steps (default 1,000 ms, zero disables hold), in addition to the two refresh
rates. Peaks are captured on every accepted measurement, including between LCD
frames. Equal/higher received values renew the timer; drawing cannot renew it.
Expiry returns to the latest sample even without another packet. New transmission,
band/source and pickup-range changes clear peaks and averaging history. Averaging
uses 75 bytes of fixed storage and running sums, without scanning history or
dividing on sample reception. Scaling divides once per bar at redraw time and
retains fractional watts until that step. Startup uses only received samples;
menu ownership does not stop sample collection. Peaks/protection remain raw.
Tests cover all window sizes, maximum inputs, ring wrap, reset, clock wrap, separate
deadlines, disabled/maximum holds, menu retention and full/partial pixel equivalence.

LCD busy waits have a fixed limit. A failed LCD no longer prevents software-frame
updates, so the remote display remains usable. Recovery retries once per second
and redraws the entire physical display after a successful reset. Background error
clears refresh the Errors menu, and the controlled-restart prompt updates when the
held PTT source releases. Menu editors also refresh their `Release PTT to apply`
prompt when the final sequencer output releases, without requiring another knob
turn or button press. Intermediate nonzero PTT masks and unchanged state do not
cause repeated menu redraws. Unchanged status text and amplifier snapshots do not
force a redraw. The host tests compare incremental and full-render pixels, simulate
failure/recovery, and capture the logo and meter screens in `build/tests/*.pbm`.
Changes to the antenna-screen status text and rotator headings no longer repaint
unrelated screens. Changed amplifier status repaints its own open menu page, while
its status text is cached for the antenna view. Background updates cannot force
full meter frames around the configured refresh intervals. View transitions still
render the latest stored values.
RX labels use the selected slot's validity, so a configured antenna in slot 12
is shown even when earlier slots are empty.

## Ethernet and Controller

The Ethernet menu displays the configured
IPv4 address, gateway (`GW`) and Main/Control TCP ports after the W5100 responds to the existing
startup register readback. Initialization being requested is not treated as
hardware detection. With no responding module, the menu shows `No Ethernet module`
instead of network details. Detection is cached through TCP disconnects and chip
recovery; neither a network cable nor a Controller connection is needed to view
the settings. A fresh initialization probes again. The first successful detection
requests one repaint, including if recovery succeeds while the menu is open.
Rendering adds no SPI reads or bus traffic. Even the widest address and port
65535 fit within the LCD's 128-pixel width. Network settings are read-only here.

The W5100 socket engine handles reset, listen, reconnect, command completion and
SEND_OK without blocking the main loop on network progress. Each poll transfers
at most 64 payload bytes across both sockets; RX and TX alternate when both need service. Unstable
hardware size registers, command stalls, missing SEND_OK and SPI faults have
bounded recovery paths. Control/status traffic takes priority over display copies.
A display copy is abandoned before SEND if its source framebuffer changes; only
the newest complete frame is sent, at no more than ten frames per second. No
second 1 KB framebuffer is allocated. A quiet screen sends no repeated images.
An existing status packet is sent every five seconds when there is queue space,
so the SEND timeout can recover a quiet connection whose client disappeared.
Changed RX selection, selected band and manual/automatic band-control mode also
trigger the normal status sender, independently of LED transitions. Previously,
switching between enabled RX antennas could wait for that five-second heartbeat.
Four cached bytes track the last sent band, mode, RX selection and TX/RX policy;
unchanged polls send nothing. Status appends one optional flags byte (bit 0 =
TX/RX enabled); old six-byte reports imply enabled. The heartbeat interval and
WMV traffic are unchanged. The second socket carries status and commands without
LCD frames, on the primary port plus one (65534 when the primary is 65535), with
a one-second status heartbeat. Clients share a single bounded work allowance;
local display/input/PTT work precedes network service. Per-client recovery and
terminal destinations are independent. See [ETHERNET_CONTROL.md](ETHERNET_CONTROL.md).

Local mode has been removed because neither native port streams LCD frames.
Old stored flags are ignored, without shifting EEPROM offsets. Other runtime
settings retain their original behavior: power-off saves them; Restart reloads
the last saved values without saving recent menu changes first.

The physical Antenna status page lists four names with availability checkboxes.
Turn the knob to a row, press to toggle, then select Done to leave the editor.
Disabling an active antenna removes it from both TX and separate RX combinations
through the existing safe output-route worker. An unconfigured remaining
combination is released instead of selecting another antenna automatically.
Availability changes are rejected during TX; the same path serves native menu
edits. Re-enabling an antenna does not select it, and SK3W history is reset when
availability changes the selection.

Both asymmetric TCP formats remain unchanged: panel-to-client uses a two-byte
length; client-to-panel uses one byte. Parsers treat FE/FD inside payloads as data,
not frame boundaries. Qt clears pending commands on disconnect so an old reset,
relay or rotation command cannot replay after reconnect. RX antenna buttons are
reused, bounded to twelve, and cleared when disconnected.
Each client's terminal destination is cleared on initialization and its disconnect;
a new client must select its own target. Valid direct rotator, band and terminal
commands wake the panel just as button events do. Invalid commands do not.

The Controller's Rotate, TX/RX and RX A1-A4 buttons send the existing panel button
events, just like their physical controls; they previously had no click handlers.
RX A1-A4 select the receive side of TX/RX combinations, independently of the
dedicated RX antenna list. A socket/UI regression clicks all 16 main-panel controls
twice and checks the exact outgoing packets and absence of replay after reconnect.
The main-window layout and fixed 800-by-600 rotator window are unchanged.
Map selection sends one direct RX-antenna command, which already enables RX in
the firmware. It no longer sends a preceding toggle based on possibly stale
status, avoiding a temporary disable/re-enable during rapid selections.
The map window's RX button only selects the local map editing mode; neither
enabling nor disabling it sends an RX ANT command.

A Controller band selection sets Manual only if the panel accepts the requested
band. Auto uses the additive Ethernet `0xC0` command (one byte, 0=Manual/1=Auto).
Each valid band request receives status, including PTT-rejected or unchanged band
requests, so the GUI reflects the box. Selecting None or restarting restores the
configured interface's startup mode. BCD/CAT polling continues in Manual to
detect radio-off without following live band changes. BCD None or the existing
CAT timeout releases the manual selection through the normal guarded path;
held PTT/tails defer the release. Passive CAT monitoring has no reliable radio-off
timeout. The configured TX polling policy is retained.

Ethernet, internal serial and WMV decoders discard oversized payloads through
their declared end, rather than searching rejected payload bytes for a new
preamble. Embedded commands, ACKs or SYNC-like frames cannot escape that discard
state. Normal inter-byte timeouts still recover from truncated frames. A lone
serial preamble byte now expires too, so it cannot consume a later valid packet.

The configurable Controller user-inactivity timeout is preserved. Its tests drive
the actual UI timer handler: user commands restart it; inbound status/display
traffic does not. Expiration disconnects the socket so another operator can
connect. The unrelated old 15-second no-received-packet watchdog is removed.

The panel and power-meter gateway settings accept DNS names as well as IP
addresses. A shared Qt socket wrapper resolves names asynchronously, retains
address fallback, bounds lookup plus connection to ten seconds, and cancels
outstanding lookup on Disconnect. Connection details and errors are available in
the Connected indicator tooltip; power-meter connection status is not displayed.
The main window has no status bar. Existing connection INI keys still work.
The portable Windows package includes Qt 6, its platform plugin and the
MinGW runtime; CMake also stages the existing LED/map images.
Terminal replies use the palette's normal light text, with brighter red errors,
green command echoes and cyan connection messages for contrast on the dark
background. The rendered terminal and the Controller UI/network tests were checked.

The main window keeps its 566x600 layout and the original button proportions:
70-pixel utility buttons and equal 90-pixel TX and RX antenna buttons. The lower
area remains available for other radios' band activity. A dedicated LCD widget
decodes the original page bytes and preserves the original wide 347x82 rendering
inside a 94-pixel-tall frame. Its painting is clipped and independent of window
geometry or the RX antenna sidebar. Old GLCD location offsets are ignored and
removed from the INI file when settings are saved. The rotator window and its
800x600 touch layout are unchanged. Connected-layout tests exercise zero, eight
and twelve RX antennas, radio activity and an unavailable power meter.

Controller buttons use the approved solid blue-grey gradient with soft edges
and a faint shadow. Pressed/selected buttons sit flatter, while disabled buttons
have no shadow. The style also covers RX buttons created after connecting.
All three main-window control rows use 15-pixel indicator cells and the same
four-pixel gap to their buttons. Extra vertical space separates the TX and RX
rows rather than stretching the LED-to-button gaps. Normal and 150% layout
checks preserve the LCD, button heights and 800x600 rotator window.

The Controller map interpolates mechanical-rotator bearings at approximately
30 frames/second toward each received position. Numeric bearings remain the
latest raw report, including overlap beyond 360 degrees. Interpolation follows
the measured report interval (100â€“1500 ms), takes the short path through north,
and never extrapolates beyond received data. First samples, stopped rotators
and reports after a gap longer than three seconds snap to the reported bearing.
Vertical arrays and RX selections change immediately. Animation stops while the
map is hidden or once it reaches the last report; it sends no additional traffic.

Stop addresses the selected rotator, or the last rotator actually commanded
when no mechanical rotator is selected. Merely selecting another antenna does
not replace that remembered target. CW/CCW release retains the antenna from the
press, including selection timeout or a change of selection while held. Hiding
or deactivating the map also releases manual rotation. Band changes and reconnects
clear remembered indices because the legacy commands address antennas within
the current band. RX map edit mode is independent of the reported RX ANT state.
Tests cover these command sequences, interpolation timing/wraparound, missing
RX ranges, north-crossing RX and array selection, invalid clicks, retained map
dimensions and normal/high-DPI rendering. Physical rotator testing remains pending.

## PTT sequencing

Four dedicated deadlines control radio PTT, amplifier PTT, inhibit polarity and
TX-active. The first active input supplies the legacy configured timing profile.
Another held input keeps the transmission active until all sources release.
A short press cancels pending activations. Re-keying during release waits for the
release sequence to finish. A lock suppresses held inputs until release; repeated
lock calls cannot postpone output release. PTT release cannot fail because the
general event queue is full. TX-active remains asserted until every active
radio/amplifier/inhibit release deadline completes, even if the configured
antenna tail is shorter. Radio-sense input functions remain unimplemented,
matching the original firmware; wiring/feedback behavior must be specified before
adding this function.

If foreground service is late, remaining deadlines move by the lateness of the
earliest pending step. Distinct configured gaps are preserved instead of applying
several overdue steps simultaneously; equal deadlines still change together.
Equal release deadlines remove radio drive before amplifier PTT. A genuine inhibit,
including amplifier-not-ready status, locks and releases an active sequence. The
normal transmitting status alone does not abort it.

Remote bus PTT is a separate held source from the physical footswitch. Releasing
one cannot cancel the other. Five-byte legacy amplifier status packets are
accepted without inventing an antenna-combination value; extended packets retain
the antenna match check. Band-conflict and reflected-power protection use the
actual sequencer lock/release path in integration tests.

The amplifier Operate/Standby status field first checks the reported mains flag:
it shows `Amp: Power off` when power is off, and `Amp: Standby` or `Amp: Operate`
when power is on. The dedicated power and detailed operational-status fields
retain their separate meanings. This display selection adds no bus polling and
does not change amplifier commands or PTT interlocks.

Holding the debounced Rotate and Sub buttons together for three seconds requests
live setup. An interrupted hold starts over; the chord suppresses ordinary button
actions. The controlled transition inhibits PTT, observes held inputs and full
release tails, cancels uncommitted knob choices, clears the band/antenna routes,
and waits for route acknowledgements, rotator stops and both links to drain.
It broadcasts the no-band state before switching the configuration UART; pending
CAT bytes finish first and subsequent setup bytes cannot reach the radio.
Setup retains normal bus synchronization and PING timing, rejects remote/keypad
actions and keeps PTT inhibited. Exit uses the existing controlled restart to
apply new EEPROM settings. Missing relay delivery never bypasses the entry guard.

On 2026-12-05 the operator reported that the two-button live setup entry worked
on the box. This confirms the entry interaction; hardware validation of held-PTT,
relay-delivery failures and the other guarded transition cases remains pending.

Presence uses 25 slots for arbitrary valid addresses 1..254, rather than treating
the slot count as a maximum address. Candidate-band and ongoing interlocks inspect
all tracked radios, independently of the six-entry display list. Mainbox PINGs
with fewer than five bytes or an invalid band are ignored, retaining the previous
valid status until a valid update or the ordinary presence timeout. A full table
never evicts a live or unreported failed peer: it latches `Bus receive full` and
inhibits PTT until restart. This state cannot be bypassed by clearing menu errors.
Expired slots can be reused after their failure has been reported. Display sorting
runs in the foreground with only short per-peer interrupt locks, and neither
ordinary PING updates nor expiry rebuild a separate cached list.

Releasing radio PTT always releases the transient power-meter view, even when
the operator changed its source to AUTO/no configured meter while transmitting.
Changing band or the runtime meter source clears the previous source's readings
and scale; update rates and existing latched alarms are retained.

## Runtime, input and shutdown

Elapsed application time is processed with bounded arithmetic rather than a loop
for every missed millisecond. The front-panel scheduler avoids software division
on the usual zero/one-period paths; delayed polls still use bounded arithmetic
catch-up. Tests compare all radio intervals and batched delays against elapsed
time, including a change to a shorter interval. Both boards average 1 ms using timer0 at /64 and
alternating 230/231 counter ticks. WMV timer2 cadence is unchanged. Buttons require
four stable 10 ms samples independently; PTT inputs are polled separately.
The encoder uses INT6/INT7 on both phase changes. Each interrupt takes a single
port snapshot and advances the original half-step state table. Completed steps
are queued in order for the foreground, including quick direction reversals.
The 32-event FIFO uses four direction bytes; overflow drops new events without
wrapping the queue or inventing a direction. Ambiguous two-bit changes resynchronize
at a resting phase. Capture starts when the normal UI becomes ready, so startup
movement is not replayed later. Interrupts do not draw, switch antennas or edit
menus. Both startup phases, edge bounce, partial reversals, duplicate IRQs,
movement without foreground polling and queue wrap/overflow have host tests.
The foreground consumes the count present at the start of each input pass, in
arrival order, before handling a debounced button press. A fast turn therefore
does not require a separate main-loop/display pass for every queued step, and
pressing the knob confirms the edited heading after pending movement. Steps
captured during processing wait for the next pass, keeping work bounded at 32
events and preserving service time for PTT and communications. Integration tests
cover a full burst with reversal, no trailing movement after release, order at
a clamped band boundary, continued capture during a batch, and confirm ordering.

Motherboard PS/2 start/stop/parity errors, incomplete-frame timeouts and receive overflow
discard the damaged receive sequence and its release prefix. A later make code
cannot inherit that prefix and become an unintended command. Abandoned release
prefixes expire, and periodic scan-enable waits until receiving and pending key
delivery are idle. Adapter tests drive the actual interrupt handler, including
release recovery and delivery under internal-link backpressure.
Fault-injection tests flip each of the eleven bits in a release-code frame and
verify that the following make code is never forwarded as a release.

Local and remote controls share validated actions, including delayed RX/submenu
selection and heading limits. Deferred submenu commits apply every antenna's
selected position, so changing focus during the knob delay cannot lose a pending
selection. Unchanged routes do not generate redundant relay commands.
With band None selected, SUB, Rotate, TX/RX and the four TX/RX antenna-button
pairs are inactive. Loaded submenu or rotator data cannot open an editor or
activate outputs through local, keypad or remote commands. Dedicated RX ANT
selection still works; menus, band selection, the setup chord and rotator STOP
remain available. Input, submenu, routing and display regressions cover this state.
The Configurator's TX Antennas tab supplies a box-wide TX/RX enable policy. A
six-byte CRC-protected EEPROM extension preserves the legacy record layout and
defaults to enabled for old settings. The shared TX/RX action rejects entry when
disabled, covering panel, keypad and Ethernet controls. Dedicated RX antenna
selections remain available. The Controller reflects this policy in its button.
Only a changed RX/submenu selection resets its deferred-commit timer. Menu scrolling,
heading edits, band previews, TX-blocked turns and turns with no available next
choice cannot postpone an already pending change or create a spurious PTT inhibit.
Selecting RX `None` also releases RX-antenna knob focus, while retaining an
unrelated heading or submenu editor.
RX ANT toggles an enabled RX antenna off with one press even after keypad or
remote selection, regardless of knob focus. A second press restores the last
valid antenna and assigns RX knob focus. This dedicated receive route continues
to switch without PTT inhibition; regression cases include an active transmission.
Suspending the rotator chooser also releases its TX-button interception and
blinking indicators. The TX LEDs return to the actual selection, and AUTO focus
can resume the chooser after RX selection finishes. Runtime only blinks the
chooser while the knob owns it.
Array/stack shortcuts skip matching submenu records with no usable entries.
They still target the first usable menu and reject an unsupported position there,
instead of redirecting that position to a different antenna. Knob wrapping uses
comparisons instead of division; a one-entry menu sends no redundant position
notification when turning the knob.
Local AUX rotation buttons retain the physical address and sub-address selected
at press time. Release therefore stops that same rotator even if the band,
selection or AUX assignment changes while held. Pending local releases are
retried, including after the normal UI goes offline for shutdown.

Rotator stop requests use a foreground queue of six unique physical destinations
(four configured rotators plus two earlier AUX destinations). Repeated stops
share a slot. The worker retries until the WMV queue accepts each stop and runs
before ordinary output routing. If staging is full, a further request reports
the existing bus-queue error without overwriting an accepted stop; local AUX
releases also retain their destination until staging accepts it. New movement
requires immediate WMV queue acceptance and waits behind staged stops, so a failed
start cannot unexpectedly replay after a later stop. A rejected heading command
leaves the local editor open and reports the bus error. Existing WMV ACK/retry
handling remains responsible for delivery after queue acceptance.

Automatic CAT follows band-portion changes even
when the band itself is unchanged, and waits while transmitting.
Selecting the already active band cancels any band preview without reloading
antenna configuration, resetting the current portion or sending another PING.
Every accepted portion change refreshes PTT permission, including transitions
to or from an undefined portion when the output routes are empty or identical.
Band-permission checks read only the requested band's two-byte lock mask and
cache that configuration. Writes to that band or table reload/recreation
invalidate the cache. Peer occupancy is checked afresh on every request, and
storage faults still block permission; cached configuration cannot bypass them.
Motherboard power-button timers saturate at their startup, debounce and release
limits; large elapsed-time samples cannot wrap their AVR arithmetic. Narrower
counters reduce static RAM without changing the power-button behavior.

Shutdown has its own state machine. It inhibits new transmissions, waits for all
PTT tails, saves runtime state once, clears routed outputs, waits for ACK/settling,
announces shutdown and then requests motherboard power-off. A failed bus permits
power-off after ten seconds following PTT release; that timeout never shortens
a radio/amplifier release tail. Configuration mode follows the same power-button
path. Repeated shutdown requests cannot restart the deadlines.
Shutdown releases any held local AUX rotation controls and includes pending
rotator stops in its existing bounded drain period.

Controlled restart uses the same release path. Menu, Ethernet and Configurator
reset requests cannot jump directly into the watchdog reset. Restart inhibits new
PTT, completes the configured release tails, waits for all enabled held PTT sources
to release, and drains routes, critical acknowledgements, rotator stops and UART
transmission. Remote PTT releases remain accepted while stopping; new presses do
not. The display says `Restart` and shows `Release PTT` while a source is held.
Validated direct remote rotator STOP commands and STOP button/keypad assignments
also remain accepted during the wait; new movement and other actions are blocked.
A failed critical delivery cannot be bypassed by a restart timeout. The power
button can still change a stalled restart into the existing bounded shutdown.
Configurator reset waits for its physical ACK and does not save the stale runtime
copy over freshly programmed settings. It accepts no further writes while waiting.
Restart and shutdown cancel pending RX/submenu knob previews when the input
service goes offline. Those uncommitted choices cannot leave restart waiting
forever; commands already accepted by the route worker still drain normally.

Startup recovery retains the existing discovery interval, then sends one reliable
owner-specific `0x21` clear to the motherboard and each discovered output driver.
Route destinations are also registered directly, so a dropped PING does not skip
their cleanup. All configured PTT sources must be released before recovery sends
commands. Both links must finish their critical commands, followed by a 5 ms
relay-release interval, before any desired route is applied. The final normal
200 ms PTT holdoff remains separate.
CAT/manual band selection works as before; no new remembered-band EEPROM fields
or automatic re-key are introduced.

Each receiver is cleared once per panel boot. Repeated PINGs produce no extra
cleanup traffic; a newly discovered driver waits until the current transmission
finishes. No periodic query or per-transmission handshake is added. Driver firmware
from this rewrite is required for complete owner-specific TX/RX cleanup: old `0x21`
handlers clear physical outputs but can retain saved combinations and mode flags.
The legacy motherboard clear command remains compatible.

Station snapshots reserve a slot for this panel and remove expired peers. LED
changes are sent only when their logical state changes. Rotator faults are tracked
individually so one recovered rotator cannot clear another's error.

## Configuration, CAT and output routing

Setup writes validate the entire packet before changing state. Legacy packet and
EEPROM layouts are retained, including the old Configurator's spare radio/RX-save
bytes. Its truncated duplicate submenu packet is accepted only when it exactly
matches a preceding validated full packet; the Configurator sources also fix
that packet generation and an uninitialized radio packet byte. Setup ACK follows
the write, and reset waits for physical UART completion of the ACK. The boards
use ISP programming: the unsupported legacy bootloader command returns the
existing NACK response and leaves configuration available. It cannot jump to
an unverified address in flash.
The legacy table's used record addresses are validated before use. A corrupt
table or storage failure blocks further record writes until explicit recovery,
preventing configuration writes from overwriting unrelated records.

USART interrupts move bytes through fixed rings, classify ASCII/CI-V headers,
and track MP/MKV binary commands/reply lengths to separate private poll replies
from logger replies. Foreground parsers handle setup, legacy Kenwood/Icom data,
and MP/MKV/FT-2000/FTDX101/K3/TS-590/Icom TX frequency. CAT polling requires a
complete command slot and a quiet bridge without outstanding conflicting logger
reads. There is no dynamic allocation. Full UART observation queues reset parsing
and cached TX state rather than joining unrelated frame fragments. See
[radio CAT behavior and limitations](RADIO_CAT.md), including auto-info and
late-response ownership. Icom TX uses the common `1C 03` report and reserves
controller address E1 to keep private polls/echoes off the PC port. The radio
address is configurable in hexadecimal. MP/MKV and FT-2000 retain IDs 3-5 and
now have active TX paths and Configurator entries. FT-1000D ID 2 remains CAT
unavailable. Binary replies are serialized; a timeout or transport loss stops
the MP/MKV bridge until reinitialization, keeping late private replies off the
logger port.

The Configurator's TX polling pause defaults on and round-trips through INI and
the separate radio policy EEPROM record (setup readback v3). Turning it off
allows read-only CAT polls during PTT; band synchronization and route changes
retain their PTT guards. In AUTO/CAT-poll, ten unanswered response windows
(minimum two seconds each) clear the frequency and request band None through
normal synchronization, including when a Controller selection temporarily puts
band control in Manual. TX restarts the allowance after release; passive CAT-mon,
ASCII auto-info monitoring and disabled CAT are excluded. In BCD mode the same
CAT timeout expires auxiliary frequency only; it never clears a valid BCD band.
Every field needed for the selected TX VFO must refresh to credit a response;
unrelated/selector-only replies cannot keep stale frequency data alive. Watchdog
expiry never resets UART reply ownership or injects extra retries. Tests exercise
the production UART and decoder together, late private replies, quiet auto-info,
PTT pause/poll policies, wrap, invalid frames, route release and recovery.

Front-panel 2.1.3 adds a separate band-power verification state machine and
frequency/segment status service. Tests cover exact-Hz decoding, stale data and
deadline wrap; no repeated enforcement after confirmed power; failed readback,
rejection, unsupported profiles, K3 units/basic-only writes, TX pause, logger
context changes and rapid band changes; BCD ownership with CAT loss/disagreement;
AUX segment bounds and real relay deltas; menu edits cancelled on band changes;
EEPROM defaults/corrupt headers/CRC; and GUI/INI/upload/readback round trips.
See [RADIO_BAND_FEATURES.md](RADIO_BAND_FEATURES.md) for the operator controls and
model limits. The existing display service retains ownership of menu and meter
views; the new service only supplies status-field text. Power is opt-in, its
inhibit never clears another guard, and there is no new WMV heartbeat traffic.

The route worker sends at most one command per call and waits for transport
space. Changed groups release old destinations before activating new ones;
rapid changes retain ownership of already queued outputs so those can be cleared.
All changed transmit-path groups' clears must be acknowledged on both independent links, followed
by a separate 5 ms relay-release interval, before replacements activate. The final
200 ms PTT holdoff is retained. Failed transmit-path delivery remains latched even after
the displayed error is cleared. TX/RX mode setup uses acknowledged legacy `0x25`
PTT mapping before mode enable, so a dropped PING cannot silently lose the mapping.
PTT input numbers are checked at setup/startup, and unsupported local motherboard
TX/RX combinations inhibit PTT rather than passing ACKed-but-ignored commands.
Empty routes clear outputs. RX selection scans all twelve configured slots.
Pending transmit-path routes, deferred submenu selections, their acknowledgements
and settling time inhibit PTT. Dedicated RX antennas 1..12 and RX-band outputs
are separate: they can switch during TX and do not enter the PTT holdoff or relay
settling delay. Clear/set commands still use reliable FIFO delivery. TX/RX antenna
combinations share the transmit antenna bank and remain protected. Integration
tests exercise actual antenna/band/submenu code, including original drivers.

Front-panel 2.0.3 separates `RELAY_RELEASE_DELAY_MS` (5 ms after acknowledged
clears, including startup recovery) from `CRITICAL_CMD_CHANGE_TAIL_TIME` (200 ms
after activation/ACK completion before allowing PTT). Normal antenna changes
therefore remove 195 ms of deliberate waiting. Tests check the 4/5 ms boundary
across clock wrap, delayed/lost ACKs on either link and the unchanged 199/200 ms
PTT boundary. These are software timing tests, not measurements of physical relays.

Per-band power-meter full scales use a separate CRC-protected EEPROM extension.
Zero follows the pickup range; 1â€“65535 W overrides the forward scale and preserves
the reflected bar's 3:1 ratio. Band changes load only that band's value, including
returning to automatic range on no-band. Meter resets on source/PTT changes retain
the configured scale; changing it clears old samples/holds. Raw powers, peak text
and protection limits remain independent. Tests cover 3 kW/10 kW bands, automatic
fallback, invalid pickup type, averaging/peak scaling and integer overflow limits.

Front-panel 2.0.2 removes the automatic amplifier `0x43` antenna notification on
band/default-antenna and antenna changes. Tuning is sent only by the explicit
segment 1..6 actions; the old generic tune assignment is retained as an unused
numeric value. Configured automatic band control remains gated by amplifier
control being enabled, a valid address and reported mains ON. An enabled amplifier
in Operate on a different band still inhibits PTT; Off/Standby does not create
that mismatch inhibit. No amplifier firmware is changed.

The common bus adapter checks the configured amplifier's reported mains state
for every addressed application command, including remote terminal traffic. When
mains is OFF (also the startup default), only the legacy mains-toggle/power-on
command is permitted. Commands queued while ON are checked again before sending
or retrying; disallowed work is cancelled between frames without a resend error.
Already-started UART frames finish normally. Broadcast bus maintenance and
transport ACKs remain intact. The original FinnPA `99,99` antenna notification
sets `flag_start_tune` even though it preserves band/segment, so it cannot serve
as an antenna-only update; selected antenna data accompanies explicit segment
commands while ON. A true antenna-only command needs a later FinnPA change.

The menu owns its input state, bounds numeric editors and paginates all sixteen
errors. No selected band is a valid display state. Transmit-sensitive changes
wait for PTT release. Rendering never applies a menu choice.
The meter editor accepts AUTO or peer addresses 1..254; a no-op turn at a limit
does not discard the current meter sample.

The Errors menu identifies the first failed bus operation since initialization.
`Resend A13 C43 x8` means destination 13 (decimal), command 0x43 (hexadecimal),
eight transmission attempts without a successful ACK. `TX full`, `No sync`,
`TX stall` and `Bad msg` distinguish queue rejection, synchronization loss,
physical TX timeout and invalid requests; they also show address and command.
The snapshot is saved before removing a queue entry and survives later traffic
and clearing the displayed error. Restart resets it. It adds six bytes of bus
state, no bus messages and no serial output or configuration-protocol changes.

## Driver unit v2

Commands validate all output numbers before mutation, use 32-bit masks for twenty
outputs, and preserve per-radio ownership of TX/RX combinations. All changed PTT
inputs are handled from one port sample. The foreground defers unsafe mutations;
the transport delays their critical ACKs until they can be consumed and applied.
Retries share the pending entry, and lost SYNC discards it. Old driver firmware
still ACKs queue acceptance and retains its original implementation bugs.
See [driver review](DRIVER_UNIT_V2.md) for board mappings and qualification limits.

Missing-PING output cleanup remains disabled, as requested until after initial
hardware tests. Unexpected resets during TX are explicitly deferred: the user
confirmed that driver PTT inputs come from the panel's TX ACTIVE output, so its
reset can look like normal un-keying before the new startup routine can run.
Startup recovery does not claim to protect that interval or to measure RF/contacts.

## Tests and hardware acceptance

The Qt 6 Configurator has a separate asynchronous serial transport and versioned
readback flow. Reads replace the GUI only after validation; normal INI saving is
then available. The selected serial port persists in the INI. EEPROM record saves
compare page segments and skip unchanged data, waiting for changed pages to finish
before ACK. See [Configurator protocol and validation](CONFIGURATOR.md).

`tools/test.py` compiles production modules on the host with warnings as errors.
It covers protocol byte values and malformed frames, comparison with unmodified
legacy WMV code, slot timing and AVR UART registers, serial retries, scheduler
wrap/overflow, sequencer overlap/re-key/locks, storage page/bounds failures,
view ownership, fonts/clipping, failed LCD recovery, menus, submenus, integrated
output routing, CAT ASCII/BCD, setup framing and legacy write fixtures, UART
backpressure, W5100 state/stream handling, motherboard relay bounds and PS/2 parity.
Additional integration tests cover application protections and bus dispatch,
independent rotator errors, GPIO LED mapping, all keypad byte values, button
debounce, station-list rebuilding, elapsed-time saturation and shutdown under
queue pressure/offline conditions.
Encoder and PS/2 adapter tests exercise the production interrupt handlers with
register mocks. Power-meter regression tests exercise the actual radio-PTT,
menu and band-change code, including source changes while PTT is held.
Rotator tests cover full/offline queues, duplicate and excess stops, bounded
polling, ordering, failed heading commands, and a band configuration reload
between requesting and delivering a stop. Input tests change the AUX selection
and assignment while held and exercise release retry and shutdown coordination.
Stream recovery tests cover every oversized length and every possible offset
of an embedded valid packet; WMV also checks that embedded SYNC cannot rephase
the node. Remote-dispatch tests cover session reset, direct-command wake,
unsigned heading bytes, malformed inputs and PTT/shutdown guards.
Presence and application tests cover addresses 1..254, complete band interlocks
beyond the display limit, malformed mainbox status, overflow protection and safe
slot reuse. Embedded ACK tests verify that rejected frame payloads cannot retire
pending serial or WMV transmissions.

Qt tests use real localhost sockets and an offscreen actual MainWindow in an
isolated temporary settings directory. The AVR build uses the actual target
headers and legacy packed data/enum ABI. No tests program hardware.
Qt socket/UI tests also cover hostname connection, failed lookup, cancellation,
superseding a lookup, timeout, settings persistence and reconnect; they use a
local TCP server and the reserved `.invalid` domain for failed lookups.

### Communication and timing review — 2026-12-10

**Front panel.** Reviewed the main-loop ordering, WMV/internal UART delivery,
relay worker, Ethernet service, native sessions and replies, setup transfer and
CAT queues. The Ethernet tests check the shared 64-byte SPI payload budget and
at most one incoming action per service slice, including two busy clients and
one stalled peer. Switching tests exercise lost/delayed ACKs, full queues, PTT
held during changes, startup recovery and controlled restart. Native tests cover
independent sessions, conflicting edits, stale band contexts and AUX STOP retry
and lease expiry. No wire-format or relay-timing change was needed in this pass.

**Controller.** Fixed disconnection on a valid burst exceeding the 64-message
receive queue. A full queue now pauses parsing until the consumer creates room;
ordered messages remain intact. Each receive slice handles at most 64 frames and
reads at most 4,096 new bytes, with a cancellable continuation for unread data.
The GUI consumes up to eight messages per 10 ms tick instead of one, reducing
metadata/terminal backlog. Explicit Disconnect cancels delayed reconnect/reboot
timers; the expected disconnect during a requested reboot still reconnects.
Socket tests cover a 200-message burst, an unread tail with no subsequent write,
disconnect during pending work, cancelled reconnect and reboot recovery.

**Configurator.** The next request now waits until all notifications for the
previous reply have returned. This prevents a modal progress dialog or another
callback that dispatches Qt events from advancing the transfer early. Duplicate
ACKs remain ignored during those callbacks, and cancellation invalidates deferred
notifications. Regression tests exercise nested event processing, cancellation,
repeated uploads, readback failures and the supplied station INIs. Exported
Configurator packets also pass through the production firmware configuration
decoder, including the new segment AMP TUNE settings.

**Status Panel.** Fixed a parser overflow when a valid burst contained many short
frames: buffered frames are now consumed before another socket chunk is read.
Parsing yields after 64 frames, and only one continuation timer can be pending.
Disconnect cancels that work. UI notifications are combined per receive slice.
A loopback test sends 2,000 short metadata frames followed by a single state
snapshot and verifies that the connection and final state are retained. Existing
tests cover reconnect isolation, stale states, analyzer cancellation and pickup
changes, including rejected readings belonging to the previous band.

#### Follow-up under queue pressure

The front panel records rotator ownership after a movement command enters the
bus queue. Controlled restart and live setup release motion owned by either
Ethernet client and retry queuing STOP as space becomes available. A missing
motor board can still exhaust the eight WMV transmission attempts. A bus ACK
confirms receipt and cannot measure whether the motor physically stopped.
During sustained settings reads the Ethernet scheduler interleaves replies
with due status snapshots. Tests cover two clients, shutdown with a full queue,
and 600 consecutive reads. The front-panel build uses 112,138 bytes of flash
and 6,722 bytes of static SRAM, leaving 1,470 bytes for runtime use.

If the Controller loses fresh status while an operator holds CW, CCW or AUX,
it releases the control using the original session. Queued settings edits are
discarded when the box enters setup or shutdown. Applying multiple menu edits
checks capacity for the whole batch so queue pressure cannot leave the dialog
waiting for a write that was never queued.

Configurator tests now cover a duplicate ACK split across serial reads and
cancellation while building an upload or starting readback. The legacy ACK
contains no request ID. A whole duplicate that first arrives after the next
write is on the wire is indistinguishable from that write’s ACK.
The host run passed 22,594 commands from 45 Configurator exports through the
firmware decoder and exercised the new panel with the original driver handlers.

Status Panel closes an open control menu when the band context changes and
rejects an obsolete antenna toggle if a second operator changed the displayed
combination. Its outgoing queue reserves room for a STOP to each of the four
rotators when ordinary clicks fill the socket buffer. Loopback tests exercise
these cases. The Controller and Status Panel also give each analyzer HTTP
request a two-second deadline. A test streams partial data
and verifies the next poll can start even when the previous response stalls.

These are host/socket and AVR compilation checks, not measurements on the live
station. The following hardware acceptance checks still apply.

Before release, verify mixed old/new devices under simultaneous traffic, scope
USART/RS485 enable and slot edges, exercise all sequencer timing/polarity profiles,
unplug/reconnect W5100 clients and I2C devices, confirm both LCD controller halves,
and exercise PS/2 key transmit/receive with the actual board. Measure worst-case
stack use and loop/interrupt latency with LCD, CAT, Ethernet and bus load together.
Check encoder direction, steps per detent and rapid reversals under that same
load, and confirm the knob's physical bounce does not produce extra steps.

Hardware implementation references consulted:

- [WIZnet W5100 datasheet](https://docs.wiznet.io/assets/files/W5100_DS_V128E-68b8612e5ec92bb4cdf8f53cf6bfb8a9.pdf)
- [WIZnet W5100 reference driver](https://github.com/Wiznet/ioLibrary_Driver/blob/master/Ethernet/W5100/w5100.c)
- [Microchip AVR313 PS/2 keyboard application note](https://ww1.microchip.com/downloads/en/appnotes/91056c.pdf)
- [Microchip ATmega128 datasheet, timer0 clock selection](https://ww1.microchip.com/downloads/en/devicedoc/doc2467.pdf)
- [Microchip ATmega2560 datasheet, external interrupt sensing](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/ATmega640-1280-1281-2560-2561-Datasheet-DS40002211A.pdf#page=111)
- [Qt asynchronous hostname connection](https://doc.qt.io/qt-6/qabstractsocket.html#connectToHost)
- [Kenwood TS-590 command reference](https://www.kenwood.com/i/products/info/amateur/pdf/ts590_g_pc_command_en_rev3.pdf)
