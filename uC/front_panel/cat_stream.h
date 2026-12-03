/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CAT_STREAM_H
#define OPENASC_CAT_STREAM_H
#include <stdint.h>
typedef struct {
    uint8_t model, address, count, invalid, previous, prefix[13];
    uint32_t last_byte;
} cat_stream;
void cat_stream_init(cat_stream *stream,uint8_t model,uint8_t address);
/* Valid frequency replies only. Units remain kHz (legacy 16-bit ABI).
 * Kenwood IF; Icom CI-V 00/03 from the configured radio. */
uint8_t cat_stream_byte(cat_stream *stream,uint8_t byte,uint32_t now,uint16_t *frequency);
#endif
