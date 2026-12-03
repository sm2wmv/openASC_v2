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
typedef char version_fits_reply[(sizeof VERSION<=16) ? 1 : -1];
static setup_stream decoder;
static uint8_t active, reset_pending;
static void reply(uint8_t command,uint8_t length,const uint8_t *data)
{
    uint8_t frame[20]={0xfe,0xfe,0,0}, i;
    frame[2]=command; frame[3]=length;
    for(i=0;i<length;++i) frame[4+i]=data[i];
    frame[4+length]=0xfd;
    (void)usart1_write(frame,length+5u); /* Space is reserved before decoding. */
}
void computer_interface_init(void)
{
    memset(&decoder,0,sizeof decoder); reset_pending=0; configuration_reset();
    /* Activation is selected before settings are loaded; retain that choice. */
    if(active) usart_set_cat_mode(0,0);
}
void computer_interface_activate_setup(void) { active=1; }
void computer_interface_deactivate_setup(void) { active=0; }
unsigned char computer_interface_is_active(void) { return active; }
void computer_interface_send_data(void)
{
    if(reset_pending && usart1_tx_idle()) {
        reset_pending=0;
        forceHardReset();
    }
}
static void dispatch(void)
{
    uint8_t ok=0;
    switch(decoder.command) {
    case 1:
        /* These boards are programmed via ISP. Reject the unsupported legacy
         * bootloader request instead of jumping to an unverified flash address. */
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
    if(!active || reset_pending || usart1_tx_free()<20) return;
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
