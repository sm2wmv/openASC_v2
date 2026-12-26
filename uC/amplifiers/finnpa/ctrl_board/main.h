/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2011 Mikael Larsmark, SM2WMV.
 */
#ifndef FINNPA_MAIN_H
#define FINNPA_MAIN_H
#include <stdint.h>
#include "../../../wmv_bus/bus.h"
#include "../../../wmv_bus/bus_commands.h"
#define FIRMWARE_REV "0.2"
#define MODE_LOCAL 1u
#define MODE_REMOTE 0u
#define BAND_SEGMENT_LOW 0u
#define BAND_SEGMENT_MID 1u
#define BAND_SEGMENT_HIGH 2u
#define BUS_ADDR 0x0du
#define OPERATE_STBY_OPERATE_LIMIT 2000u
#define OPERATE_MAINS_LIMIT 10000u
#define BAND_RELAY_SETTLE_MS 5u
#define TUNE_SEQUENCE_TUNE_DONE 0u
#define TUNE_SEQUENCE_LOAD_DONE 1u
#define TUNE_SEQUENCE_RELAY_DONE 3u
#define FINNPA_INVALID_BAND 255u
typedef struct {
    uint8_t mode,curr_band,curr_segment,curr_ant_comb,parent_addr;
    uint8_t amp_flags,amp_op_status,tune_sequence_flags;
} main_struct_status;
extern main_struct_status main_status;
void controller_init(void);
#ifdef OPENASC_FINNPA_HOLD
uint8_t finnpa_maintenance_idle(void);
#endif
#ifdef WMV_UPDATE_PROTOTYPE
void finnpa_hold_begin(void);
uint8_t finnpa_hold_ready(void);
uint8_t finnpa_hold_end(void);
#endif
void controller_poll(uint16_t elapsed,uint8_t motor_due);
void bus_parse_message(const BUS_MESSAGE *message);
uint8_t main_get_band_index(uint8_t band);
#endif
