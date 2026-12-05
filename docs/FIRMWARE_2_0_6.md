# Front-panel 2.0.6: encoder response

The previous input loop consumed only one queued encoder step per main-loop
pass. During a fast turn, interrupts could capture steps faster than foreground
work consumed them, leaving the heading changing after the knob stopped. The
user's video shows this delayed movement. A confirm press could also accept an
older heading before its pending encoder steps were applied.

Each input pass now processes the queued count present at its start, in arrival
order, then handles buttons. Display invalidations combine into the next frame
instead of requiring a main-loop/display pass for each step. The snapshot bounds
the batch at 32 events; new interrupt captures wait for the next pass. Reversals
are preserved individually so clamping at band/menu limits still behaves
correctly. Setup and shutdown discard pending movement without applying it.

The interrupt decoder and sequence-based bounce filtering are unchanged. The
EC11B family information lists 30 detents and 15 pulses per revolution, consistent
with the existing two events per quadrature cycle. The supplied board schematic
and netlist show R99/R100 as external 4.7 kOhm pull-ups on PE7/PE6, and C12/C13 as
100 nF capacitors to ground. The user reports that the resistors are likely
fitted and the capacitors likely omitted. This update changes no pin pull-ups or
hardware requirements; the actual assembled board has not been measured.

Encoder family reference: [Alps Alpine EC11B](https://tech.alpsalpine.com/e/products/category/encorders/sub/01/series/ec11b/).

Host tests exercise the production interrupt decoder with bounce, reversals,
invalid transitions and queue wrap/overflow. Input integration tests add a full
32-event burst, movement followed by idle passes, reversal at a clamped boundary,
fresh captures during dispatch, setup/shutdown suppression, and confirmation of
the final heading when movement and a debounced press arrive together.
The AVR image uses 86,946 bytes of flash and 5,837 bytes of static RAM: 78 bytes
more flash and unchanged static RAM compared with 2.0.5.

For the hardware test, flash only the front-panel HEX. Turn slowly and rapidly
in both directions, release the knob, and check that the heading stops promptly.
Then turn and press to confirm a heading; also check band selection and menus.
This addresses a reproduced software backlog; additional electrical issues would
still need investigation if erratic movement remains after this update.

No EEPROM layout or settings upload changes are required. The Configurator,
Controller, motherboard, driver, sensor and amplifier firmware are unchanged.
All 2.0.5 live-setup, amplifier-status and network-save updates remain applicable.
