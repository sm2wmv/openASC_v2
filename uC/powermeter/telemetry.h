/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef POWERMETER_TELEMETRY_H
#define POWERMETER_TELEMETRY_H
#include "measurement.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/passive_hold.h"
#include "../wmv_bus/bus_commands.h"
typedef struct { uint16_t transmit_ms, idle_ms; uint8_t sleeping, valid; } MeterTelemetry;
static inline void meter_telemetry_tick(MeterTelemetry *s,uint16_t elapsed)
{
    s->transmit_ms=meter_elapsed(s->transmit_ms,elapsed);
    s->idle_ms=meter_elapsed(s->idle_ms,elapsed);
    if(s->idle_ms>=POWER_LAST_CHANGE_TIME) s->sleeping=1;
}
static inline void meter_telemetry_sample(MeterTelemetry *s,double forward)
{
    s->valid=1;
    if(forward>=NO_FWD_PWR_LIMIT) {
        s->idle_ms=0;
        if(s->sleeping) { s->sleeping=0; s->transmit_ms=POWER_TRANSMIT_INTERVAL1; }
    }
}
static inline void meter_telemetry_send(MeterTelemetry *s,uint8_t type,double forward,double reflected,double vswr)
{
    uint8_t data[7];
    uint16_t f=meter_value(forward), r=meter_value(reflected), v=meter_value(vswr*100.0);
    if(passive_hold_active() || !s->valid || s->transmit_ms<(s->sleeping ? POWER_TRANSMIT_INTERVAL2 : POWER_TRANSMIT_INTERVAL1) ||
       !bus_allowed_to_send() || !bus_tx_available()) return;
    data[0]=type; data[1]=(uint8_t)(f>>8); data[2]=(uint8_t)f;
    data[3]=(uint8_t)(r>>8); data[4]=(uint8_t)r; data[5]=(uint8_t)(v>>8); data[6]=(uint8_t)v;
    if(bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_POWERMETER_STATUS,7,data)==WMV_OK)
        s->transmit_ms=0;
}
#endif
