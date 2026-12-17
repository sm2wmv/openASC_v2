/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_TWI_MASTER_H
#define OPENASC_TWI_MASTER_H
#include <stdint.h>
enum { TWI_OK, TWI_NO_DEVICE, TWI_TIMEOUT, TWI_PROTOCOL, TWI_INVALID };
void i2c_init(void);
/* Foreground only, 7-bit address. Optional prefix/write/read with repeated START.
 * Every peripheral wait has a fixed limit. No ISR, heap or persistent buffers. */
uint8_t twi_transfer(uint8_t address, const uint8_t *prefix, uint8_t prefix_size,
                     const uint8_t *tx, uint8_t tx_size, uint8_t *rx, uint8_t rx_size);
void twi_retry_delay(void);
#endif
