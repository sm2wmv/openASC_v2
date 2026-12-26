/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2012 Mikael Larsmark, SM2WMV */
#include "ads1115.h"
#include "../../front_panel/twi_master.h"
uint8_t ads1115_start(uint8_t channel)
{
    uint8_t bytes[3]={1,0xc3,0xe3}; /* Single-ended, +/-4.096 V, single shot, 860 SPS. */
    if(channel>1) return 0;
    bytes[1]|=channel<<4;
    return twi_transfer(ADS1115_ADDR,0,0,bytes,3,0,0)==TWI_OK;
}
AdsResult ads1115_read(uint8_t channel,uint16_t *value)
{
    uint8_t reg=1, bytes[2];
    if(channel>1 || !value) return ADS1115_ERROR;
    if(twi_transfer(ADS1115_ADDR,&reg,1,0,0,bytes,2)!=TWI_OK ||
       (bytes[0]&0x7f)!=(0x43|(channel<<4)) || bytes[1]!=0xe3) return ADS1115_ERROR;
    if(!(bytes[0]&0x80)) return ADS1115_BUSY;
    reg=0;
    if(twi_transfer(ADS1115_ADDR,&reg,1,0,0,bytes,2)!=TWI_OK) return ADS1115_ERROR;
    *value=bytes[0]&0x80 ? 0 : ((uint16_t)bytes[0]<<8)|bytes[1];
    return ADS1115_READY;
}
