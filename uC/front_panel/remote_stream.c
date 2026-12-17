/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "remote_stream.h"
uint8_t remote_stream_byte(remote_stream *s, uint8_t byte, uint32_t now)
{
    if ((uint32_t)(now - s->last_byte) > 1000u) s->phase = 0;
    s->last_byte = now;
    switch (s->phase) {
    case 0: s->phase = byte == 0xfe ? 1 : 0; break;
    case 1: s->phase = byte == 0xfe ? 2 : 0; break;
    case 2: s->command = byte; s->phase = 3; break;
    case 3:
        s->length = byte; s->position = 0;
        s->phase = byte ? 4 : 5;
        break;
    case 4:
        /* Discard an oversized packet to its declared end. Embedded preambles
         * are payload bytes, never commands, even when the packet is rejected. */
        if(s->length<=REMOTE_PAYLOAD_MAX) s->data[s->position]=byte;
        ++s->position;
        if (s->position == s->length) s->phase = 5;
        break;
    case 5:
        s->phase = byte == 0xfe ? 1 : 0;
        return byte == 0xfd && s->length<=REMOTE_PAYLOAD_MAX;
    default: s->phase = 0; break;
    }
    return 0;
}
