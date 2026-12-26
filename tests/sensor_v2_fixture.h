/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SENSOR_V2_FIXTURE_H
#define OPENASC_SENSOR_V2_FIXTURE_H
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "powermeter/sensor_unit_v2/input.h"
#include "powermeter/sensor_unit_v2/ads1115.h"

static void configure(void)
{
    unsigned i;
    for(i=0;i<6;i++) {
        current_coupler.fwd_scale_value[i]=PICKUP_SCALE_FWD_VALUE_20M;
        current_coupler.ref_scale_value[i]=PICKUP_SCALE_REF_VALUE_20M;
        current_coupler.fwd_scale_constant[i]=PICKUP_SCALE_FWD_CONSTANT_20M;
        current_coupler.ref_scale_constant[i]=PICKUP_SCALE_REF_CONSTANT_20M;
    }
    current_coupler.pickup_type=3;
    status.curr_band=3;
}

/* Invert the pickup calibration to synthesize ADC codes, including rounding. */
static uint16_t code(uint8_t channel,double watts)
{
    double mv;
    if(!watts) return 0;
    if(channel==ADS1115_FWD)
        mv=PICKUP_FWD_0DBM_CONST_VOLTAGE+PICKUP_SCALE_FWD_VALUE_20M*
            (10*log10(watts*1000/PICKUP_FWD_SCALE_FACTOR)+PICKUP_SCALE_FWD_CONSTANT_20M);
    else
        mv=PICKUP_REF_0DBM_CONST_VOLTAGE+PICKUP_SCALE_REF_VALUE_20M*
            (10*log10(watts*1000/PICKUP_REF_SCALE_FACTOR)+PICKUP_SCALE_REF_CONSTANT_20M);
    assert(mv>=0 && mv<2047);
    return (uint16_t)(mv/0.0625+0.5);
}
#endif
