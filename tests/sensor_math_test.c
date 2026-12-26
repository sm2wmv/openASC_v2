#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "powermeter/sensor_unit/input.h"
#define MILLIVOLTS 2.5
#include "powermeter/measurement.h"
#include "misc/parse_number.h"
int main(void)
{
    unsigned i;
    /* The REF sample lies a third of the way through the FWD ramp.
     * The last timestamp wraps past 65535. */
    AdcTriplet t={{100,100,101},{63000,64800,2864}};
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
    status.curr_band=255;
    assert(input_triplet(&t)==INPUT_INVALID && status.curr_fwd_power==0);
    for(i=0;i<6;++i) {
        current_coupler.fwd_scale_value[i]=MILLIVOLTS;
        current_coupler.ref_scale_value[i]=MILLIVOLTS;
        current_coupler.fwd_scale_constant[i]=(100*MILLIVOLTS-PICKUP_FWD_0DBM_CONST_VOLTAGE)/MILLIVOLTS-10*log10(50000.0);
        current_coupler.ref_scale_constant[i]=(100*MILLIVOLTS-PICKUP_REF_0DBM_CONST_VOLTAGE)/MILLIVOLTS-10*log10(2000.0);
    }
    status.curr_band=0;
    for(i=0;i<7;++i) assert(input_triplet(&t)==(i==3 ? INPUT_UNCONFIRMED : INPUT_MORE));
    assert(input_triplet(&t)==INPUT_READY);
    double fwd=50*(1+(pow(10,0.1)-1)/3)*PICKUP_FWD_SCALE_FACTOR;
    assert(fabs(status.curr_fwd_power-fwd)<0.0001);
    assert(fabs(status.curr_ref_power-2*PICKUP_REF_SCALE_FACTOR)<0.0001);
    assert(fabs(status.curr_vswr-meter_vswr(fwd,2*PICKUP_REF_SCALE_FACTOR))<0.0001);
    status.curr_band=1;
    assert(input_triplet(&t)==INPUT_MORE && status.curr_fwd_power==0 && status.curr_vswr==0);
    t.tick[1]=t.tick[0]; assert(input_triplet(&t)==INPUT_INVALID);
    t.tick[1]=64800; t.tick[2]=13000; assert(input_triplet(&t)==INPUT_INVALID);
    t.tick[2]=2864; t.code[1]=1024; assert(input_triplet(&t)==INPUT_INVALID);
    t.code[1]=100;
    current_coupler.fwd_scale_value[1]=0;
    assert(input_triplet(&t)==INPUT_INVALID && status.curr_fwd_power==0);
    puts("Sensor v1: timed interpolation, wrap, band reset, calibration guards, SWR and frequency bounds passed");
    return 0;
}
