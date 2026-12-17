/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_GENERAL_IO_HOLD_H
#define OPENASC_GENERAL_IO_HOLD_H
#include <avr/eeprom.h>
#include "general_io.h"
#include "handoff.h"

/* Last 16 EEPROM bytes reserved by the General I/O update builds. Normal
 * configuration and assertion storage grow from the opposite end. */
#define GI_RECORD ((uint8_t *)(E2END-15u))
#define GI_MARK 0xb6u
#define GI_START 0x68u
#define GI_DONE 0x39u
#define GI_ADMISSION (GI_RECORD+13)
static inline uint8_t gi_load_hold(wmv_update_scope *id,uint8_t address)
{
    uint8_t r[13];
    eeprom_read_block(r,GI_RECORD,sizeof r);
    if(r[0]!=GI_MARK || r[1]!=OPENASC_GENERAL_IO || r[2]!=address ||
       !r[3] || r[3]==address || r[3]==255 || !r[4] || r[4]==255 ||
       fw_get(r+9)!=fw_crc(r,9)) return 0;
    id->gateway=r[3]; id->target=r[4];
    id->session=fw_get(r+5);
    return id->session!=0;
}
#endif
