/*! \file front_panel/band_ctrl.h 
 *  \ingroup front_panel_group 
 *  \brief Band control functions
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2010-01-25
 *  \code #include "front_panel/band_ctrl.h" \endcode
 */
//    Copyright (C) 2008  Mikael Larsmark, SM2WMV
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

#ifndef _BAND_CTRL_H_
#define _BAND_CTRL_H_

#include "main.h"
#include "../global.h"

/* Only the selected band's routes live in RAM. Frequencies are in kHz. */
typedef struct {
    uint16_t low, high;
    uint8_t length;
    uint8_t outputs[BAND_OUTPUT_STR_SIZE];
} struct_band_segment;
typedef struct {
    uint16_t struct_size, band_lock_conf;
    uint8_t segment_count;
    struct_band_segment segments[BAND_SEGMENT_MAX];
} struct_band;
typedef struct { uint16_t low, high; } struct_band_limits;
extern struct_band_limits band_limits[BAND_MAX];
unsigned char band_ctrl_segment_count(void);
unsigned char band_ctrl_frequency_segment(unsigned char band,unsigned int frequency);
unsigned int band_ctrl_low_limit(unsigned char band);
unsigned int band_ctrl_high_limit(unsigned char band);
unsigned char band_ctrl_check_address_in_use(unsigned char address);
/* Startup only, before a band is selected. Reuses the current band buffer. */
void band_ctrl_load_band_limits(void);
void band_ctrl_load_band(unsigned char band);
void band_ctrl_deactivate_all(void);
unsigned int band_ctrl_get_lock_conf(void);
void band_ctrl_change_band_portion(unsigned char portion);
void band_ctrl_step_segment(unsigned char next);
void band_ctrl_select_segment(unsigned char portion,unsigned char override_cat);
unsigned char band_ctrl_segment_overridden(void);
void band_ctrl_clear_segment_override(void);
unsigned char band_ctrl_segment_tune_enabled(void);
void band_ctrl_change_band(unsigned char band);
void band_ctrl_sync_radio(void);
void band_ctrl_reset_radio_tracking(void);
struct_band *band_ctrl_get_band_ptr(void);
#endif
