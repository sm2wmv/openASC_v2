/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SETUP_STREAM_H
#define OPENASC_SETUP_STREAM_H
#include <stdint.h>
#define SETUP_PAYLOAD_MAX 50
typedef struct {
    uint8_t phase, command, length, position, data[SETUP_PAYLOAD_MAX];
    uint32_t last_byte;
} setup_stream;
/* FE FE CMD LEN8 DATA FD, exactly as used by the original Configurator.
 * 1 = complete, -1 = malformed frame, 0 = incomplete. No allocation. */
int8_t setup_stream_byte(setup_stream *stream,uint8_t byte,uint32_t now);
#endif
