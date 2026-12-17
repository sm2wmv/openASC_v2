/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_REMOTE_STREAM_H
#define OPENASC_REMOTE_STREAM_H
#include <stdint.h>
#define REMOTE_PAYLOAD_MAX 44
typedef struct {
    uint8_t phase, command, length, position, data[REMOTE_PAYLOAD_MAX];
    uint32_t last_byte;
} remote_stream;
/* Inbound legacy TCP framing uses an 8-bit length. Outbound uses 16 bits. */
uint8_t remote_stream_byte(remote_stream *stream, uint8_t byte, uint32_t now);
#endif
