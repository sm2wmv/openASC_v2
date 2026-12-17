/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Foreground-only RTC access.
 */
#include <stdint.h>
#include <string.h>
#include "ds1307.h"
#include "twi_master.h"
static uint8_t time_data[7], valid;
static uint8_t bcd(uint8_t value) { return ((value / 10u) << 4) | (value % 10u); }
static uint8_t decimal(uint8_t value) { return (value >> 4) * 10u + (value & 15u); }
static uint8_t valid_bcd(uint8_t value, uint8_t maximum)
{ return (value & 15u) < 10 && decimal(value) <= maximum; }
void ds1307_init(void) { valid = 0; }
unsigned char ds1307_set_time(char *data)
{
    uint8_t payload[9], i;
    if (!data || (uint8_t)data[0] > 59 || (uint8_t)data[1] > 59 || (uint8_t)data[2] > 23 ||
        (uint8_t)data[3] < 1 || (uint8_t)data[3] > 7 || (uint8_t)data[4] < 1 || (uint8_t)data[4] > 31 ||
        (uint8_t)data[5] < 1 || (uint8_t)data[5] > 12 || (uint8_t)data[6] > 99) return 0;
    payload[0] = 0;
    for (i = 0; i < 7; ++i) payload[i + 1] = bcd((uint8_t)data[i]);
    payload[8] = 0;
    if (twi_transfer(DS1307_ADDR, 0, 0, payload, sizeof payload, 0, 0) == TWI_OK) {
        memcpy(time_data, payload + 1, 7); valid = 1;
    } else valid = 0;
    return valid;
}
void ds1307_read(void)
{
    uint8_t reg = 0, data[7], hour;
    if (twi_transfer(DS1307_ADDR, &reg, 1, 0, 0, data, sizeof data) != TWI_OK ||
        (data[0] & 0x80) || !valid_bcd(data[0], 59) || !valid_bcd(data[1], 59)) { valid = 0; return; }
    hour = data[2];
    if (hour & 0x40) { /* Convert 12-hour RTC storage to the panel's 24-hour view. */
        if (!valid_bcd(hour & 0x1f, 12) || !(hour & 0x1f)) { valid = 0; return; }
        data[2] = bcd(decimal(hour & 0x1f) % 12u + ((hour & 0x20) ? 12 : 0));
    } else if (!valid_bcd(hour, 23)) { valid = 0; return; }
    memcpy(time_data, data, 7); valid = 1;
}
unsigned char ds1307_get_seconds(void) { return valid ? decimal(time_data[0]) : 255; }
unsigned char ds1307_get_minutes(void) { return valid ? decimal(time_data[1]) : 255; }
unsigned char ds1307_get_hours(void) { return valid ? decimal(time_data[2]) : 255; }
