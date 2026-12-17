/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "keyboard.h"
uint8_t ps2_receive_bit(volatile ps2_decoder *d, uint8_t high, uint8_t *byte)
{
    high=high!=0;
    if (!d->bit) {
        if (!high) { d->bit=1; d->data=d->parity=0; }
    } else if (d->bit<=8) {
        d->data|=(uint8_t)(high<<(d->bit-1)); d->parity^=high; ++d->bit;
    } else if (d->bit==9) { d->parity^=high; ++d->bit; }
    else {
        d->bit=0;
        if (high && d->parity) { *byte=d->data; return 1; }
    }
    return 0;
}
