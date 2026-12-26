/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#ifndef OPENASC_POWER_FILTER_H
#define OPENASC_POWER_FILTER_H
#include <stdint.h>

/* In calibrated watts, independent of the telemetry wake-up threshold. */
#ifndef VSWR_MIN_FORWARD_W
#define VSWR_MIN_FORWARD_W 10
#endif
#ifndef VSWR_MAX_CHANGE_PERCENT
#define VSWR_MAX_CHANGE_PERCENT 25
#endif
#define POWER_PAIRS_PER_BLOCK 4

//! Struct which contains information of the pickup type
typedef struct {
	unsigned char pickup_type;
	//! The value which the read RMS voltage should be multiplied with
	double fwd_scale_value[6]; //All HF bands
	double fwd_scale_constant[6];
	double ref_scale_value[6]; //All HF bands
	double ref_scale_constant[6];
} struct_coupler_settings;

typedef struct {
	//! Current A/D value for the forward power
	unsigned int curr_fwd_ad_value;
	//! Current A/D value for the ref power
	unsigned int curr_ref_ad_value;
	//! Current forward power (in Watts)
	double curr_fwd_power;
	//! Highest calibrated FWD conversion since the last queued report (W)
	double peak_fwd_power;
	//! Current reflected power (in Watts)
	double curr_ref_power;
	//! Current VSWR
	double curr_vswr;
	//! Current band
	unsigned char curr_band;
	//! Current freq
	unsigned int curr_freq;
} struct_status;

extern struct_coupler_settings current_coupler;
extern struct_status status;

typedef enum { INPUT_MORE, INPUT_RISING, INPUT_READY, INPUT_UNCONFIRMED, INPUT_INVALID } InputResult;
void power_filter_reset(void);
void input_reported(void);
/* Count each physical conversion once. V2 reuses one FWD reading on
 * both sides of successive REF samples. */
static inline void input_capture_forward(double watts)
{
    if(watts>status.peak_fwd_power) status.peak_fwd_power=watts;
}
/* Calibrated watts in FWD/REF/FWD order and relative time of the REF reading. */
InputResult power_filter_pair(double before, double reflected, double after, double fraction);
#endif
