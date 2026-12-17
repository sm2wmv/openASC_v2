/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_MILLISECOND_CLOCK_H
#define OPENASC_MILLISECOND_CLOCK_H
#include <stdint.h>
/* 14.7456 MHz / 64 = 230.4 ticks per millisecond. CTC counts OCR + 1.
 * Initialize OCR to 229 and fraction to 2, then call at each compare IRQ.
 * The application clock averages exactly 1 ms; WMV bus timing is independent. */
#define MILLISECOND_CLOCK_INITIAL_COMPARE 229
#define MILLISECOND_CLOCK_INITIAL_FRACTION 2
static inline uint8_t millisecond_clock_next(uint8_t *fraction)
{
    *fraction += 2;
    if (*fraction >= 5) { *fraction -= 5; return 230; }
    return 229;
}
#endif
