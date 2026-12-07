/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ROTATOR_HEADING_MATH_H
#define ROTATOR_HEADING_MATH_H
#include <stdint.h>
#include <limits.h>

static inline int16_t heading_clamp(int32_t value)
{
    return value > INT16_MAX ? INT16_MAX : value < INT16_MIN ? INT16_MIN : (int16_t)value;
}
/* Preserve the existing integer calibration and EEPROM format. */
static inline void heading_coefficients(int16_t ccw, int16_t cw,
                                       int16_t ccw_deg, int16_t cw_deg,
                                       int16_t *scale, int16_t *offset)
{
    int32_t span=(int32_t)cw-ccw, degrees=(int32_t)cw_deg-ccw_deg, s, o;
    *scale=0; *offset=0;
    if (span<=0 || degrees<=0) return;
    s=span/degrees;
    if (s<=0 || s>INT16_MAX) return;
    o=(int32_t)cw/s-cw_deg;
    if (o<INT16_MIN || o>INT16_MAX) return;
    *scale=(int16_t)s; *offset=(int16_t)o;
}
static inline int16_t heading_to_degrees(int16_t adc, int16_t scale, int16_t offset)
{
    return scale>0 ? heading_clamp((int32_t)adc/scale-offset) : 0;
}
static inline int16_t heading_to_adc(int16_t deg, int16_t scale, int16_t offset)
{
    return scale>0 ? heading_clamp(((int32_t)deg+offset)*scale) : 0;
}
#endif
