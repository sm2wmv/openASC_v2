/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CAT_STREAM_H
#define OPENASC_CAT_STREAM_H
#include <stdint.h>
typedef struct {
    uint8_t model, address, count, invalid, previous, prefix[37];
    uint32_t last_byte;
    uint32_t vfo_hz[2];
    int16_t tx_offset[2];
    uint8_t valid, tx_vfo;
} cat_stream;
void cat_stream_init(cat_stream *stream,uint8_t model,uint8_t address);
/* New TX profiles only: false means required state is unknown/unsupported. */
uint8_t cat_stream_tx_frequency(const cat_stream *stream,uint16_t *frequency);
/* Valid frequency replies only. Units remain kHz (legacy 16-bit ABI).
 * Legacy Kenwood IF and Icom CI-V 00/03; FTDX101, K3 and TS-590
 * select the transmit VFO and apply XIT before conversion to kHz.
 * Icom TX uses the radio's explicit 1C 03 frequency, without synthesising
 * XIT or substituting an RX-only 00/03 message. New profiles publish only
 * after the required TX state is known. */
uint8_t cat_stream_byte(cat_stream *stream,uint8_t byte,uint32_t now,uint16_t *frequency);
#endif
