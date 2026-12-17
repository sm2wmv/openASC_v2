/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 */
#include <stdint.h>
#include <string.h>
#include <avr/pgmspace.h>
#include "powermeter.h"
#include "display_handler.h"
#include "../event_queue.h"
#include "../config_readback.h"
static powermeter_struct values;
static uint8_t active;
static uint16_t full_scale,configured_scale;
static uint8_t text_hold,marker_hold;
static struct peak { uint16_t value; uint32_t deadline; } peaks[4];
/* Fixed storage, two running sums: no history scan or division on reception. */
static uint16_t bar_history[CONFIG_METER_BAR_SAMPLES_MAX][2];
static uint32_t bar_sum[2];
static uint8_t bar_samples,bar_count,bar_head;
static void reset_average(void)
{
    bar_count=bar_head=0; bar_sum[0]=bar_sum[1]=0;
    /* Unused history is ignored until overwritten; no need to clear 64 bytes. */
}
static void average_sample(uint16_t fwd,uint16_t ref)
{
    if(bar_samples<=1) return;
    if(bar_count==bar_samples) {
        bar_sum[0]-=bar_history[bar_head][0]; bar_sum[1]-=bar_history[bar_head][1];
    } else ++bar_count;
    bar_history[bar_head][0]=fwd; bar_history[bar_head][1]=ref;
    bar_sum[0]+=fwd; bar_sum[1]+=ref;
    if(++bar_head==bar_samples) bar_head=0;
}
static void capture(struct peak *peak,uint16_t value,uint8_t hold,uint32_t now)
{
    if(!hold || value>=peak->value || (int32_t)(now-peak->deadline)>=0) {
        peak->value=value; peak->deadline=now+(uint16_t)hold*CONFIG_METER_HOLD_STEP_MS;
    }
}
static uint16_t held(unsigned char index,unsigned char hold)
{
    uint16_t value=(index&1u) ? values.curr_ref_pwr_value : values.curr_fwd_pwr_value;
    /* Rendering must not extend a hold; only a received peak may do that. */
    return !hold || (int32_t)(event_queue_time()-peaks[index].deadline)>=0 ? value : peaks[index].value;
}
static const uint16_t ranges[] PROGMEM = {150,1000,1500,2000,3000,5000,10000,15000};
void powermeter_init(unsigned int text_rate, unsigned int bar_rate)
{
    configured_scale=0;
    powermeter_reset_values();
    values.text_update_rate = text_rate; values.bargraph_update_rate = bar_rate;
    active = 0;
    powermeter_set_peak_hold(CONFIG_METER_HOLD_DEFAULT,CONFIG_METER_HOLD_DEFAULT);
    powermeter_set_bar_samples(CONFIG_METER_BAR_SAMPLES_DEFAULT);
}
void powermeter_set_full_scale(unsigned int watts)
{
    if(configured_scale==watts) return;
    configured_scale=watts;
    powermeter_reset_values();
}
void powermeter_set_peak_hold(unsigned char text,unsigned char marker)
{
    text_hold=text; marker_hold=marker;
    memset(peaks,0,sizeof peaks);
}
void powermeter_reset_values(void)
{
    values.curr_fwd_pwr_value = values.curr_ref_pwr_value = values.curr_vswr_value = 0;
    full_scale = 0;
    memset(peaks,0,sizeof peaks);
    reset_average();
}
void powermeter_set_bar_samples(unsigned char samples)
{
    bar_samples=samples>=1 && samples<=CONFIG_METER_BAR_SAMPLES_MAX ? samples : CONFIG_METER_BAR_SAMPLES_DEFAULT;
    reset_average();
}
void powermeter_set_active(unsigned char state)
{
    if (active == (state != 0)) return;
    active = state != 0;
    if(active) powermeter_reset_values(); /* A new transmission starts a new measurement. */
    display_handler_new_view_powermeter();
}
void powermeter_update_values(unsigned int fwd, unsigned int ref, unsigned int vswr, unsigned char type)
{
    uint16_t scale=configured_scale ? configured_scale :
        (type < sizeof ranges / sizeof ranges[0] ? pgm_read_word(&ranges[type]) : 0);
    uint32_t now=event_queue_time();
    if(scale!=full_scale) { memset(peaks,0,sizeof peaks); reset_average(); }
    values.curr_fwd_pwr_value = fwd; values.curr_ref_pwr_value = ref; values.curr_vswr_value = vswr;
    full_scale=scale;
    average_sample(fwd,ref);
    /* Capture every received sample, including peaks between LCD updates. */
    capture(&peaks[0],fwd,text_hold,now); capture(&peaks[1],ref,text_hold,now);
    capture(&peaks[2],fwd,marker_hold,now); capture(&peaks[3],ref,marker_hold,now);
}
unsigned int powermeter_get_text_power(unsigned char reflected)
{ return held(reflected ? 1 : 0,text_hold); }
unsigned char powermeter_get_peak_percent(unsigned char reflected)
{ return marker_hold ? powermeter_bar_percent(held(reflected ? 3 : 2,marker_hold),reflected) : 0; }
static uint8_t percent(uint32_t power,uint32_t scale,uint8_t reflected)
{
    uint32_t scaled;
    if (!scale) return 0;
    /* At most 16 * 65535 * 300: safely within 32 bits, including reflected. */
    scaled = power * (reflected ? 100u * REF_SCALE_PARAM : 100u) / scale;
    return scaled > 100 ? 100 : (unsigned char)scaled;
}
unsigned char powermeter_bar_percent(unsigned int power, unsigned char reflected)
{ return percent(power,full_scale,reflected); }
unsigned char powermeter_get_bar_percent(unsigned char reflected)
{
    /* Average actual received samples, not redraws, and keep fractional watts
     * until scaling. Startup uses only the samples received so far. */
    if(bar_count) return percent(bar_sum[reflected ? 1 : 0],(uint32_t)full_scale*bar_count,reflected);
    return powermeter_bar_percent(reflected ? values.curr_ref_pwr_value : values.curr_fwd_pwr_value,reflected);
}
unsigned char powermeter_is_active(void) { return active; }
unsigned int powermeter_get_text_update_rate(void) { return values.text_update_rate; }
unsigned int powermeter_get_bargraph_update_rate(void) { return values.bargraph_update_rate; }
unsigned int powermeter_get_fwd_power(void) { return values.curr_fwd_pwr_value; }
unsigned int powermeter_get_ref_power(void) { return values.curr_ref_pwr_value; }
unsigned int powermeter_get_vswr(void) { return values.curr_vswr_value; }
