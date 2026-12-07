/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "maintenance.h"
#include "bus.h"
#include "bus_ping.h"
#include "bus_commands.h"
#include "../atomic.h"
static volatile uint16_t pending_ms;
static uint16_t ping_ms;
static uint8_t presence_ms;
void bus_maintenance_init(void)
{
    OPENASC_ATOMIC { pending_ms=0; }
    ping_ms=0; presence_ms=0;
}
void bus_maintenance_tick(void)
{
    if(pending_ms != UINT16_MAX) ++pending_ms;
}
uint16_t bus_maintenance_poll(uint8_t device_type)
{
    uint16_t elapsed;
    uint32_t total;
    OPENASC_ATOMIC { elapsed=pending_ms; pending_ms=0; }
    total=(uint32_t)presence_ms+elapsed;
    if(total>=100u) bus_ping_advance((uint16_t)(total/100u));
    presence_ms=(uint8_t)(total%100u);
    total=(uint32_t)ping_ms+elapsed;
    ping_ms=total>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL ? BUS_DEVICE_STATUS_MESSAGE_INTERVAL : (uint16_t)total;
    bus_check_tx_status();
    if(ping_ms>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL && bus_allowed_to_send() && bus_tx_available() &&
       bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_PING,1,&device_type)==WMV_OK)
        ping_ms=0;
    return elapsed;
}
