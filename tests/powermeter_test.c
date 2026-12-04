#include "front_panel/powermeter.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
static uint32_t now;
uint32_t event_queue_time(void) { return now; }
static unsigned repaints;
void display_handler_new_view_powermeter(void) { ++repaints; }
static void peak_holds(void)
{
    unsigned i;
    now=100; powermeter_init(100,50); powermeter_set_peak_hold(5,10);
    powermeter_update_values(800,100,150,PICKUP_TYPE_1000W);
    now=200; powermeter_update_values(200,20,110,PICKUP_TYPE_1000W);
    assert(powermeter_get_fwd_power()==200 && powermeter_get_ref_power()==20 && powermeter_get_vswr()==110);
    assert(powermeter_get_text_power(0)==800 && powermeter_get_text_power(1)==100);
    assert(powermeter_get_peak_percent(0)==80 && powermeter_get_peak_percent(1)==30);
    for(i=201;i<600;++i) { now=i; assert(powermeter_get_text_power(0)==800); }
    now=600; assert(powermeter_get_text_power(0)==200 && powermeter_get_text_power(1)==20);
    assert(powermeter_get_peak_percent(0)==80); /* Text expiry does not affect the peak bar. */
    now=1099; assert(powermeter_get_peak_percent(0)==80);
    now=1100; assert(powermeter_get_peak_percent(0)==20 && powermeter_get_peak_percent(1)==6);
    /* Equal received peaks refresh the deadline; drawing and lower samples do not. */
    now=2000; powermeter_update_values(800,100,150,PICKUP_TYPE_1000W);
    now=2400; powermeter_update_values(800,20,110,PICKUP_TYPE_1000W);
    now=2450; powermeter_update_values(200,20,110,PICKUP_TYPE_1000W);
    now=2500; assert(powermeter_get_text_power(0)==800 && powermeter_get_text_power(1)==20);
    now=2900; assert(powermeter_get_text_power(0)==200 && powermeter_get_peak_percent(0)==80);
    powermeter_set_peak_hold(0,0);
    powermeter_update_values(900,200,200,PICKUP_TYPE_1000W);
    powermeter_update_values(100,10,110,PICKUP_TYPE_1000W);
    assert(powermeter_get_text_power(0)==100 && powermeter_get_text_power(1)==10 && !powermeter_get_peak_percent(0));
    powermeter_set_peak_hold(10,5); now=UINT32_MAX-200u;
    powermeter_update_values(900,200,200,PICKUP_TYPE_1000W);
    ++now; powermeter_update_values(100,10,110,PICKUP_TYPE_1000W);
    now=298; assert(powermeter_get_peak_percent(0)==90);
    now=299; assert(powermeter_get_peak_percent(0)==10 && powermeter_get_text_power(0)==900);
    now=799; assert(powermeter_get_text_power(0)==100);
    powermeter_set_peak_hold(255,255); now=10000;
    powermeter_update_values(1000,100,200,PICKUP_TYPE_1000W);
    ++now; powermeter_update_values(0,0,0,PICKUP_TYPE_1000W);
    now=35499; assert(powermeter_get_text_power(0)==1000);
    now=35500; assert(!powermeter_get_text_power(0) && !powermeter_get_peak_percent(0));
    powermeter_update_values(1000,100,200,PICKUP_TYPE_1000W);
    powermeter_update_values(100,10,110,PICKUP_TYPE_150W);
    assert(powermeter_get_text_power(0)==100); /* Pickup change cannot retain another scale's peak. */
    powermeter_reset_values(); assert(!powermeter_get_text_power(0) && !powermeter_get_peak_percent(0));
    powermeter_update_values(100,10,110,PICKUP_TYPE_150W);
    powermeter_set_active(1); assert(!powermeter_get_text_power(0));
}
int main(void)
{
    const unsigned ranges[]={150,1000,1500,2000,3000,5000,10000,15000};
    unsigned type;
    powermeter_init(100,50); assert(!powermeter_is_active());
    assert(powermeter_get_text_update_rate()==100 && powermeter_get_bargraph_update_rate()==50);
    powermeter_set_active(1); powermeter_set_active(1); assert(repaints==1);
    for(type=0;type<8;++type) {
        powermeter_update_values(65535,65535,65535,(unsigned char)type);
        assert(powermeter_get_fwd_power()==65535 && powermeter_get_ref_power()==65535 && powermeter_get_vswr()==65535);
        assert(powermeter_bar_percent(ranges[type],0)==100);
        assert(powermeter_bar_percent(ranges[type]/2,0)==50);
        assert(powermeter_bar_percent(65535,0)==100 && powermeter_bar_percent(65535,1)==100);
        assert(powermeter_bar_percent(ranges[type]/3,1)>=99);
    }
    powermeter_update_values(0,0,0,255); assert(!powermeter_bar_percent(1000,0));
    powermeter_set_active(0); assert(!powermeter_is_active() && repaints==2);
    peak_holds();
    puts("Power meter: live/protection values, independent peak holds, equal peaks, expiry without new samples, zero/max hold, clock wrap, source/PTT resets and all pickup ranges passed");
    return 0;
}
