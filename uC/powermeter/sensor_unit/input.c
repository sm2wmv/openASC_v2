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
#include "../../global.h"
#include "../calibration.h"

static uint8_t sample_band;
void input_reset(void)
{
    sample_band=status.curr_band;
    power_filter_reset();
}

InputResult input_triplet(const AdcTriplet *samples)
{
    uint16_t left=samples->tick[1]-samples->tick[0];
    uint16_t right=samples->tick[2]-samples->tick[1];
    if(sample_band!=status.curr_band) input_reset();
    /* A conversion takes 13 ADC clocks. Reject missing or very late
     * neighbors, including bad timestamps across a timer wrap. */
    if(!meter_calibration_valid(status.curr_band) ||
       left<13u*128u || right<13u*128u || left>F_CPU/2000UL || right>F_CPU/2000UL ||
       samples->code[0]>1023 || samples->code[1]>1023 || samples->code[2]>1023) {
        input_reset();
        return INPUT_INVALID;
    }
    status.curr_fwd_ad_value=samples->code[2];
    status.curr_ref_ad_value=samples->code[1];
    double before=meter_watts(1,samples->code[0]);
    double reflected=meter_watts(0,samples->code[1]);
    double after=samples->code[2]==samples->code[0] ? before : meter_watts(1,samples->code[2]);
    input_capture_forward(before>after ? before : after);
    return power_filter_pair(before,reflected,after,(double)left/(left+right));
}

#ifdef CAL_MODE
void input_log_diagnostics(void) { input_log(); }
#endif
