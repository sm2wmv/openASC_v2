/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef POWERMETER_TELEMETRY_H
#define POWERMETER_TELEMETRY_H
#include "measurement.h"
#include "report.h"
#include "power_filter.h"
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
static inline void meter_telemetry_sample(MeterTelemetry *s,double forward,double peak)
{
    s->valid=1;
    /* A short burst can finish before the first confirmed block. */
    if(forward>=METER_WAKE_W || (s->sleeping && peak>=METER_WAKE_W)) {
        s->idle_ticks=0;
        if(s->sleeping) { s->sleeping=0; s->transmit_ticks=METER_ACTIVE_TICKS; }
    }
}
/* Preserve the seven original bytes. Append a display-only peak in watts.
 * Only a successful enqueue starts the next measurement interval. */
static inline uint8_t meter_telemetry_send(MeterTelemetry *s,uint8_t type,struct_status *sample)
{
    uint8_t data[METER_REPORT_SIZE];
    uint16_t f,r,v,peak;
    if(passive_hold_active()) {
        /* Do not replay a pre-maintenance peak when a long hold ends. */
        sample->peak_fwd_power=0;
        return 0;
    }
    if(!s->valid || s->transmit_ticks<(s->sleeping ? METER_IDLE_TICKS : METER_ACTIVE_TICKS) ||
       !bus_allowed_to_send() || !bus_tx_available()) return 0;
    f=meter_value(sample->curr_fwd_power); r=meter_value(sample->curr_ref_power);
    v=meter_value(sample->curr_vswr*100.0);
    peak=meter_value(sample->peak_fwd_power);
    if(peak<f) peak=f; /* A live block may straddle a report boundary. */
    data[0]=type; data[1]=(uint8_t)(f>>8); data[2]=(uint8_t)f;
    data[3]=(uint8_t)(r>>8); data[4]=(uint8_t)r; data[5]=(uint8_t)(v>>8); data[6]=(uint8_t)v;
    data[7]=(uint8_t)(peak>>8); data[8]=(uint8_t)peak;
    if(bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_POWERMETER_STATUS,sizeof data,data)!=WMV_OK)
        return 0;
    sample->peak_fwd_power=0;
    s->transmit_ticks=0;
    s->valid=0;
    return 1;
}
#endif
