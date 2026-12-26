/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#ifndef OPENASC_POWER_CALIBRATION_H
#define OPENASC_POWER_CALIBRATION_H
#include <math.h>
#include "calibration_log.h"
#include "power_filter.h"

/* Include the board's input.h first to select its fitted constants. */
static inline uint8_t meter_calibration_valid(uint8_t band)
{
    return band<6 && current_coupler.fwd_scale_value[band]>0 &&
                     current_coupler.ref_scale_value[band]>0;
}

/* Keep the existing fitted voltage scale. Interpolate only after converting
 * the log detector readings to linear watts with each channel's calibration. */
static inline double meter_dbm(uint8_t forward, uint16_t code)
{
    uint8_t band=status.curr_band;
    double mv=METER_MV_PER_COUNT*code;
    if(forward)
        return (mv-PICKUP_FWD_0DBM_CONST_VOLTAGE)/current_coupler.fwd_scale_value[band]
               -current_coupler.fwd_scale_constant[band];
    return (mv-PICKUP_REF_0DBM_CONST_VOLTAGE)/current_coupler.ref_scale_value[band]
           -current_coupler.ref_scale_constant[band];
}

static inline double meter_watts(uint8_t forward, uint16_t code)
{
    double watts=pow(10,meter_dbm(forward,code)/10)/1000;
    return watts*(forward ? PICKUP_FWD_SCALE_FACTOR : PICKUP_REF_SCALE_FACTOR);
}

#ifdef CAL_MODE
static inline void input_log(void)
{
    double f=meter_dbm(1,status.curr_fwd_ad_value);
    double r=meter_dbm(0,status.curr_ref_ad_value);
    printf("FWD VOLT: %.1fmV\n",METER_MV_PER_COUNT*status.curr_fwd_ad_value);
    printf("REF VOLT: %.1fmV\n",METER_MV_PER_COUNT*status.curr_ref_ad_value);
    printf("FWD dBm: %.2fdBm\n",f);
    printf("REF dBm: %.2fdBm\n",r);
    printf("FWD dBm(2): %.2fdBm\n",f-50);
    printf("REF dBm(2): %.2fdBm\n",r-50);
    printf("FREQ: %ukHz\n",status.curr_freq);
    printf("BAND: %i\n",status.curr_band);
    printf("FWD PWR: %.1f\n",status.curr_fwd_power);
    printf("REF PWR: %.1f\n",status.curr_ref_power);
    printf("VSWR: %.2f\n",status.curr_vswr);
}
#endif
#endif
