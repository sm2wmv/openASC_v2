/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#include <string.h>
#include "power_filter.h"
#include "measurement.h"

struct_coupler_settings current_coupler;
struct_status status;

/* Power displayed on the panel is always the most recent block average.
 * These maxima are used only to check a noisy reflection ratio. */
typedef struct {
    double ratio, max_fwd, max_ref;
} VswrBlock;

static struct {
    uint8_t pairs, qualified, history, confirmed;
    double sum_fwd, sum_ref;
    double previous_ratio, latest_ratio;
    VswrBlock block, latest, previous;
} filter;

void power_filter_reset(void)
{
    memset(&filter,0,sizeof filter);
    status.peak_fwd_power=status.curr_fwd_power=status.curr_ref_power=status.curr_vswr=0;
}

void input_reported(void)
{
    /* A confirmed mismatch survives backpressure until its first packet. */
    filter.confirmed=0;
}

static double smaller(double a, double b) { return a<b ? a : b; }
static double larger(double a, double b) { return a>b ? a : b; }

static double median(double a, double b, double c)
{
    if(a>b) { double tmp=a; a=b; b=tmp; }
    return c<a ? a : c>b ? b : c;
}

/* Allow 5% spread in the power ratios before checking the envelope. */
static uint8_t differs(double a, double b)
{
    return larger(a,b)>smaller(a,b)*1.05;
}

/* The slower, multiplexed ADS1115 needs three different spacings before
 * the first report. V1 can start with the lower of two block ratios. */
#if defined(DEVICE_TYPE_POWERMETER_PICKUP_V2)
#define VSWR_START_BLOCKS 3u
#else
#define VSWR_START_BLOCKS 2u
#endif
static void confirm_vswr(void)
{
    VswrBlock *now=&filter.block, *last=&filter.latest, *older=&filter.previous;
    if(filter.history>=VSWR_START_BLOCKS-1u) {
        double ratio=smaller(now->ratio,last->ratio);
        double fwd=larger(now->max_fwd,last->max_fwd);
        double ref=larger(now->max_ref,last->max_ref);
        double vswr;
        if(filter.history==2) {
            ratio=median(now->ratio,last->ratio,older->ratio);
            fwd=larger(fwd,older->max_fwd);
            ref=larger(ref,older->max_ref);
        }
        /* During a sampling beat FWD can repeatedly land near a trough
         * while REF lands near a peak. If the blocks disagree, require
         * the strongest readings from this same interval to support the
         * estimate. This check can only reduce the reported ratio. */
        if(ratio*fwd>ref && (differs(now->ratio,ratio) || differs(last->ratio,ratio) ||
           (filter.history==2 && differs(older->ratio,ratio))))
            ratio=ref/fwd;
        vswr=meter_vswr(1,ratio);
        if(!filter.confirmed || vswr>status.curr_vswr) status.curr_vswr=vswr;
        filter.confirmed=1;
    }
    *older=*last;
    *last=*now;
    if(filter.history<2) ++filter.history;
}

static void clear_block(void)
{
    filter.pairs=filter.qualified=0;
    filter.sum_fwd=filter.sum_ref=0;
    memset(&filter.block,0,sizeof filter.block);
}

InputResult power_filter_pair(double before, double reflected, double after, double fraction)
{
    double fwd=before+(after-before)*fraction;
    double low=smaller(before,after), high=larger(before,after);
    /* A block straddling key-down can have REF entirely in silence.
     * Start at the first above-floor FWD. Once sampling RF, do not
     * restart the block on every dip in a modulated envelope. */
    if(!filter.history && filter.block.max_fwd<VSWR_MIN_FORWARD_W &&
       before<VSWR_MIN_FORWARD_W && after>=VSWR_MIN_FORWARD_W) {
        clear_block();
        return INPUT_RISING;
    }
    filter.sum_fwd+=fwd;
    filter.sum_ref+=reflected;
    filter.block.max_fwd=larger(filter.block.max_fwd,high);
    filter.block.max_ref=larger(filter.block.max_ref,reflected);
    if(low>0 && low>=VSWR_MIN_FORWARD_W && high-low<=low*(VSWR_MAX_CHANGE_PERCENT/100.0)) {
        double ratio=reflected/fwd;
        if(++filter.qualified>=3) {
            double value=median(filter.previous_ratio,filter.latest_ratio,ratio);
            filter.block.ratio=larger(filter.block.ratio,value);
        }
        filter.previous_ratio=filter.latest_ratio;
        filter.latest_ratio=ratio;
    }
    if(++filter.pairs<POWER_PAIRS_PER_BLOCK) return INPUT_MORE;
    status.curr_fwd_power=filter.sum_fwd/POWER_PAIRS_PER_BLOCK;
    status.curr_ref_power=filter.sum_ref/POWER_PAIRS_PER_BLOCK;
    if(status.curr_fwd_power>0 && status.curr_fwd_power>=VSWR_MIN_FORWARD_W) {
        /* Fast modulation may never produce three stable pairs. In that
         * case compare powers integrated over the same short interval. */
        if(filter.qualified<3) filter.block.ratio=filter.sum_ref/filter.sum_fwd;
        confirm_vswr();
    } else {
        filter.history=filter.confirmed=0;
    }
    clear_block();
    if(!filter.confirmed) status.curr_vswr=0;
    return filter.history && !filter.confirmed ? INPUT_UNCONFIRMED : INPUT_READY;
}
