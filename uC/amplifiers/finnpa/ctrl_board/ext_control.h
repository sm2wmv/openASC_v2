/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FINNPA_EXT_CONTROL_H
#define FINNPA_EXT_CONTROL_H
#include <stdint.h>
#include "../../../global.h"
#define EXT_CONTROL_MODE_SW_BIT 0
#define EXT_CONTROL_DISPLAY_UP_BIT 1
#define EXT_CONTROL_DISPLAY_DOWN_BIT 2
#define EXT_CONTROL_TUNE_UP_BIT 3
#define EXT_CONTROL_TUNE_DOWN_BIT 4
#define EXT_CONTROL_LOAD_UP_BIT 5
#define EXT_CONTROL_LOAD_DOWN_BIT 6
#define EXT_CONTROL_SAVE_BIT 7
#define EXT_CONTROL_RECALL_BIT 8
#define EXT_CONTROL_SEGMENT_HIGH_BIT 9
#define EXT_CONTROL_SEGMENT_LOW_BIT 10
#define EXT_CONTROL_BAND_CHANGE_BIT 11
#define INTERVAL_PRE_TIME_GRID 20u
#define INTERVAL_POST_TIME_TXRX 10u
void ext_control_init(void);
uint8_t ext_control_get_current_band_pos(void);
/* Sample every 5 ms; require two matching samples per input. */
uint16_t ext_control_poll_inputs(void);
uint16_t ext_control_get_curr_state(void);
uint8_t ext_control_set_mains_on(void);
uint8_t ext_control_set_mains_off(void);
uint8_t ext_control_set_hv_on(void);
uint8_t ext_control_set_hv_off(void);
uint8_t ext_control_activate_band_relay(uint8_t band);
uint8_t ext_control_get_active_band(void);
uint8_t ext_control_remote_ptt_pressed(void);
void ext_control_ptt_service(uint8_t requested,uint16_t now);
uint8_t ext_control_get_ptt_input_state(void);
uint8_t ext_control_get_ptt_status(void);
uint8_t ext_control_switching_blocked(void);
#ifdef OPENASC_FINNPA_HOLD
uint8_t ext_control_maintenance_idle(void);
#endif
void ext_control_out_of_bounds_active(void);
void ext_control_out_of_bounds_deactive(void);
#endif
