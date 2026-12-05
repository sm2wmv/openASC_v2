/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CAT_POWER_H
#define OPENASC_CAT_POWER_H
#include <stdint.h>
enum { CAT_POWER_OFF, CAT_POWER_PENDING, CAT_POWER_CONFIRMED, CAT_POWER_FAILED };
void cat_power_init(uint8_t model,uint8_t enabled);
void cat_power_band_changed(uint8_t band);
void cat_power_poll(uint8_t transmitting,uint32_t now);
void cat_power_frame(const uint8_t *frame,uint8_t length);
void cat_power_frequency(uint8_t band);
void cat_power_lost(void);
uint8_t cat_power_status(void);
uint8_t cat_power_enabled(void);
uint8_t cat_power_inhibited(void);
uint8_t cat_power_busy(void);
uint8_t cat_power_supported(uint8_t model);
/* Explicit ON also retries the current band; menu changes persist. */
void cat_power_set_enabled(uint8_t enabled);
#endif
