#include "front_panel/powermeter.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
static uint32_t now;
uint32_t event_queue_time(void) { return now; }
static unsigned repaints;
void display_handler_new_view_powermeter(void) { ++repaints; }
static void bar_averages(void)
{
    uint16_t fwd[80],ref[80];
    unsigned window,i,j;
    for(i=0;i<80;++i) {
        /* Includes a full maximum window, its decay, zero and mixed power. */
        fwd[i]=i<16 ? 65535 : i<32 ? 0 : (uint16_t)(i*1103u);
        ref[i]=i<16 ? 65535 : i<32 ? 0 : (uint16_t)(i*537u);
    }
    for(window=1;window<=16;++window) {
        powermeter_init(100,50); powermeter_set_bar_samples((unsigned char)window);
        for(i=0;i<80;++i) {
            unsigned count=i+1<window ? i+1 : window;
            uint64_t fwd_total=0,ref_total=0,expected_fwd,expected_ref;
            now+=i%5+1;
            powermeter_update_values(fwd[i],ref[i],123,PICKUP_TYPE_15000W);
            /* Independent batch sum of the actual last N samples, no ring. */
            for(j=i+1-count;j<=i;++j) { fwd_total+=fwd[j]; ref_total+=ref[j]; }
            expected_fwd=fwd_total*100/(15000u*count);
            expected_ref=ref_total*300/(15000u*count);
            assert(powermeter_get_bar_percent(0)==(expected_fwd>100 ? 100 : expected_fwd));
            assert(powermeter_get_bar_percent(1)==(expected_ref>100 ? 100 : expected_ref));
            assert(powermeter_get_fwd_power()==fwd[i] && powermeter_get_ref_power()==ref[i]);
        }
    }
    now=100; powermeter_init(100,50); powermeter_set_bar_samples(4);
    for(i=0;i<3;++i) powermeter_update_values(0,0,100,PICKUP_TYPE_1000W);
    powermeter_update_values(400,100,300,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==10 && powermeter_get_bar_percent(1)==7);
    /* A short spike still reaches protection and both independent peak holds. */
    assert(powermeter_get_fwd_power()==400 && powermeter_get_ref_power()==100 && powermeter_get_vswr()==300);
    assert(powermeter_get_text_power(0)==400 && powermeter_get_text_power(1)==100);
    assert(powermeter_get_peak_percent(0)==40 && powermeter_get_peak_percent(1)==30);
    powermeter_update_values(0,0,100,PICKUP_TYPE_1000W);
    for(i=0;i<100;++i) { /* More redraws/time do not invent samples. */
        ++now; assert(powermeter_get_bar_percent(0)==10 && powermeter_get_bar_percent(1)==7);
        assert(powermeter_get_text_power(0)==400 && powermeter_get_peak_percent(0)==40);
    }
    powermeter_set_bar_samples(2);
    powermeter_update_values(400,40,100,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==40); /* No zero-padding on startup. */
    powermeter_update_values(200,20,100,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==30 && powermeter_get_bar_percent(1)==9);
    powermeter_update_values(0,0,100,PICKUP_TYPE_150W);
    assert(!powermeter_get_bar_percent(0) && !powermeter_get_peak_percent(0));
    powermeter_update_values(0,1,100,PICKUP_TYPE_150W);
    assert(powermeter_get_bar_percent(1)==1); /* Fractional watts survive until pixel scaling. */
    powermeter_reset_values(); assert(!powermeter_get_bar_percent(1));
    powermeter_update_values(100,10,100,PICKUP_TYPE_1000W);
    powermeter_update_values(300,30,100,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==20); /* Source reset preserves selected window. */
    powermeter_set_active(1); assert(!powermeter_get_bar_percent(0));
    powermeter_update_values(600,60,100,PICKUP_TYPE_1000W);
    powermeter_set_active(1); assert(powermeter_get_bar_percent(0)==60);
    powermeter_update_values(200,20,100,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==40);
    for(i=0;i<3;++i) {
        powermeter_set_bar_samples(i==0 ? 0 : i==1 ? 17 : 255);
        powermeter_update_values(600,60,100,PICKUP_TYPE_1000W);
        powermeter_update_values(200,20,100,PICKUP_TYPE_1000W);
        assert(powermeter_get_bar_percent(0)==20 && powermeter_get_bar_percent(1)==6);
    }
    powermeter_init(100,50);
    powermeter_update_values(600,60,100,PICKUP_TYPE_1000W);
    powermeter_update_values(200,20,100,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==20); /* Default remains one live sample. */
}
static void interval_peak(void)
{
    uint8_t data[10]={PICKUP_TYPE_2000W,0,100,0,5,0,125,5,170,0};
    MeterReport report;
    assert(!meter_decode_report(data,6,&report) && !meter_decode_report(data,8,&report));
    assert(!meter_decode_report(data,10,&report));
    assert(meter_decode_report(data,7,&report) && report.peak==100);
    assert(meter_decode_report(data,9,&report) && report.peak==1450);
    now=100; powermeter_init(100,50); powermeter_set_peak_hold(5,10);
    powermeter_set_bar_samples(2); powermeter_update_report(&report);
    assert(powermeter_get_fwd_power()==100 && powermeter_get_bar_percent(0)==5);
    assert(powermeter_get_text_power(0)==1450 && powermeter_get_peak_percent(0)==72);
    assert(powermeter_get_ref_power()==5 && powermeter_get_vswr()==125);
    now=200; powermeter_update_values(300,4,110,PICKUP_TYPE_2000W);
    assert(powermeter_get_bar_percent(0)==10 && powermeter_get_text_power(0)==1450);
    now=600; assert(powermeter_get_text_power(0)==300 && powermeter_get_peak_percent(0)==72);
    now=1100; assert(powermeter_get_peak_percent(0)==15);
    powermeter_set_peak_hold(0,0); powermeter_update_report(&report);
    assert(powermeter_get_text_power(0)==100 && !powermeter_get_peak_percent(0));
    data[7]=data[8]=0;
    assert(meter_decode_report(data,9,&report) && report.peak==100);
}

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
static void custom_scales(void)
{
    powermeter_init(100,50); powermeter_set_full_scale(3000);
    powermeter_set_bar_samples(2); now=100;
    powermeter_update_values(3000,1000,250,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==100 && powermeter_get_bar_percent(1)==100);
    ++now; powermeter_update_values(1500,100,120,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==75 && powermeter_get_bar_percent(1)==55);
    assert(powermeter_get_peak_percent(0)==100 && powermeter_get_text_power(0)==3000);
    assert(powermeter_get_fwd_power()==1500 && powermeter_get_ref_power()==100 && powermeter_get_vswr()==120);
    powermeter_set_full_scale(10000);
    assert(!powermeter_get_bar_percent(0) && !powermeter_get_text_power(0));
    powermeter_update_values(5000,1000,180,PICKUP_TYPE_150W);
    assert(powermeter_get_bar_percent(0)==50 && powermeter_get_bar_percent(1)==30);
    assert(powermeter_get_peak_percent(0)==50);
    powermeter_set_active(1); assert(!powermeter_get_bar_percent(0));
    powermeter_update_values(5000,1000,180,255); /* Custom scale also handles an unknown pickup range. */
    assert(powermeter_get_bar_percent(0)==50);
    powermeter_set_full_scale(65535); powermeter_set_bar_samples(16);
    for(now=0;now<16;++now) powermeter_update_values(65535,65535,65535,0);
    assert(powermeter_get_bar_percent(0)==100 && powermeter_get_bar_percent(1)==100);
    powermeter_set_full_scale(1); powermeter_update_values(65535,65535,65535,0);
    assert(powermeter_get_bar_percent(0)==100 && powermeter_get_peak_percent(1)==100);
    powermeter_set_full_scale(0); powermeter_update_values(500,100,140,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==50 && powermeter_get_bar_percent(1)==30);
    powermeter_update_values(100,10,140,255); assert(!powermeter_get_bar_percent(0));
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
    interval_peak();
    bar_averages();
    custom_scales();
    puts("Power meter: 1–16-sample rolling averages, startup/overflow/wrap, raw peaks/protection, independent holds, expiry without new samples, zero/max hold, clock wrap, source/PTT resets and all pickup ranges passed");
    return 0;
}
