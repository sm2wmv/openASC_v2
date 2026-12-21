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
    if(!status.selected_band || !status.current_band_portion ||
       status.current_band_portion>band_ctrl_segment_count()) return;
    if(segment_duration) {
        active=2; expires=event_queue_time()+(uint32_t)segment_duration*1000u;
    }
    /* A same-segment key can enable the override with popups disabled. */
    main_update_status_field();
}
uint8_t frequency_display_text(char *text,uint8_t size,uint8_t permanent)
{
    uint32_t hz;
    uint8_t portion=status.current_band_portion;
    char label[4]="S-";
    if(active && (int32_t)(event_queue_time()-expires)>=0) active=0;
    if(!permanent && !active) return 0;
    /* Show the selected relay segment, including a manual override, even
     * when the current CAT frequency belongs to a different segment. */
    if(!status.selected_band || portion>band_ctrl_segment_count()) portion=0;
    if(portion) {
        label[1]='0'+portion;
        if(band_ctrl_segment_overridden()) label[2]='*';
    }
    if(active==2) {
        if(portion) {
            const struct_band_segment *segment=band_ctrl_get_band_ptr()->segments+portion-1u;
            snprintf_P(text,size,PSTR("%s %u-%u kHz"),label,segment->low,segment->high);
            return 1;
        }
        active=0;
        if(!permanent) return 0;
    }
    hz=radio_get_frequency_hz();
    if(hz) {
        snprintf_P(text,size,PSTR("%s TX: %lu.%03lu.%02lu"),label,
            (unsigned long)(hz/1000000ul),(unsigned long)(hz/1000ul%1000ul),
            (unsigned long)(hz/10ul%100ul));
    }
    else {
        if(!permanent) { active=0; return 0; }
        snprintf_P(text,size,PSTR("%s CAT: --.---.--"),label);
    }
    return 1;
}
