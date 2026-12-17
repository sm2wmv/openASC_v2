/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_KEYBOARD_H
#define OPENASC_KEYBOARD_H
#include <stdint.h>
typedef struct { uint8_t bit, data, parity; } ps2_decoder;
uint8_t ps2_receive_bit(volatile ps2_decoder *decoder, uint8_t high, uint8_t *byte);
void keyboard_init(void);
void keyboard_poll(uint32_t now);
#endif
