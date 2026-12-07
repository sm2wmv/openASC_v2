#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef SENSOR_V2
#include "powermeter/sensor_unit_v2/input.h"
#define MILLIVOLTS 0.0625
#else
#include "powermeter/sensor_unit/input.h"
#define MILLIVOLTS 2.5
#endif
#include "powermeter/measurement.h"
#include "misc/parse_number.h"
int main(void)
{
    unsigned i;
    double peak;
    int32_t number=12;
    assert(!parse_number("-1",0,65535,&number) && number==12);
    assert(!parse_number("65536",0,65535,&number));
    assert(!parse_number("20x",0,65535,&number));
    assert(!parse_number("",0,65535,&number));
    assert(!parse_number("429496729600",0,65535,&number));
    assert(parse_number("65535",0,65535,&number) && number==65535);
    assert(parse_number("-32768",-32768,32767,&number) && number==-32768);
    assert(meter_value(-1)==0 && meter_value(NAN)==0 && meter_value(INFINITY)==65535);
    assert(meter_value(1234.9)==1234 && meter_value(70000)==65535);
    assert(meter_vswr(0,0)==0 && meter_vswr(100,0)==1);
    assert(fabs(meter_vswr(100,25)-3)<0.00001);
    assert(meter_vswr(100,100)==655.35 && meter_vswr(1,2)==655.35);
    assert(meter_capture_frequency((uint16_t[]){0,0,0})==0);
    assert(meter_capture_frequency((uint16_t[]){270,269,271})==13981);
    assert(meter_capture_frequency((uint16_t[]){270,270,280})==0);
    assert(meter_capture_frequency((uint16_t[]){1,1,1})==0);
    memset(&current_coupler,0,sizeof current_coupler);
    status.curr_band=255; input_calculate_power(); assert(status.curr_fwd_power==0);
    for(i=0;i<6;++i) {
        current_coupler.fwd_scale_value[i]=MILLIVOLTS;
        current_coupler.ref_scale_value[i]=MILLIVOLTS;
        current_coupler.fwd_scale_constant[i]=(100*MILLIVOLTS-PICKUP_FWD_0DBM_CONST_VOLTAGE)/MILLIVOLTS-10*log10(500.0);
        current_coupler.ref_scale_constant[i]=(100*MILLIVOLTS-PICKUP_REF_0DBM_CONST_VOLTAGE)/MILLIVOLTS-10*log10(50.0);
    }
    status.curr_band=0; status.curr_fwd_ad_value=status.curr_ref_ad_value=100;
    input_calculate_power(); peak=status.curr_fwd_power;
    assert(fabs(peak-0.5*PICKUP_FWD_SCALE_FACTOR)<0.0001);
    status.curr_fwd_ad_value=99; status.curr_ref_ad_value=80;
    for(i=0;i<9;++i) { input_calculate_power(); assert(fabs(status.curr_fwd_power-peak)<0.0001); }
    assert(fabs(status.curr_ref_power-0.05*PICKUP_REF_SCALE_FACTOR)<0.0001); /* Paired reflected sample. */
    input_calculate_power(); assert(status.curr_fwd_power<peak);
    status.curr_fwd_ad_value=100; input_calculate_power();
    status.curr_band=1; status.curr_fwd_ad_value=98; input_calculate_power(); assert(status.curr_fwd_power<peak);
    current_coupler.fwd_scale_value[1]=0; input_calculate_power(); assert(status.curr_fwd_power==0);
    puts("sensor math: peak sample pairing, band reset, calibration guards, SWR and frequency bounds passed");
    return 0;
}
