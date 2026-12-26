/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ADS1115_H
#define ADS1115_H
#include <stdint.h>
enum { ADS1115_REF=0, ADS1115_FWD=1 };
typedef enum { ADS1115_ERROR, ADS1115_BUSY, ADS1115_READY } AdsResult;
#define ADS1115_ADDR 0x48u /* Seven-bit I2C address. */
uint8_t ads1115_start(uint8_t channel);
/* Check conversion complete and channel identity; never return stale bytes
 * on a bus error. Negative single-ended ADC readings are clamped to zero. */
AdsResult ads1115_read(uint8_t channel,uint16_t *value);
#endif
