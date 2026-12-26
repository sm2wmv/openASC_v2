/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SERIAL_ROTATOR_HOLD_H
#define OPENASC_SERIAL_ROTATOR_HOLD_H
#include <stdint.h>
void serial_rotator_hold_begin(void);
uint8_t serial_rotator_hold_ready(void);
uint8_t serial_rotator_hold_end(void);
#endif
