/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#ifndef OPENASC_PICKUP_ADC_H
#define OPENASC_PICKUP_ADC_H
#include <stdint.h>

/* ADC0 (FWD), ADC1 (REF), ADC0 (FWD). Timestamps use the free-running
 * frequency capture counter, in CPU cycles modulo 65536. */
typedef struct { uint16_t code[3], tick[3]; } AdcTriplet;
void a2d_init(void);
uint8_t a2d_start(void);
uint8_t a2d_take(AdcTriplet *out);
#endif
