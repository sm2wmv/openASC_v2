/* SPDX-License-Identifier: GPL-3.0-or-later
 * Changes only the existing status field; never takes ownership of a view.
 */
#include <stdio.h>
#include <avr/pgmspace.h>
#include "frequency_display.h"
#include "radio_interface.h"
#include "band_ctrl.h"
#include "main.h"
#include "../event_queue.h"
static uint8_t frequency_duration,segment_duration,active;
static uint32_t previous,expires;
void frequency_display_clear(void) { active=0; }
void frequency_display_init(uint8_t frequency_seconds,uint8_t segment_seconds)
{
    frequency_duration=frequency_seconds; segment_duration=segment_seconds;
    active=0; previous=expires=0;
}
void frequency_display_poll(void)
{
    uint32_t hz=radio_get_frequency_hz(),now=event_queue_time();
    uint8_t changed=0;
    if(hz!=previous) {
        previous=hz; changed=1;
        if(hz && frequency_duration && active!=2) { active=1; expires=now+(uint32_t)frequency_duration*1000u; }
        else if(!hz && active==1) active=0;
    }
    if(active && (int32_t)(now-expires)>=0) { active=0; changed=1; }
    if(changed) main_update_status_field();
}
void frequency_display_segment(void)
{
    if(segment_duration && status.selected_band && status.current_band_portion &&
       status.current_band_portion<=band_ctrl_segment_count()) {
        active=2; expires=event_queue_time()+(uint32_t)segment_duration*1000u;
        main_update_status_field();
    }
}
uint8_t frequency_display_text(char *text,uint8_t size,uint8_t permanent)
{
    uint32_t hz;
    if(active && (int32_t)(event_queue_time()-expires)>=0) active=0;
    if(active==2) {
        if(status.selected_band && status.current_band_portion && status.current_band_portion<=band_ctrl_segment_count()) {
            const struct_band_segment *segment=band_ctrl_get_band_ptr()->segments+status.current_band_portion-1u;
            snprintf_P(text,size,PSTR("S%u %u-%u kHz"),(unsigned)status.current_band_portion,segment->low,segment->high);
            return 1;
        }
        active=0;
    }
    if(!permanent && active!=1) return 0;
    hz=radio_get_frequency_hz();
    if(hz) snprintf_P(text,size,PSTR("CAT %lu.%06lu MHz"),(unsigned long)(hz/1000000ul),(unsigned long)(hz%1000000ul));
    else {
        if(!permanent) { active=0; return 0; }
        snprintf_P(text,size,PSTR("CAT: no fresh data"));
    }
    return 1;
}
