/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wmv_bus/maintenance.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
static unsigned ages, pings, polls;
static uint8_t ready=1, capacity=1;
static bus_result result=WMV_OK;
void bus_ping_advance(uint16_t ticks) { ages+=ticks; }
void bus_check_tx_status(void) { ++polls; }
uint8_t bus_allowed_to_send(void) { return ready; }
uint8_t bus_tx_available(void) { return capacity; }
uint8_t bus_get_address(void) { return 12; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    assert(from==12 && to==0 && flags==0 && cmd==BUS_CMD_PING && length==1 && *data==DEVICE_ID_ROTATOR_UNIT);
    if(result==WMV_OK) ++pings;
    return result;
}
static void tick(unsigned count) { while(count--) bus_maintenance_tick(); }
int main(void)
{
    unsigned i;
    bus_maintenance_init();
    for(i=0;i<99;++i) { tick(1); assert(bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT)==1); }
    assert(ages==0 && pings==0);
    tick(1); bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT); assert(ages==1);
    tick(1400); bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT); assert(ages==15 && pings==1);
    for(i=0;i<1000;++i) bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT);
    assert(ages==15 && pings==1); /* Tight foreground loops cannot spam PINGs. */
    ready=0; tick(60000); bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT); assert(pings==1 && ages==615);
    ready=1; capacity=0; bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT); assert(pings==1);
    capacity=1; result=WMV_FULL; bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT); assert(pings==1);
    result=WMV_OK; bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT); assert(pings==2);
    tick(70000); assert(bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT)==UINT16_MAX);
    assert(pings==3 && ages==1270 && polls>1000);
    puts("Bus maintenance: correct presence aging, bounded catch-up, queue retry and no duplicate PINGs passed");
    return 0;
}
