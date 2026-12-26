#include "front_panel/frequency_display.h"
#include "front_panel/band_ctrl.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
static struct_band band;
static uint32_t now,hz;
static unsigned updates;
static uint8_t segment_override;
unsigned char band_ctrl_segment_overridden(void) { return segment_override; }
uint32_t event_queue_time(void) { return now; }
uint32_t radio_get_frequency_hz(void) { return hz; }
void main_update_status_field(void) { ++updates; }
struct_band *band_ctrl_get_band_ptr(void) { return &band; }
unsigned char band_ctrl_segment_count(void) { return band.segment_count; }
int main(void)
{
    char text[25]; unsigned before;
    status.selected_band=BAND_80M; status.current_band_portion=1; band.segment_count=5;
    frequency_display_init(3,2); hz=3503339; frequency_display_poll();
    assert(frequency_display_text(text,sizeof text,0) && !strcmp(text,"S1 TX: 3.503.33"));
    hz=14250339; frequency_display_poll();
    assert(frequency_display_text(text,sizeof text,0) && !strcmp(text,"S1 TX: 14.250.33"));
    status.current_band_portion=3;
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S3 TX: 14.250.33"));
    before=updates; now=2000; frequency_display_poll(); assert(updates==before);
    hz=14250500; frequency_display_poll(); now=4999; frequency_display_poll();
    assert(frequency_display_text(text,sizeof text,0));
    now=5000; frequency_display_poll(); assert(!frequency_display_text(text,sizeof text,0));
    assert(frequency_display_text(text,sizeof text,1));
    hz=0; frequency_display_poll(); assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S3 CAT: --.---.--"));
    assert(!frequency_display_text(text,sizeof text,0));
    status.selected_band=BAND_6M; status.current_band_portion=6; band.segment_count=6;
    band.segments[5].low=50000; band.segments[5].high=54000; frequency_display_segment();
    assert(frequency_display_text(text,sizeof text,0) && !strcmp(text,"S6 50000-54000 kHz"));
    hz=50123456; now+=500; frequency_display_poll(); assert(frequency_display_text(text,sizeof text,1) && text[0]=='S');
    now+=1500; frequency_display_poll(); assert(!frequency_display_text(text,sizeof text,0));
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S6 TX: 50.123.45"));
    segment_override=1; frequency_display_segment();
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S6* 50000-54000 kHz"));
    now+=2000; frequency_display_poll();
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S6* TX: 50.123.45"));
    hz=0; frequency_display_poll();
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S6* CAT: --.---.--"));
    hz=50123456; segment_override=0;
    frequency_display_segment(); frequency_display_clear(); assert(!frequency_display_text(text,sizeof text,0));
    status.selected_band=0; frequency_display_segment(); assert(!frequency_display_text(text,sizeof text,0));
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S- TX: 50.123.45"));
    status.selected_band=BAND_6M; status.current_band_portion=0;
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S- TX: 50.123.45"));
    frequency_display_init(0,0); hz=1800123; frequency_display_poll(); assert(!frequency_display_text(text,sizeof text,0));
    status.current_band_portion=1; segment_override=1; before=updates;
    frequency_display_segment(); assert(updates==before+1);
    assert(frequency_display_text(text,sizeof text,1) && !strcmp(text,"S1* TX: 1.800.12"));
    segment_override=0;
    now=UINT32_MAX-500; frequency_display_init(1,1); frequency_display_poll();
    now+=999; frequency_display_poll(); assert(frequency_display_text(text,sizeof text,0));
    ++now; frequency_display_poll(); assert(!frequency_display_text(text,sizeof text,0));
    puts("Frequency display: exact Hz, stale data, configurable deadlines, repeated tuning, segment range priority, disabled popups and clock wrap passed");
    return 0;
}
