# Behavior and validation

## Display ownership

One foreground view controller selects the screen. Shutdown and configuration
have highest priority, then an open menu, screensaver, focused editor and normal
operating views. Power-meter updates cannot replace an open menu. Closing the menu
resolves the appropriate current operating view instead of replaying view history.
The screensaver displays the existing openASC / SM2WMV bitmap. RTC polling and
periodic clock repaints are removed; the legacy setup command for setting the RTC
remains accepted for configurator compatibility.

Drawing is clipped and a full frame is committed once. LCD busy waits have a
fixed limit; failure retains the repaint request and retries recovery once per
second. The host test renders the actual legacy bitmap to `build/tests/screensaver.pbm`.
RX labels use the selected slot's validity, so a configured antenna in slot 12
is shown even when earlier slots are empty.

## Ethernet and Controller

The W5100 socket engine handles reset, listen, reconnect, command completion and
SEND_OK without blocking the main loop on network progress. Each poll transfers
at most 128 payload bytes; RX and TX alternate when both need service. Unstable
hardware size registers, command stalls, missing SEND_OK and SPI faults have
bounded recovery paths. Control/status traffic takes priority over display copies.
A display copy is abandoned before SEND if its source framebuffer changes; only
the newest complete frame is sent, at no more than ten frames per second. No
second 1 KB framebuffer is allocated. A quiet screen sends no repeated images.
An existing status packet is sent every five seconds when there is queue space,
so the SEND timeout can recover a quiet connection whose client disappeared.

Both asymmetric TCP formats remain unchanged: panel-to-client uses a two-byte
length; client-to-panel uses one byte. Parsers treat FE/FD inside payloads as data,
not frame boundaries. Qt clears pending commands on disconnect so an old reset,
relay or rotation command cannot replay after reconnect. RX antenna buttons are
reused, bounded to twelve, and cleared when disconnected.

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

The main window keeps its 566x600 layout and the original button proportions:
70-pixel utility buttons and equal 90-pixel TX and RX antenna buttons. The lower
area remains available for other radios' band activity. A dedicated LCD widget
decodes the original page bytes and preserves the original wide 347x82 rendering
inside a 94-pixel-tall frame. Its painting is clipped and independent of window
geometry or the RX antenna sidebar. Old GLCD location offsets are ignored and
removed from the INI file when settings are saved. The rotator window and its
800x600 touch layout are unchanged. Connected-layout tests exercise zero, eight
and twelve RX antennas, radio activity and an unavailable power meter.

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

Remote bus PTT is a separate held source from the physical footswitch. Releasing
one cannot cancel the other. Five-byte legacy amplifier status packets are
accepted without inventing an antenna-combination value; extended packets retain
the antenna match check. Band-conflict and reflected-power protection use the
actual sequencer lock/release path in integration tests.

## Runtime, input and shutdown

Elapsed application time is processed with bounded arithmetic rather than a loop
for every missed millisecond. Both boards average 1 ms using timer0 at /64 and
alternating 230/231 counter ticks. WMV timer2 cadence is unchanged. Buttons require
four stable 10 ms samples independently; PTT inputs are polled separately.
Local and remote controls share validated actions, including delayed RX/submenu
selection and heading limits. Deferred submenu commits apply every antenna's
selected position, so changing focus during the knob delay cannot lose a pending
selection. Unchanged routes do not generate redundant relay commands.
Automatic CAT follows band-portion changes even
when the band itself is unchanged, and waits while transmitting.
Motherboard power-button timers saturate at their startup, debounce and release
limits; large elapsed-time samples cannot wrap their AVR arithmetic. Narrower
counters reduce static RAM without changing the power-button behavior.

Shutdown has its own state machine. It inhibits new transmissions, waits for all
PTT tails, saves runtime state once, clears routed outputs, waits for ACK/settling,
announces shutdown and then requests motherboard power-off. A failed bus permits
power-off after ten seconds following PTT release; that timeout never shortens
a radio/amplifier release tail. Configuration mode follows the same power-button
path. Repeated shutdown requests cannot restart the deadlines.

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

USART interrupts only move bytes through fixed rings. Foreground parsers handle
setup and Kenwood/Icom CAT data, with overflow/timeout recovery. CAT polling
requires a complete command slot and a quiet, idle radio bridge. There is no
dynamic allocation. Full UART observation queues reset parsing rather than
joining unrelated frame fragments.

The route worker sends at most one command per call and waits for transport
space. Changed groups release old destinations before activating new ones;
rapid changes retain ownership of already queued outputs so those can be cleared.
Empty routes clear outputs. RX selection scans all twelve configured slots.
Pending routes, deferred knob selections, acknowledgements and settling time
inhibit PTT. Integration tests exercise actual antenna/band/submenu code.

The menu owns its input state, bounds numeric editors and paginates all sixteen
errors. No selected band is a valid display state. Transmit-sensitive changes
wait for PTT release. Rendering never applies a menu choice.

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

Qt tests use real localhost sockets and an offscreen actual MainWindow in an
isolated temporary settings directory. The AVR build uses the actual target
headers and legacy packed data/enum ABI. No tests program hardware.
Qt socket/UI tests also cover hostname connection, failed lookup, cancellation,
superseding a lookup, timeout, settings persistence and reconnect; they use a
local TCP server and the reserved `.invalid` domain for failed lookups.

Before release, verify mixed old/new devices under simultaneous traffic, scope
USART/RS485 enable and slot edges, exercise all sequencer timing/polarity profiles,
unplug/reconnect W5100 clients and I2C devices, confirm both LCD controller halves,
and exercise PS/2 key transmit/receive with the actual board. Measure worst-case
stack use and loop/interrupt latency with LCD, CAT, Ethernet and bus load together.

Hardware implementation references consulted:

- [WIZnet W5100 datasheet](https://docs.wiznet.io/assets/files/W5100_DS_V128E-68b8612e5ec92bb4cdf8f53cf6bfb8a9.pdf)
- [WIZnet W5100 reference driver](https://github.com/Wiznet/ioLibrary_Driver/blob/master/Ethernet/W5100/w5100.c)
- [Microchip AVR313 PS/2 keyboard application note](https://ww1.microchip.com/downloads/en/appnotes/91056c.pdf)
- [Microchip ATmega128 datasheet, timer0 clock selection](https://ww1.microchip.com/downloads/en/devicedoc/doc2467.pdf)
- [Qt asynchronous hostname connection](https://doc.qt.io/qt-6/qabstractsocket.html#connectToHost)
- [Kenwood TS-590 command reference](https://www.kenwood.com/i/products/info/amateur/pdf/ts590_g_pc_command_en_rev3.pdf)
