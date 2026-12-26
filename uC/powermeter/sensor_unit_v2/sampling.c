/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/pgmspace.h>
#include "sampling.h"
#include "ads1115.h"
#include "input.h"
#include "../telemetry.h"
#include "../../global.h"

/* Do not poll I2C while the ADC is converting. The ready bit decides when
 * the conversion is complete, including parts with a slower oscillator. */
#define TIMER_HZ (F_CPU/64UL)
#define US_TO_TICKS(us) ((TIMER_HZ*(us)+999999UL)/1000000UL)
#define MAX_GAP_MS 6u
#define MAX_GAP_TICKS (TIMER_HZ*MAX_GAP_MS/1000UL)
#define RETRY_MS 40u

static MeterTelemetry telemetry;
static uint16_t started;
static uint8_t running, channel, band, retry_ms, step;
#ifdef CAL_MODE
static uint16_t log_ms;
#endif

static void restart(uint8_t delay)
{
    input_reset();
    running=telemetry.valid=step=0;
    band=status.curr_band;
    retry_ms=delay;
}

static uint8_t start(uint8_t next)
{
    if(!ads1115_start(next)) { restart(RETRY_MS); return 0; }
    started=sensor_ticks();
    channel=next;
    running=1;
    return 1;
}

/* Repeated sampling at a fixed interval can put FWD in the troughs
 * and REF on the peaks of an otherwise well-matched signal. Vary the
 * spacing between blocks. Every three consecutive blocks use short,
 * medium and long waits, with a different spread on each row to avoid
 * repeating the same phase. Also take a short step halfway through each
 * block. The shortest wait covers single-shot startup at 860 SPS with a
 * slow ADC clock. At 388 kHz the two reads and next setup take about
 * 0.33 ms on the wire, plus firmware and interrupt overhead. */
#define SHOTS_PER_BLOCK (2*POWER_PAIRS_PER_BLOCK)
static const uint16_t waits[] PROGMEM={
    US_TO_TICKS(1350), US_TO_TICKS(1700), US_TO_TICKS(2400),
    US_TO_TICKS(1425), US_TO_TICKS(1925), US_TO_TICKS(2500),
    US_TO_TICKS(1375), US_TO_TICKS(1825), US_TO_TICKS(2275)
};
#define SHOTS_PER_CYCLE (SHOTS_PER_BLOCK*(sizeof waits / sizeof waits[0]))

static uint16_t wait_ticks(void)
{
    if(step%SHOTS_PER_BLOCK==POWER_PAIRS_PER_BLOCK) return US_TO_TICKS(1350);
    return pgm_read_word(&waits[step/SHOTS_PER_BLOCK]);
}

static void acquire(uint16_t elapsed)
{
    uint16_t age,code,stamp=started;
    uint8_t completed=channel;
    AdsResult adc;
    InputResult result;
    if(band!=status.curr_band) restart(0);
    if(!running) {
        if(elapsed<retry_ms) { retry_ms-=(uint8_t)elapsed; return; }
        start(ADS1115_FWD);
        return;
    }
    age=sensor_ticks()-started;
    if(elapsed>=MAX_GAP_MS || age>MAX_GAP_TICKS) { restart(RETRY_MS); return; }
    if(age<wait_ticks()) return;
    adc=ads1115_read(channel,&code);
    if(adc==ADS1115_BUSY) return;
    if(adc!=ADS1115_READY) { restart(RETRY_MS); return; }
    /* Launch the next single shot before doing any floating point work. */
    if(!start(completed==ADS1115_FWD ? ADS1115_REF : ADS1115_FWD)) return;
    if((uint16_t)(started-stamp)>MAX_GAP_TICKS) { restart(RETRY_MS); return; }
    if(++step==SHOTS_PER_CYCLE) step=0;
    result=input_sample(completed,code,stamp);
    if(result==INPUT_INVALID) { restart(RETRY_MS); return; }
    if(result==INPUT_RISING) {
        /* The first above-floor FWD is the start of the new block.
         * Its REF conversion is already running. */
        step=1;
        telemetry.valid=0;
        return;
    }
    if(result==INPUT_MORE) return;
    if(result==INPUT_READY) meter_telemetry_sample(&telemetry,status.curr_fwd_power);
    else telemetry.valid=0;
#ifdef CAL_MODE
    if(log_ms>=POWER_DIAGNOSTIC_INTERVAL) { log_ms=0; input_log_diagnostics(); }
#endif
}

void sensor_poll(uint16_t elapsed_ms)
{
    meter_telemetry_tick(&telemetry,elapsed_ms);
#ifdef CAL_MODE
    log_ms=meter_elapsed(log_ms,elapsed_ms);
#endif
    acquire(elapsed_ms);
    if(meter_telemetry_send(&telemetry,current_coupler.pickup_type,status.curr_fwd_power,
                            status.curr_ref_power,status.curr_vswr))
        input_reported();
}
