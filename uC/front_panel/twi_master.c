/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/io.h>
#include "../global.h"
#include <util/delay.h>
#include "twi_master.h"

#define TWI_POLL_LIMIT 4096u
static uint8_t wait_complete(void)
{
    uint16_t left = TWI_POLL_LIMIT;
    while (!(TWCR & (1u << TWINT))) if (!--left) return TWI_TIMEOUT;
    return TWI_OK;
}
static uint8_t status_is(uint8_t expected)
{
    uint8_t result = wait_complete();
    if (result) return result;
    if ((TWSR & 0xf8u) == expected) return TWI_OK;
    if ((TWSR & 0xf8u) == 0x20 || (TWSR & 0xf8u) == 0x48) return TWI_NO_DEVICE;
    return TWI_PROTOCOL;
}
static uint8_t start(uint8_t address, uint8_t repeated)
{
    uint8_t result;
    TWCR = (1u << TWINT) | (1u << TWEN) | (1u << TWSTA);
    result = status_is(repeated ? 0x10 : 0x08);
    if (result) return result;
    TWDR = address;
    TWCR = (1u << TWINT) | (1u << TWEN);
    return status_is(address & 1u ? 0x40 : 0x18);
}
static uint8_t write_bytes(const uint8_t *data, uint8_t size)
{
    uint8_t result;
    while (size--) {
        TWDR = *data++;
        TWCR = (1u << TWINT) | (1u << TWEN);
        result = status_is(0x28);
        if (result) return result;
    }
    return TWI_OK;
}
void i2c_init(void)
{
#if defined(__AVR_ATmega32__)
    PORTC |= (1u << 0) | (1u << 1);
#else
    PORTD |= (1u << 0) | (1u << 1);
#endif
    TWSR = 0;
#if defined(DEVICE_TYPE_POWERMETER_PICKUP_V2)
    /* Local ADS1115 only. Round the divider up to stay within Fast-mode
     * (TWBR=11 and SCL=388 kHz at 14.7456 MHz, prescaler 1). */
    TWBR = (F_CPU + 799999UL) / 800000UL - 8u;
#else
    TWBR = (F_CPU / 100000UL - 16u) / 2u;
#endif
    TWCR = (1u << TWEN);
}
void twi_retry_delay(void) { _delay_us(200); }

uint8_t twi_transfer(uint8_t address, const uint8_t *prefix, uint8_t prefix_size,
                     const uint8_t *tx, uint8_t tx_size, uint8_t *rx, uint8_t rx_size)
{
    uint8_t result, writing = prefix_size || tx_size || !rx_size;
    uint16_t left = TWI_POLL_LIMIT;
    if (address > 127 || (prefix_size && !prefix) || (tx_size && !tx) || (rx_size && !rx)) return TWI_INVALID;
    result = start((uint8_t)((address << 1) | !writing), 0);
    if (!result && writing) result = write_bytes(prefix, prefix_size);
    if (!result && writing) result = write_bytes(tx, tx_size);
    if (!result && writing && rx_size) result = start((address << 1) | 1u, 1);
    while (!result && rx_size) {
        --rx_size;
        TWCR = (1u << TWINT) | (1u << TWEN) | (rx_size ? (1u << TWEA) : 0);
        result = status_is(rx_size ? 0x50 : 0x58);
        if (!result) *rx++ = TWDR;
    }
    if ((TWSR & 0xf8u) != 0x38) { /* Do not issue STOP after losing arbitration. */
        TWCR = (1u << TWINT) | (1u << TWEN) | (1u << TWSTO);
        while (TWCR & (1u << TWSTO)) if (!--left) { result = TWI_TIMEOUT; break; }
    }
    if (result) { TWCR = 0; TWCR = (1u << TWEN); }
    return result;
}
