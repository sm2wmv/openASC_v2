/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 */
#include <stdint.h>
#include <avr/pgmspace.h>
#include "powermeter.h"
#include "display_handler.h"
static powermeter_struct values;
static uint8_t active;
static uint16_t full_scale;
static const uint16_t ranges[] PROGMEM = {150,1000,1500,2000,3000,5000,10000,15000};
void powermeter_init(unsigned int text_rate, unsigned int bar_rate)
{
    powermeter_reset_values();
    values.text_update_rate = text_rate; values.bargraph_update_rate = bar_rate;
    active = 0;
}
void powermeter_reset_values(void)
{
    values.curr_fwd_pwr_value = values.curr_ref_pwr_value = values.curr_vswr_value = 0;
    full_scale = 0;
}
void powermeter_set_active(unsigned char state)
{
    if (active == (state != 0)) return;
    active = state != 0;
    display_handler_new_view_powermeter();
}
void powermeter_update_values(unsigned int fwd, unsigned int ref, unsigned int vswr, unsigned char type)
{
    values.curr_fwd_pwr_value = fwd; values.curr_ref_pwr_value = ref; values.curr_vswr_value = vswr;
    full_scale = type < sizeof ranges / sizeof ranges[0] ? pgm_read_word(&ranges[type]) : 0;
}
unsigned char powermeter_bar_percent(unsigned int power, unsigned char reflected)
{
    uint32_t scaled;
    if (!full_scale) return 0;
    scaled = (uint32_t)power * (reflected ? 100u * REF_SCALE_PARAM : 100u) / full_scale;
    return scaled > 100 ? 100 : (unsigned char)scaled;
}
unsigned char powermeter_is_active(void) { return active; }
unsigned int powermeter_get_text_update_rate(void) { return values.text_update_rate; }
unsigned int powermeter_get_bargraph_update_rate(void) { return values.bargraph_update_rate; }
unsigned int powermeter_get_fwd_power(void) { return values.curr_fwd_pwr_value; }
unsigned int powermeter_get_ref_power(void) { return values.curr_ref_pwr_value; }
unsigned int powermeter_get_vswr(void) { return values.curr_vswr_value; }
