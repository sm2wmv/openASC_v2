/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CAT_STREAM_H
#define OPENASC_CAT_STREAM_H
#include <stdint.h>
#include "yaesu_cat.h"
typedef struct {
    uint8_t model, address, invalid, previous, prefix[55], binary_kind;
    uint16_t count, binary_left;
    uint32_t last_byte;
    uint32_t vfo_hz[2];
    int16_t tx_offset[2];
    uint8_t valid, tx_vfo, refreshed, frame_length,frequency_observed;
} cat_stream;
void cat_stream_init(cat_stream *stream,uint8_t model,uint8_t address);
/* A command-tracked MP/MKV reply begins here; bare radio bytes cannot frame it. */
void cat_stream_binary_start(cat_stream *stream,uint8_t kind);
/* New TX profiles only: false means required state is unknown/unsupported. */
uint8_t cat_stream_tx_frequency(const cat_stream *stream,uint16_t *frequency);
uint8_t cat_stream_tx_hz(const cat_stream *stream,uint32_t *frequency);
/* Call after a valid frequency result. Credit a complete refresh of all TX
 * fields once, rather than letting selector-only replies keep stale data live. */
uint8_t cat_stream_take_response(cat_stream *stream);
/* Valid frequency replies only. Units remain kHz (legacy 16-bit ABI).
 * Legacy Kenwood IF and Icom CI-V 00/03; MP/MKV, FT-2000, FTDX101, K3 and TS-590
 * select the transmit VFO and apply XIT before conversion to kHz.
 * Icom TX uses the radio's explicit 1C 03 frequency, without synthesising
 * XIT or substituting an RX-only 00/03 message. New profiles publish only
 * after the required TX state is known. */
uint8_t cat_stream_byte(cat_stream *stream,uint8_t byte,uint32_t now,uint16_t *frequency);
#endif
