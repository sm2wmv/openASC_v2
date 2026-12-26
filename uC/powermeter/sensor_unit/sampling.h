/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#ifndef OPENASC_PICKUP_SAMPLING_H
#define OPENASC_PICKUP_SAMPLING_H
#include <stdint.h>
void sensor_init(void);
void sensor_poll(uint16_t elapsed_ticks);
#endif
