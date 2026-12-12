# SJ2W RUN/inband PTT controller

This ATmega128 board sits between the PTT collector, the openASC front panel and the two radios. Build its standalone firmware from the repository root with `python tools/build.py support_op`. The output is `build/support_op/support_op.hex`.

On a route using the RUN antenna path, the board asserts the openASC FOOTSW request on PB4 and reads the permission return on PD4. Both signals are active low. The amplifier keys at tick 30. The board first checks permission at tick 60, then every tick through tick 90 inclusive. Once it accepts permission it requires 60 more ticks of continuous permission before keying the radio. Each newly selected radio also gets its own full 120-tick lead.

| First accepted return, in ticks after FOOTSW | Radio PTT on a steady RUN request |
| --- | --- |
| Present at 60 | 120 |
| 75 | 135 |
| 90 | 150 |
| Still absent at 90 | Radio stays unkeyed until the request is released and a fresh one succeeds |

The board continues checking permission on every tick, including the keying tick and throughout transmission. A dropout after acceptance cancels the request and starts the release sequence. On timeout, the already-keyed amplifier starts its 20-tick release tail at tick 90. Independent INBAND operation on its own antenna uses its normal sequence.

The RUN radio key and its two PTT indicators turn on together at the end of the radio lead. On release the radio drops after 10 ticks and the amplifier after 20. The Timer0 prescaler and compare value match the archived board firmware.

For comparison with DXLog's 300 ms pre-delay, a steady, uncontested RUN input adds at most 12 input-polling and settling ticks before FOOTSW. The board therefore asserts radio PTT within 132 ticks for an on-time return or 162 ticks for the latest accepted return. Each tick is 8192 CPU clocks. At 8 MHz the two bounds are about 135 ms and 166 ms. The full station budget also includes the delay to the inband input and the radio's PTT-to-ready time.

`python tools/test.py` includes the GPIO-level handoff regression in `tests/inband_handoff_test.c`.
