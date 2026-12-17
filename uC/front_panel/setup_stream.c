/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "setup_stream.h"
int8_t setup_stream_byte(setup_stream *s,uint8_t byte,uint32_t now)
{
    if((uint32_t)(now-s->last_byte)>1000u) s->phase=0;
    s->last_byte=now;
    switch(s->phase) {
    case 0: s->phase=byte==0xfe ? 1 : 0; break;
    case 1: s->phase=byte==0xfe ? 2 : 0; break;
    case 2: s->command=byte; s->phase=3; break;
    case 3: s->length=byte; s->position=0; s->phase=byte ? 4 : 5; break;
    case 4:
        /* Discard an oversized packet to its declared end, including any
         * embedded preambles. They must not become configuration commands. */
        if(s->length<=SETUP_PAYLOAD_MAX) s->data[s->position]=byte;
        if(++s->position==s->length) s->phase=5;
        break;
    case 5:
        s->phase=byte==0xfe ? 1 : 0;
        return byte==0xfd && s->length<=SETUP_PAYLOAD_MAX ? 1 : -1;
    default: s->phase=0; break;
    }
    return 0;
}
