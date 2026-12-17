/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV.
 * Validated output commands and owner-specific TX/RX state. Foreground only.
 */
#include <avr/io.h>
#include <string.h>
#include "main.h"
#include "../wmv_bus/bus_commands.h"
#include "../wmv_bus/bus_ping.h"
#include "../relay_commands.h"
driver_status_struct driver_status;
uint8_t ptt_status_current,ptt_polarity;
#ifdef WMV_UPDATE_PROTOTYPE
static uint8_t staging,stage_failed;
#endif
static uint32_t bit(uint8_t index) { return UINT32_C(1)<<index; }
static void pin(uint8_t index,uint8_t on)
{
    volatile uint8_t *port;
    uint8_t mask;
#ifdef WMV_UPDATE_PROTOTYPE
    if(staging && on) return;
#endif
    if(index<=4) { port=&PORTB; mask=1u<<(index+3u); }
    else if(index<=6) { port=&PORTG; mask=1u<<(index-2u); }
    else if(index<=10) { port=&PORTD; mask=1u<<(index-3u); }
    else if(index<=18) { port=&PORTC; mask=1u<<(index-11u); }
    else { port=index==19 ? &PORTG : &PORTA; mask=index==19 ? 4u : 128u; }
    if(on) *port|=mask; else *port&=(uint8_t)~mask;
}
void activate_output(unsigned char owner,unsigned char index,unsigned char type)
{
    if(!owner || owner==255 || !index || index>DRIVER_OUTPUTS) return;
    driver_status.driver_output_state|=bit(index-1u);
    driver_status.driver_output_owner[index-1u]=owner;
    driver_status.driver_output_type[index-1u]=type; pin(index,1);
}
void deactivate_output(unsigned char owner,unsigned char index)
{
    if(!index || index>DRIVER_OUTPUTS || driver_status.driver_output_owner[index-1u]!=owner) return;
    driver_status.driver_output_state&=~bit(index-1u);
    driver_status.driver_output_owner[index-1u]=driver_status.driver_output_type[index-1u]=0;
    pin(index,0);
}
void driver_control_init(void)
{
    uint8_t i;
#ifdef WMV_UPDATE_PROTOTYPE
    staging=stage_failed=0;
#endif
    memset(&driver_status,0,sizeof driver_status); ptt_status_current=0;
    for(i=1;i<=DRIVER_OUTPUTS;++i) deactivate_output(0,i);
}
#ifdef WMV_UPDATE_PROTOTYPE
uint8_t driver_stage_begin(void)
{
    if(staging || ptt_status_current || driver_status.driver_output_state ||
       driver_status.driver_output_state_tx_comb || driver_status.driver_output_state_rx_comb) return 0;
    staging=1;
    return 1;
}
uint8_t driver_stage_apply(void)
{
    uint8_t i;
    if(!staging || stage_failed || ptt_status_current) return 0;
    staging=0;
    for(i=0;i<DRIVER_OUTPUTS;++i) pin(i+1u,!!(driver_status.driver_output_state&bit(i)));
    return 1;
}
#endif
unsigned char get_ptt_interlock_input(unsigned char owner)
{
    uint8_t i;
    if(owner) for(i=0;i<DRIVER_INPUTS;++i) if(driver_status.ptt_interlock_input[i]==owner) return i+1u;
    return 0;
}
static uint8_t active(uint8_t owner)
{
    uint8_t input=get_ptt_interlock_input(owner);
    return input && (ptt_status_current&(1u<<(input-1u)));
}
void update_txrx_state(unsigned char index,unsigned char state)
{
    uint8_t i,owner;
    uint32_t wanted=0;
    const uint8_t *list;
    if(index>=DRIVER_INPUTS || !(owner=driver_status.txrx_mode_enabled[index])) return;
    list=state ? driver_status.driver_output_owner_tx_comb : driver_status.driver_output_owner_rx_comb;
    for(i=0;i<DRIVER_OUTPUTS;++i) if(list[i]==owner) wanted|=bit(i);
    /* Clear every old contact before setting any new one. Common outputs stay
     * energized, avoiding a needless relay pulse on each PTT edge. */
    for(i=0;i<DRIVER_OUTPUTS;++i)
        if(driver_status.driver_output_type[i]==BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT && !(wanted&bit(i)))
            deactivate_output(owner,i+1u);
    for(i=0;i<DRIVER_OUTPUTS;++i) if(wanted&bit(i)) activate_output(owner,i+1u,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
}
void driver_poll_ptt(uint8_t pins)
{
    uint8_t i,old=ptt_status_current;
    uint8_t value=((pins>>6)&1u)|((pins>>3)&2u)|(pins&4u)|((pins<<3)&8u)|
                  ((pins>>1)&16u)|((pins<<2)&32u)|((pins<<5)&64u);
    ptt_status_current=(ptt_polarity ? (uint8_t)~value : value)&127u;
#ifdef WMV_UPDATE_PROTOTYPE
    if(staging && ptt_status_current) stage_failed=1;
#endif
#ifdef OPENASC_GENERAL_IO
    if(!driver_frozen)
#endif
    for(i=0;i<DRIVER_INPUTS;++i) if((old^ptt_status_current)&(1u<<i))
        update_txrx_state(i,ptt_status_current&(1u<<i));
    PORTF=(PORTF&128u)|ptt_status_current; /* Preserve the driver-type pull-up. */
}
static uint8_t activation(uint8_t command)
{
    return command==0x16 || command==0x18 || command==0x1a || command==0x1e ||
           command==0x26 || command==0x29 || command==0x2c || command==0x2f;
}
static uint8_t individual(uint8_t command)
{
    return activation(command) || command==0x17 || command==0x19 || command==0x1b || command==0x1c ||
           command==0x27 || command==0x2a || command==0x2d || command==0x30 ||
           (command>=0x12 && command<=0x15);
}
static uint8_t valid(const BUS_MESSAGE *m)
{
    uint8_t i;
    if(!m || !m->from_addr || m->from_addr==255 || m->length>BUS_MESSAGE_DATA_SIZE) return 0;
    if(individual(m->cmd)) {
        for(i=0;i<m->length;++i) if(!m->data[i] || m->data[i]>DRIVER_OUTPUTS) return 0;
    } else if(m->cmd==BUS_CMD_PING)
        return m->length && (m->data[0]!=DEVICE_ID_MAINBOX || (m->length>=2 && m->data[1]<=DRIVER_INPUTS));
    else if(m->cmd==BUS_CMD_SET_PTT_SETTINGS) return m->length==2 && m->data[0]<255 && m->data[1]<DRIVER_INPUTS;
    else if(wmv_is_critical(m->cmd) || relay_command_is_rx_only(m->cmd) || m->cmd==BUS_CMD_SHUTTING_DOWN) return !m->length;
    return 1;
}
uint8_t driver_message_ready(const BUS_MESSAGE *m)
{
    uint8_t i;
    if(!valid(m)) {
#ifdef WMV_TRANSACTIONS
        /* A malformed critical command must expire without a success ACK. */
        if(m && m->to_addr && (m->flags&WMV_ACK_REQUEST) && wmv_is_critical(m->cmd)) return 0;
#endif
        return 1;
    }
    if(m->cmd==BUS_CMD_SET_PTT_SETTINGS)
        return !active(m->data[0]) && !(ptt_status_current&(1u<<m->data[1]));
    if(relay_command_is_rx_only(m->cmd)) {
        /* RX-only contacts may move during TX. A misconfigured RX request must
         * still not change a contact currently assigned to a live TX path. */
        for(i=0;i<DRIVER_OUTPUTS;++i) {
            uint8_t j,touched=0;
            if(individual(m->cmd)) {
                for(j=0;j<m->length;++j) if(m->data[j]==i+1u) touched=1;
            } else touched=driver_status.driver_output_owner[i]==m->from_addr &&
                driver_status.driver_output_type[i]==(m->cmd==0x24 ? 0x1a : 0x1e);
            if(touched && ((wmv_is_critical(driver_status.driver_output_type[i]) &&
                    active(driver_status.driver_output_owner[i])) ||
                    active(driver_status.driver_output_owner_tx_comb[i]) ||
                    active(driver_status.driver_output_owner_rx_comb[i]))) return 0;
        }
        return 1;
    }
    if(wmv_is_critical(m->cmd) || m->cmd==BUS_CMD_SHUTTING_DOWN) {
        if(active(m->from_addr)) return 0;
        if(individual(m->cmd)) for(i=0;i<m->length;++i) {
            uint8_t index=m->data[i]-1u;
            if(active(driver_status.driver_output_owner[index]) || active(driver_status.driver_output_owner_tx_comb[index]) ||
               active(driver_status.driver_output_owner_rx_comb[index])) return 0;
        }
    } else if(m->cmd==BUS_CMD_PING && m->data[0]==DEVICE_ID_MAINBOX) {
        uint8_t input=m->data[1];
        if(get_ptt_interlock_input(m->from_addr)!=input &&
           (active(m->from_addr) || (input && (ptt_status_current&(1u<<(input-1u)))))) return 0;
    }
    return 1;
}
static void clear_combo(uint8_t owner,uint8_t transmit,uint8_t index)
{
    uint8_t *list=transmit ? driver_status.driver_output_owner_tx_comb : driver_status.driver_output_owner_rx_comb;
    if(list[index]!=owner) return;
    list[index]=0;
    if(transmit) driver_status.driver_output_state_tx_comb&=~bit(index);
    else {
        driver_status.driver_output_state_rx_comb&=~bit(index);
        if(driver_status.driver_output_type[index]==BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT) deactivate_output(owner,index+1u);
    }
}
static void disable_mode(uint8_t owner)
{
    uint8_t i;
    for(i=0;i<DRIVER_INPUTS;++i) if(driver_status.txrx_mode_enabled[i]==owner) driver_status.txrx_mode_enabled[i]=0;
    for(i=0;i<DRIVER_OUTPUTS;++i) { clear_combo(owner,1,i); clear_combo(owner,0,i); }
}
static void map_input(uint8_t owner,uint8_t input)
{
    uint8_t i,enabled=0;
    if(!owner) return;
    if(get_ptt_interlock_input(owner)==input) return;
    for(i=0;i<DRIVER_INPUTS;++i) if(driver_status.ptt_interlock_input[i]==owner) {
        enabled|=driver_status.txrx_mode_enabled[i]==owner;
        driver_status.ptt_interlock_input[i]=driver_status.txrx_mode_enabled[i]=0;
    }
    if(input) {
        driver_status.ptt_interlock_input[input-1u]=owner;
        driver_status.txrx_mode_enabled[input-1u]=enabled ? owner : 0;
        update_txrx_state(input-1u,ptt_status_current&(1u<<(input-1u)));
    } else disable_mode(owner);
}
void bus_parse_message(BUS_MESSAGE *m)
{
    uint8_t i,type=0,owner,input;
    if(!valid(m) || !driver_message_ready(m)) return;
    owner=m->from_addr;
    if(m->cmd==BUS_CMD_PING) {
        bus_ping_new_stamp(owner,m->data[0],m->length-1u,m->data+1);
        if(m->data[0]==DEVICE_ID_MAINBOX) map_input(owner,m->data[1]);
        return;
    }
    if(m->cmd==BUS_CMD_SET_PTT_SETTINGS) {
        if(m->data[0]) map_input(m->data[0],m->data[1]+1u); /* Legacy command uses a zero-based input. */
        else { uint8_t previous=driver_status.ptt_interlock_input[m->data[1]]; if(previous) map_input(previous,0); }
        return;
    }
    if(individual(m->cmd)) {
        for(i=0;i<m->length;++i) {
            uint8_t index=m->data[i]-1u;
            if(activation(m->cmd)) activate_output(owner,index+1u,m->cmd);
            else if(m->cmd>=0x12 && m->cmd<=0x15) {
                uint8_t tx=m->cmd<=0x13;
                uint8_t *list=tx ? driver_status.driver_output_owner_tx_comb : driver_status.driver_output_owner_rx_comb;
                if(m->cmd&1u) clear_combo(owner,tx,index);
                else {
                    list[index]=owner;
                    if(tx) driver_status.driver_output_state_tx_comb|=bit(index);
                    else { driver_status.driver_output_state_rx_comb|=bit(index); activate_output(owner,index+1u,0x16); }
                }
            } else deactivate_output(owner,index+1u);
        }
    } else switch(m->cmd) {
    case 0x10: input=get_ptt_interlock_input(owner); if(input) driver_status.txrx_mode_enabled[input-1u]=owner; break;
    case 0x11: disable_mode(owner); break;
    case 0x21: disable_mode(owner); type=255; break;
    case 0x22: type=0x16; break;
    case 0x23: type=0x18; break;
    case 0x24: type=0x1a; break;
    case 0x1d: type=0x1e; break;
    case 0x28: type=0x26; break;
    case 0x2b: type=0x29; break;
    case 0x2e: type=0x2c; break;
    case 0x31: type=0x2f; break;
    case 0x32: case 0x33:
        for(i=0;i<DRIVER_OUTPUTS;++i) clear_combo(owner,m->cmd==0x32,i);
        break;
    case BUS_CMD_SHUTTING_DOWN: disable_mode(owner); map_input(owner,0); bus_ping_clear_device(owner); type=255; break;
    default: break;
    }
    if(type) for(i=0;i<DRIVER_OUTPUTS;++i)
        if(type==255 || driver_status.driver_output_type[i]==type) deactivate_output(owner,i+1u);
    input=get_ptt_interlock_input(owner);
    if(input) update_txrx_state(input-1u,ptt_status_current&(1u<<(input-1u)));
}
