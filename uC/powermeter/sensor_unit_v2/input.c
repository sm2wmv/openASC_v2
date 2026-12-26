/*! \file input.c \brief Input functions
 * \author Mikael Larsmark, SM2WMV
 * \date 2009-06-11
 */
//    Copyright (C) 2009  Mikael Larsmark, SM2WMV
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "input.h"
#include "ads1115.h"
#include "../calibration.h"

static struct {
    uint8_t phase, band;
    uint16_t fwd_tick, ref_tick;
    double fwd, ref;
} pair;

void input_reset(void)
{
    pair.phase=0;
    pair.band=status.curr_band;
    power_filter_reset();
}

InputResult input_sample(uint8_t channel, uint16_t code, uint16_t started)
{
    uint8_t band=status.curr_band;
    double watts;
    InputResult result=INPUT_MORE;
    if(pair.band!=band) input_reset();
    if(!meter_calibration_valid(band) ||
       channel!=(pair.phase==1 ? ADS1115_REF : ADS1115_FWD)) {
        input_reset(); return INPUT_INVALID;
    }
    watts=meter_watts(channel==ADS1115_FWD,code);
    if(channel==ADS1115_REF) {
        status.curr_ref_ad_value=code;
        pair.ref=watts;
        pair.ref_tick=started;
        pair.phase=2;
    } else {
        status.curr_fwd_ad_value=code;
        if(pair.phase==2) {
            /* Modulo subtraction also works across the timer wrap. */
            uint16_t offset=pair.ref_tick-pair.fwd_tick;
            uint16_t span=started-pair.fwd_tick;
            if(!offset || offset>=span) { input_reset(); return INPUT_INVALID; }
            result=power_filter_pair(pair.fwd,pair.ref,watts,(double)offset/span);
        }
        input_capture_forward(watts);
        pair.fwd=watts;
        pair.fwd_tick=started;
        pair.phase=1;
    }
    return result;
}

#ifdef CAL_MODE
void input_log_diagnostics(void) { input_log(); }
#endif
