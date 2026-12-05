#include "../band_plan.h"
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bus.h"
#include "bus_ping.h"
#include "../atomic.h"
#include <string.h>
#define MAINBOX_COUNT 6
static bus_struct_ping_status devices[DEF_NR_DEVICES];
static bus_struct_ping_status snapshot;
static unsigned char mainbox_snapshot[MAINBOX_COUNT];
static volatile uint8_t capacity_exceeded;

static uint8_t valid_address(uint8_t address)
{
    return address >= 1 && address < 255;
}
static bus_struct_ping_status *find_device(uint8_t address)
{
    uint8_t i;
    if(valid_address(address)) for(i=0;i<DEF_NR_DEVICES;++i)
        if(devices[i].addr==address) return &devices[i];
    return 0;
}
void bus_ping_init(void)
{
    OPENASC_ATOMIC {
        memset(devices, 0, sizeof devices);
        memset(&snapshot, 0, sizeof snapshot);
        memset(mainbox_snapshot, 0, sizeof mainbox_snapshot);
        capacity_exceeded=0;
    }
}
void bus_ping_new_stamp(unsigned char address, unsigned char type, unsigned char length, unsigned char *data)
{
    if (!valid_address(address) || (length && !data)) return;
    if (length > sizeof devices[0].data) length = sizeof devices[0].data;
    OPENASC_ATOMIC {
        uint8_t i;
        bus_struct_ping_status *device=find_device(address);
        if(!device) for(i=0;i<DEF_NR_DEVICES;++i)
            if(!devices[i].addr || (!(devices[i].flags&(1u<<PING_FLAG_DEV_PRESENT)) &&
                                   (devices[i].flags&(1u<<PING_FLAG_PROCESSED)))) {
                device=&devices[i]; break;
            }
        if(device) {
            memset(device, 0, sizeof *device);
            device->addr = address; device->device_type = type;
            device->flags = (1U << PING_FLAG_DEV_PRESENT);
            if (length) memcpy(device->data, data, length);
        } else capacity_exceeded=1; /* Never silently evict a live or unreported peer. */
    }
}
void bus_ping_tick(void)
{ bus_ping_advance(1); }
void bus_ping_advance(uint16_t ticks)
{
    uint8_t i;
    if(!ticks) return;
    OPENASC_ATOMIC {
        for (i = 0; i < DEF_NR_DEVICES; ++i) {
            bus_struct_ping_status *device = &devices[i];
            if (device->flags & (1U << PING_FLAG_DEV_PRESENT)) {
                uint16_t remaining=BUS_PING_TIMEOUT_LIMIT+1u-device->time_last_ping;
                if (ticks>=remaining) {
                    device->time_last_ping=BUS_PING_TIMEOUT_LIMIT+1u;
                    device->flags &= (uint8_t)~(1U << PING_FLAG_DEV_PRESENT);
                } else device->time_last_ping+=ticks;
            }
        }
    }
}
int8_t bus_ping_device_is_present(uint8_t address)
{
    uint8_t present=0;
    OPENASC_ATOMIC {
        const bus_struct_ping_status *device=find_device(address);
        if(device) present=(device->flags&(1u<<PING_FLAG_DEV_PRESENT))!=0;
    }
    return present;
}
uint8_t bus_ping_capacity_exceeded(void) { return capacity_exceeded; }
uint8_t bus_ping_band_conflict(uint8_t own,uint16_t bands)
{
    uint8_t i;
    if(!bands) return 0;
    for(i=0;i<DEF_NR_DEVICES;++i) {
        uint8_t address=0,band=0;
        OPENASC_ATOMIC {
            const bus_struct_ping_status *p=&devices[i];
            if(p->addr!=own && p->device_type==DEVICE_ID_MAINBOX &&
               (p->flags&(1u<<PING_FLAG_DEV_PRESENT))) {
                address=p->addr; band=p->data[1];
            }
        }
        if(address && band>=1 && band<=BAND_MAX && (bands&((uint16_t)1u<<(band-1u)))) return address;
    }
    return 0;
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
        const bus_struct_ping_status *device=index<254 ? find_device(index+1u) : 0;
        memset(&snapshot, 0, sizeof snapshot);
        if(device) snapshot=*device;
    }
    return &snapshot; /* Compatibility view, valid until the next getter call. */
}
unsigned char *bus_ping_get_mainbox_adresses(void)
{
    uint8_t i,j,k;
    /* Foreground view only: take a short snapshot of each peer, then sort with
     * interrupts enabled. Ordinary pings and expiry do not rebuild this list. */
    memset(mainbox_snapshot,0,sizeof mainbox_snapshot);
    for(i=0;i<DEF_NR_DEVICES;++i) {
        uint8_t address=0;
        OPENASC_ATOMIC {
            if(devices[i].device_type==DEVICE_ID_MAINBOX &&
               (devices[i].flags&(1u<<PING_FLAG_DEV_PRESENT))) address=devices[i].addr;
        }
        if(address) for(j=0;j<MAINBOX_COUNT;++j) if(!mainbox_snapshot[j] || address<mainbox_snapshot[j]) {
            for(k=MAINBOX_COUNT-1;k>j;--k) mainbox_snapshot[k]=mainbox_snapshot[k-1];
            mainbox_snapshot[j]=address; break;
        }
    }
    return mainbox_snapshot;
}
unsigned char bus_ping_get_device_type(unsigned char index)
{
    uint8_t type=0;
    OPENASC_ATOMIC {
        const bus_struct_ping_status *device=index<254 ? find_device(index+1u) : 0;
        if(device) type=device->device_type;
    }
    return type;
}
void bus_ping_clear_device(unsigned char address)
{
    if (!valid_address(address)) return;
    OPENASC_ATOMIC {
        bus_struct_ping_status *device=find_device(address);
        if(device) memset(device,0,sizeof *device);
    }
}
