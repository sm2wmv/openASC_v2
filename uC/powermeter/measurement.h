/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef POWERMETER_MEASUREMENT_H
#define POWERMETER_MEASUREMENT_H
#include <stdint.h>
#include <math.h>
static inline uint16_t meter_value(double value)
{
    if(!(value>0)) return 0; /* Includes NaN. */
    return value>=65535.0 ? 65535u : (uint16_t)value;
}
static inline double meter_vswr(double forward,double reflected)
{
    double ratio, result;
    if(!(forward>0.1)) return 0;
    if(!(reflected>0)) return 1;
    if(reflected>=forward) return 655.35;
    ratio=sqrt(reflected/forward);
    result=(1.0+ratio)/(1.0-ratio);
    return result>655.35 ? 655.35 : result;
}
static inline uint16_t meter_elapsed(uint16_t value,uint16_t elapsed)
{
    return UINT16_MAX-value<elapsed ? UINT16_MAX : value+elapsed;
}
static inline uint16_t meter_capture_frequency(const uint16_t samples[3])
{
    uint8_t i;
    uint32_t frequency;
    if(!samples[0]) return 0;
    for(i=1;i<3;++i) {
        int32_t difference=(int32_t)samples[i]-samples[0];
        if(difference>2 || difference< -2) return 0;
    }
    frequency=3774873UL/samples[0]; /* 14.7456 MHz / period * RF divider 256, in kHz. */
    return frequency>65535 ? 0 : (uint16_t)frequency;
}
#endif
