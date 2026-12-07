#include <assert.h>
#include <stdio.h>
#include "rotator/heading_math.h"
int main(void)
{
    int16_t s,o;
    heading_coefficients(0,0,0,0,&s,&o);
    assert(s==0 && heading_to_degrees(100,s,o)==0);
    heading_coefficients(1,2,0,360,&s,&o); assert(s==0);
    heading_coefficients(200,-200,0,360,&s,&o); assert(s==0);
    heading_coefficients(-16200,16200,0,360,&s,&o);
    assert(s==90 && o==-180);
    assert(heading_to_degrees(-16200,s,o)==0);
    assert(heading_to_degrees(0,s,o)==180);
    assert(heading_to_degrees(16200,s,o)==360);
    assert(heading_to_adc(90,s,o)==-8100);
    heading_coefficients(-30000,30000,-90,450,&s,&o); assert(s==111);
    assert(heading_to_adc(INT16_MAX,100,100)==INT16_MAX);
    assert(heading_to_adc(INT16_MIN,100,-100)==INT16_MIN);
    puts("rotator heading: invalid calibration, overlap, conversion and overflow tests passed");
    return 0;
}
