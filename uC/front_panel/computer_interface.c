/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Legacy setup protocol, with bounded foreground decoding and complete replies.
 */
#include <string.h>
#include "computer_interface.h"
#include "configuration.h"
#include "setup_stream.h"
#include "usart.h"
#include "ds1307.h"
#include "main.h"
#include "version.h"
#include "../event_queue.h"
#include "../config_readback.h"
#include "eeprom.h"
#ifdef OPENASC_GATEWAY
#include "gateway_port.h"
#include "bus_scan.h"
typedef char scan_fits_reply[(SCAN_REPLY<=CONFIG_READ_REPLY_MAX) ? 1 : -1];
#endif
#ifdef OPENASC_UPDATES
#include "../bootloader/wake.h"
#include "shutdown.h"
#include "radio_interface.h"
#include "sequencer.h"
static uint8_t upgrade[FW_REQUEST],upgrade_pending;
static uint8_t wake_pending;
static fw_wake wake;
/* Implemented in main.c so the foreground protocol is also host-testable. */
extern void main_boot_handoff(const uint8_t *hello);
extern uint8_t main_boot_installed(void);
#endif
typedef char version_fits_reply[(sizeof VERSION<=16) ? 1 : -1];
static setup_stream decoder;
static uint8_t active, reset_pending;
static void reply(uint8_t command,uint8_t length,const uint8_t *data)
{
    uint8_t frame[CONFIG_READ_FRAME_MAX]={0xfe,0xfe,0,0}, i;
    frame[2]=command; frame[3]=length;
    for(i=0;i<length;++i) frame[4+i]=data[i];
    frame[4+length]=0xfd;
    (void)usart1_write(frame,length+5u); /* Space is reserved before decoding. */
}
void computer_interface_init(void)
{
    memset(&decoder,0,sizeof decoder); reset_pending=0; configuration_reset();
#ifdef OPENASC_UPDATES
    if(active && upgrade_pending) reset_pending=1;
#endif
    /* Activation is selected before settings are loaded; retain that choice. */
    if(active) usart_set_cat_mode(0,0);
}
void computer_interface_activate_setup(void) { active=1; }
void computer_interface_deactivate_setup(void) { active=0; }
unsigned char computer_interface_is_active(void) { return active; }
void computer_interface_send_data(void)
{
#ifdef OPENASC_UPDATES
    if(active && wake_pending && !reset_pending && usart1_tx_free()>=10) {
        reply(FW_WAKE_COMMAND,5,(const uint8_t *)FW_WAKE_DATA);
        wake_pending=0;
    }
#endif
    if(reset_pending==1 && usart1_tx_idle()) {
        reset_pending=2; /* Controlled restart may wait for PTT release. */
        forceHardReset();
    }
}
#ifdef OPENASC_UPDATES
void computer_interface_poll_dtr(unsigned char level)
{
    if(!fw_wake_poll(&wake,level,event_queue_time()) || reset_pending ||
       upgrade_pending || radio_get_ptt_status() || sequencer_inputs_held()) return;
#ifdef OPENASC_GATEWAY
    if(!active && gateway_locked()) return;
#endif
    wake_pending=1;
    if(!active) setup_request();
}
static void request_upgrade(void)
{
    uint8_t response[FW_REPLY],error;
    if(!fw_hello(decoder.data,decoder.length)) {
        if(active) reply(0xfb,0,0);
        return;
    }
#ifdef OPENASC_GATEWAY
    /* A cold setup with bad settings has no live gateway state. Do not
     * let it program either local board over a persisted station hold. */
    if(gateway_locked() || gateway_record_pending()) error=FW_BUSY;
    else
#endif
    if(!main_boot_installed()) error=FW_UNAVAILABLE;
    else if(radio_get_ptt_status() || sequencer_inputs_held()) error=FW_BUSY;
    else {
        memcpy(upgrade,decoder.data,FW_REQUEST); upgrade_pending=1;
        /* The first positive response comes from the requested loader itself,
         * after the normal no-band, PTT and shutdown checks have completed. */
        if(active) reset_pending=1;
        else setup_request();
        return;
    }
    fw_reply(response,decoder.data,decoder.length,error);
    reply(FW_COMMAND,FW_REPLY,response);
}
void computer_interface_prepare_reset(void)
{
    if(upgrade_pending) main_boot_handoff(upgrade);
}
/* When CAT is disabled the otherwise idle USB port may request live setup.
 * No settings or legacy commands are accepted outside configuration mode. */
