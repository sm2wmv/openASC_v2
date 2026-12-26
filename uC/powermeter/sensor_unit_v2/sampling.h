/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SENSOR_V2_SAMPLING_H
#define OPENASC_SENSOR_V2_SAMPLING_H
#include <stdint.h>
/* Timer 1, CPU / 64. Read in foreground only. */
uint16_t sensor_ticks(void);
void sensor_poll(uint16_t elapsed_ms);
#endif
