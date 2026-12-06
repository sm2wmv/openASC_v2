/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CAT_PREAMP_H
#define OPENASC_CAT_PREAMP_H
#include <stdint.h>
void cat_preamp_init(uint8_t model,uint8_t mode);
uint8_t cat_preamp_supported(uint8_t model);
/* A live choice change keeps the original band/path snapshots for restoration. */
void cat_preamp_set_mode(uint8_t mode);
void cat_preamp_frame(const uint8_t *frame,uint8_t length,uint32_t now);
void cat_preamp_poll(uint8_t wanted,uint8_t main_band,uint8_t transmitting,uint32_t now);
uint8_t cat_preamp_busy(void);
/* Continue servicing saved originals even after the override is disabled. */
uint8_t cat_preamp_active(void);
void cat_preamp_release(uint32_t now);
#endif
