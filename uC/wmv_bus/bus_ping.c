/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bus.h"
#include "bus_ping.h"
#include "../atomic.h"
#include <string.h>
#define MAINBOX_COUNT 6
static bus_struct_ping_status devices[DEF_NR_DEVICES];
static bus_struct_ping_status snapshot;
static unsigned char mainboxes[MAINBOX_COUNT];
static unsigned char mainbox_snapshot[MAINBOX_COUNT];

static uint8_t valid_address(uint8_t address)
{
    return address >= 1 && address <= DEF_NR_DEVICES;
}
static void rebuild_mainboxes(void)
{
    uint8_t i, count = 0;
    memset(mainboxes, 0, sizeof mainboxes);
    for (i = 0; i < DEF_NR_DEVICES && count < MAINBOX_COUNT; ++i)
        if (devices[i].device_type == DEVICE_ID_MAINBOX &&
            (devices[i].flags & (1U << PING_FLAG_DEV_PRESENT)))
            mainboxes[count++] = devices[i].addr;
}
void bus_ping_init(void)
{
    OPENASC_ATOMIC {
        memset(devices, 0, sizeof devices);
        memset(&snapshot, 0, sizeof snapshot);
        memset(mainboxes, 0, sizeof mainboxes);
    }
}
void bus_ping_new_stamp(unsigned char address, unsigned char type, unsigned char length, unsigned char *data)
{
    if (!valid_address(address) || (length && !data)) return;
    if (length > sizeof devices[0].data) length = sizeof devices[0].data;
    OPENASC_ATOMIC {
        bus_struct_ping_status *device = &devices[address - 1];
        memset(device, 0, sizeof *device);
        device->addr = address; device->device_type = type;
        device->flags = (1U << PING_FLAG_DEV_PRESENT);
        if (length) memcpy(device->data, data, length);
        rebuild_mainboxes();
    }
}
void bus_ping_tick(void)
{ bus_ping_advance(1); }
void bus_ping_advance(uint16_t ticks)
{
    uint8_t i, changed = 0;
    if(!ticks) return;
    OPENASC_ATOMIC {
        for (i = 0; i < DEF_NR_DEVICES; ++i) {
            bus_struct_ping_status *device = &devices[i];
            if (device->flags & (1U << PING_FLAG_DEV_PRESENT)) {
                uint16_t remaining=BUS_PING_TIMEOUT_LIMIT+1u-device->time_last_ping;
                if (ticks>=remaining) {
                    device->time_last_ping=BUS_PING_TIMEOUT_LIMIT+1u;
                    device->flags &= (uint8_t)~(1U << PING_FLAG_DEV_PRESENT);
                    changed = 1;
                } else device->time_last_ping+=ticks;
            }
        }
        if (changed) rebuild_mainboxes();
    }
}
int8_t bus_ping_device_is_present(uint8_t address)
{
    if (!valid_address(address)) return 0;
    return (devices[address - 1].flags & (1U << PING_FLAG_DEV_PRESENT)) != 0;
}
bus_struct_ping_status bus_ping_get_failed_ping(void)
{
    bus_struct_ping_status result;
    uint8_t i;
    memset(&result, 0, sizeof result);
    OPENASC_ATOMIC {
        for (i = 0; i < DEF_NR_DEVICES; ++i) {
            if (devices[i].addr && devices[i].time_last_ping > BUS_PING_TIMEOUT_LIMIT &&
                !(devices[i].flags & (1U << PING_FLAG_PROCESSED))) {
                result = devices[i];
                devices[i].flags |= (1U << PING_FLAG_PROCESSED);
                break; /* Report one; do not silently consume every failed peer. */
            }
        }
    }
    return result;
}
unsigned char bus_ping_get_failed_count(void)
{
    uint8_t i, count = 0;
    OPENASC_ATOMIC {
        for (i = 0; i < DEF_NR_DEVICES; ++i)
            if (devices[i].addr && devices[i].time_last_ping > BUS_PING_TIMEOUT_LIMIT &&
                !(devices[i].flags & (1U << PING_FLAG_PROCESSED))) ++count;
    }
    return count;
}
bus_struct_ping_status *bus_ping_get_ping_data(unsigned char index)
{
    OPENASC_ATOMIC {
        memset(&snapshot, 0, sizeof snapshot);
        if (index < DEF_NR_DEVICES) snapshot = devices[index];
    }
    return &snapshot; /* Compatibility view, valid until the next getter call. */
}
unsigned char *bus_ping_get_mainbox_adresses(void)
{
    OPENASC_ATOMIC { memcpy(mainbox_snapshot, mainboxes, sizeof mainboxes); }
    return mainbox_snapshot;
}
unsigned char bus_ping_get_device_type(unsigned char index)
{
    return index < DEF_NR_DEVICES ? devices[index].device_type : 0;
}
void bus_ping_clear_device(unsigned char address)
{
    if (!valid_address(address)) return;
    OPENASC_ATOMIC {
        memset(&devices[address - 1], 0, sizeof devices[0]);
        rebuild_mainboxes();
    }
}
