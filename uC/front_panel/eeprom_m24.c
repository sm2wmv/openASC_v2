/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Bounded M24 transactions.
 */
#include <stdint.h>
#include <string.h>
#include "eeprom_m24.h"
#include "twi_master.h"
#define PAGE_SIZE 64u
#define READY_ATTEMPTS 32u

static uint8_t wait_ready(void)
{
    uint8_t attempt, result;
    for (attempt = 0; attempt < READY_ATTEMPTS; ++attempt) {
        result = twi_transfer(EEPROM_M24_ADDR >> 1, 0, 0, 0, 0, 0, 0);
        if (result != TWI_NO_DEVICE) return result;
        twi_retry_delay();
    }
    return TWI_NO_DEVICE;
}

unsigned char eeprom_m24_write_block(unsigned int address, unsigned int length, unsigned char *data)
{
    uint8_t result;
    if ((!data && length) || (uint32_t)address + length > 65536UL) return TWI_INVALID;
    while (length) {
        uint8_t prefix[2] = { (uint8_t)(address >> 8), (uint8_t)address };
        uint8_t count = PAGE_SIZE - (address % PAGE_SIZE);
        if (count > length) count = length;
        result = wait_ready();
        if (result) return result;
        result = twi_transfer(EEPROM_M24_ADDR >> 1, prefix, 2, data, count, 0, 0);
        if (result) return result;
        data += count; address += count; length -= count;
    }
    return wait_ready();
}

unsigned char eeprom_m24_read_block(unsigned int address, unsigned int length, unsigned char *data)
{
    uint8_t *begin = data;
    unsigned int total = length;
    if ((!data && length) || (uint32_t)address + length > 65536UL) return TWI_INVALID;
    while (length) {
        uint8_t prefix[2] = { (uint8_t)(address >> 8), (uint8_t)address };
        uint8_t count = length > PAGE_SIZE ? PAGE_SIZE : length;
        uint8_t result = twi_transfer(EEPROM_M24_ADDR >> 1, prefix, 2, 0, 0, data, count);
        if (result) { memset(begin, 0, total); return result; }
        data += count; address += count; length -= count;
    }
    return TWI_OK;
}
unsigned char eeprom_m24_update_block(unsigned int address, unsigned int length, const unsigned char *data)
{
    uint8_t previous[PAGE_SIZE], result;
    if ((!data && length) || (uint32_t)address + length > 65536UL) return TWI_INVALID;
    if (!length) return TWI_OK;
    result = wait_ready();
    if (result) return result;
    while (length) {
        uint8_t first = 0, last;
        uint8_t count = PAGE_SIZE - (address % PAGE_SIZE);
        if (count > length) count = length;
        result = eeprom_m24_read_block(address, count, previous);
        if (result) return result; /* A failed comparison must never trigger a write. */
        while (first < count && previous[first] == data[first]) ++first;
        if (first < count) {
            uint16_t start_address = address + first;
            uint8_t prefix[2] = { (uint8_t)(start_address >> 8), (uint8_t)start_address };
            last = count;
            while (previous[last-1] == data[last-1]) --last;
            result = twi_transfer(EEPROM_M24_ADDR >> 1, prefix, 2, data+first, last-first, 0, 0);
            if (result) return result;
            result = wait_ready();
            if (result) return result; /* Do not ACK the save while EEPROM is busy. */
        }
        data += count; address += count; length -= count;
    }
    return TWI_OK;
}
unsigned char eeprom_m24_write_byte(unsigned int address, unsigned char value)
{ return eeprom_m24_write_block(address, 1, &value); }
unsigned char eeprom_m24_read_byte(unsigned int address)
{
    unsigned char value = 0;
    eeprom_m24_read_block(address, 1, &value);
    return value;
}