void computer_interface_poll_upgrade(void)
{
    uint8_t count=64,byte,result;
    if(active || upgrade_pending || usart1_tx_free()<FW_REPLY+5) return;
    while(count-- && (result=usart_receive(&byte))!=0) {
        if(result==2) { memset(&decoder,0,sizeof decoder); return; }
        if(setup_stream_byte(&decoder,byte,event_queue_time())==1 && decoder.command==FW_COMMAND) {
            request_upgrade(); return;
        }
    }
}
#endif
static void dispatch(void)
{
    uint8_t ok=0;
#ifdef OPENASC_UPDATES
    if(decoder.command==FW_COMMAND) { request_upgrade(); return; }
#endif
#ifdef OPENASC_GATEWAY
    if(decoder.command==SCAN_COMMAND) {
        uint8_t response[SCAN_REPLY];
        scan_request(decoder.data,decoder.length,response,event_queue_time(),gateway_locked());
        reply(SCAN_COMMAND,SCAN_REPLY,response);
        return;
    }
    if(decoder.command==GW_COMMAND) {
        uint8_t response[GW_REPLY];
        gateway_usb(decoder.data,decoder.length,response);
        reply(GW_COMMAND,GW_REPLY,response);
        return;
    }
    if(gateway_locked() || gateway_record_pending()) { reply(0xfb,0,0); return; }
#endif
    switch(decoder.command) {
    case CONFIG_READ_INFO: case CONFIG_READ_RECORD: {
        uint8_t data[CONFIG_READ_REPLY_MAX],length=0,i;
        uint16_t crc;
        /* Capabilities must also be available on a blank or older EEPROM layout,
         * so the Configurator can verify compatibility before creating a table. */
        if(decoder.command==CONFIG_READ_INFO && !decoder.length) {
            data[0]=CONFIG_READ_VERSION; data[1]=CONFIG_READ_CHUNK;
            data[2]=BAND_MAX; data[3]=12; data[4]=4; data[5]=CONFIG_RECORD_COUNT;
            length=6;
            for(i=1;i<=CONFIG_RECORD_COUNT;++i) {
                uint16_t size=config_read_size(i);
                data[length++]=size>>8; data[length++]=size&255;
            }
        } else if(decoder.command==CONFIG_READ_RECORD && decoder.length==5 &&
            eeprom_read_config_chunk(decoder.data[0],decoder.data[1],
                ((uint16_t)decoder.data[2]<<8)|decoder.data[3],decoder.data[4],data+5)) {
            memcpy(data,decoder.data,5); length=5+decoder.data[4];
        }
        if(!length) break;
        crc=config_read_crc(data,length);
        data[length++]=crc>>8; data[length++]=crc&255;
        reply(decoder.command,length,data); return;
    }
    case 1:
        /* Bare legacy bootloader requests are never sufficient. */
        break;
    case 2:
        if(!decoder.length) { reset_pending=1; ok=1; }
        break;
    case 3:
        if(!decoder.length) { reply(3,sizeof VERSION-1u,(const uint8_t*)VERSION); return; }
        break;
    case 4:
        if(!decoder.length) { reply(4,0,0); return; }
        break;
    case 0x10:
        if(decoder.length==7) ok=ds1307_set_time((char*)decoder.data);
        break;
    default: ok=configuration_apply(decoder.command,decoder.length,decoder.data); break;
    }
    reply(ok ? 0xfa : 0xfb,0,0);
}
void computer_interface_parse_data(void)
{
    uint8_t count=64,byte,result;
    int8_t complete;
    if(!active || reset_pending || usart1_tx_free()<CONFIG_READ_FRAME_MAX) return;
    while(count-- && (result=usart_receive(&byte))!=0) {
        if(result==2) {
            memset(&decoder,0,sizeof decoder); configuration_reset(); reply(0xfb,0,0); return;
        }
        complete=setup_stream_byte(&decoder,byte,event_queue_time());
        if(complete) {
            if(complete>0) dispatch(); else { configuration_reset(); reply(0xfb,0,0); }
            return;
        }
    }
}
