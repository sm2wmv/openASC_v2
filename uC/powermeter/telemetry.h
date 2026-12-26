/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef POWERMETER_TELEMETRY_H
#define POWERMETER_TELEMETRY_H
#include "measurement.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/passive_hold.h"
#include "../wmv_bus/bus_commands.h"
/* Both pickups clock Timer 0 at 14745600 / 1024 / (14 + 1) = 960 Hz.
 * Count hardware periods here. Keep the existing idle and calibration timings. */
#ifdef CAL_MODE
#define METER_ACTIVE_TICKS 1000u
#else
#define METER_ACTIVE_TICKS 96u
#endif
#define METER_IDLE_TICKS 2000u
#define METER_SLEEP_TICKS 1000u
#define METER_WAKE_W 10u

typedef struct { uint16_t transmit_ticks, idle_ticks; uint8_t sleeping, valid; } MeterTelemetry;
static inline void meter_telemetry_tick(MeterTelemetry *s,uint16_t elapsed)
{
    s->transmit_ticks=meter_elapsed(s->transmit_ticks,elapsed);
    s->idle_ticks=meter_elapsed(s->idle_ticks,elapsed);
    if(s->idle_ticks>=METER_SLEEP_TICKS) s->sleeping=1;
}
static inline void meter_telemetry_sample(MeterTelemetry *s,double forward)
{
    s->valid=1;
    if(forward>=METER_WAKE_W) {
        s->idle_ticks=0;
        if(s->sleeping) { s->sleeping=0; s->transmit_ticks=METER_ACTIVE_TICKS; }
    }
}
/* Keep only the latest measurement while waiting for the bus. A successful
 * enqueue starts a fresh interval, even if several deadlines were missed. */
static inline uint8_t meter_telemetry_send(MeterTelemetry *s,uint8_t type,double forward,double reflected,double vswr)
{
    uint8_t data[7];
    uint16_t f,r,v;
    if(!s->valid || s->transmit_ticks<(s->sleeping ? METER_IDLE_TICKS : METER_ACTIVE_TICKS) ||
       passive_hold_active() || !bus_allowed_to_send() || !bus_tx_available()) return 0;
    f=meter_value(forward); r=meter_value(reflected); v=meter_value(vswr*100.0);
    data[0]=type; data[1]=(uint8_t)(f>>8); data[2]=(uint8_t)f;
    data[3]=(uint8_t)(r>>8); data[4]=(uint8_t)r; data[5]=(uint8_t)(v>>8); data[6]=(uint8_t)v;
    if(bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_POWERMETER_STATUS,7,data)!=WMV_OK)
        return 0;
    s->transmit_ticks=0;
    s->valid=0;
    return 1;
}
#endif
