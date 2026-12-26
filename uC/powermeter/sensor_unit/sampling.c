/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "../../atomic.h"
#include <avr/pgmspace.h>
#include "sampling.h"
#include "input.h"
#include "../telemetry.h"

/* Space the triplets out to avoid locking to a repeated RF envelope.
 * Each group of four covers about 25 ms. All three conversions within
 * one triplet are back-to-back, with the CPU free to service the bus. */
static const uint8_t intervals[] PROGMEM={5,7,4,8,6,5,8,6,7,4,6,6};
/* Timer 0 counts from 0 to 14. Use 13 phases, relatively prime to
 * the 12 intervals above, so the two patterns do not repeat together.
 * The last two counts leave time to service the foreground loop. */
static uint8_t start_phase;
static MeterTelemetry telemetry;
static uint16_t elapsed;
static uint8_t waiting, step;
#ifdef CAL_MODE
static uint16_t log_ticks;
#endif

/* The RF divider can deliver over 100,000 edges/s on 10 m. Collect
 * just four consecutive edges per measurement, then mask only capture
 * interrupts. Timer 1 must keep running for the ADC timestamps. */
static volatile uint16_t edges[4];
static volatile uint8_t captured;

ISR(TIMER1_CAPT_vect)
{
    uint16_t edge=ICR1;
    uint8_t index=captured;
    if(index<4) edges[index++]=edge;
    captured=index;
    if(index==4) TIMSK&=~(1u<<TICIE1);
}

static void arm_capture(void)
{
    OPENASC_ATOMIC {
        captured=0;
        TIFR=(1u<<ICF1);
        TIMSK|=(1u<<TICIE1);
    }
}

static void update_band(void)
{
    uint16_t frequency=0;
    /* A complete buffer is immutable until the foreground rearms it. */
    if(captured==4) {
        uint16_t periods[3];
        for(uint8_t i=0;i<3;i++) periods[i]=edges[i+1]-edges[i];
        frequency=meter_capture_frequency(periods);
    }
    arm_capture(); /* Discard any partial measurement from the last window. */
    if(frequency<1000) return;
    status.curr_freq=frequency;
    if(frequency<2500) status.curr_band=0;
    else if(frequency<5000) status.curr_band=1;
    else if(frequency<12000) status.curr_band=2;
    else if(frequency<20000) status.curr_band=3;
    else if(frequency<23000) status.curr_band=4;
    else status.curr_band=5;
}

void sensor_init(void)
{
    arm_capture();
    input_reset();
    waiting=step=start_phase=telemetry.valid=0;
    elapsed=0;
    a2d_init();
}

static void acquire(void)
{
    AdcTriplet samples;
    InputResult result;
    if(waiting) {
        /* Timer 1 wraps in 4.44 ms. Never accept a stalled triplet as
         * a short one merely because its timestamps have wrapped. */
        if(elapsed>=3) { sensor_init(); return; }
        if(!a2d_take(&samples)) return;
        waiting=0;
        uint8_t previous_band=status.curr_band;
        update_band();
        if(status.curr_band!=previous_band) telemetry.valid=0;
        result=input_triplet(&samples);
        if(result==INPUT_INVALID) { sensor_init(); return; }
        if(result==INPUT_MORE) return;
        if(result!=INPUT_READY) { telemetry.valid=0; return; }
        meter_telemetry_sample(&telemetry,status.curr_fwd_power);
#ifdef CAL_MODE
        if(log_ticks>=POWER_DIAGNOSTIC_INTERVAL) {
            log_ticks=0;
            input_log_diagnostics();
        }
#endif
        return;
    }
    uint8_t due=pgm_read_byte(&intervals[step]);
    if(elapsed<due || (elapsed==due && TCNT0<start_phase)) return;
    if(!a2d_start()) {
        if(elapsed>=12) sensor_init(); /* Warm-up conversion never finished. */
        return;
    }
    waiting=1;
    elapsed=0;
    if(++step==sizeof intervals) step=0;
    start_phase+=5;
    if(start_phase>=13) start_phase-=13;
}

void sensor_poll(uint16_t elapsed_ticks)
{
    meter_telemetry_tick(&telemetry,elapsed_ticks);
    elapsed=meter_elapsed(elapsed,elapsed_ticks);
#ifdef CAL_MODE
    log_ticks=meter_elapsed(log_ticks,elapsed_ticks);
#endif
    acquire();
    if(meter_telemetry_send(&telemetry,current_coupler.pickup_type,status.curr_fwd_power,
                            status.curr_ref_power,status.curr_vswr))
        input_reported();
}
