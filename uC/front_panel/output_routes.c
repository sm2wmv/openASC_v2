/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include <avr/pgmspace.h>
#include "output_routes.h"
#include "route_codec.h"
#include "radio_interface.h"
#include "errors.h"
#include "main.h"
#include "../internal_comm.h"
#include "../event_queue.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
enum { IDLE, CLEAR, MODE_OFF, ACTIVATE, MODE_MAP, MODE_ON };
typedef struct { uint8_t length, count, position, phase; } route_state;
static route_state states[ROUTE_COUNT];
/* All routes have 10 bytes except the 15-byte band route. A destination needs
 * at least three bytes in the legacy format, so 32 tracked addresses suffice. */
static uint8_t desired[ROUTE_COUNT*10+5], destinations[ROUTE_COUNT*3+2];
static uint16_t invalid;
static uint8_t release_wait;
static uint32_t release_deadline;
static const uint8_t commands[ROUTE_COUNT][2] PROGMEM={
    {0x16,0x22},{0x12,0x32},{0x14,0x33},{0x1a,0x24},{0x1e,0x1d},{0x18,0x23},
    {0x26,0x28},{0x29,0x2b},{0x2c,0x2e},{0x2f,0x31}
};
static uint8_t *route_bytes(uint8_t group) { return desired+10u*group+(group>ROUTE_BAND ? 5u : 0u); }
static uint8_t *addresses(uint8_t group) { return destinations+3u*group+(group>ROUTE_BAND ? 2u : 0u); }
static uint8_t route_contains(uint8_t group,uint8_t address)
{
    uint8_t pos, *r=route_bytes(group);
    for(pos=0;pos<states[group].length;++pos) if(r[pos]==255) {
        if(r[++pos]==address) return 1;
    }
    return 0;
}
static uint8_t combo(uint8_t group) { return group==ROUTE_TX_COMB || group==ROUTE_RX_COMB; }
static uint8_t mode_wanted(uint8_t address)
{ return route_contains(ROUTE_TX_COMB,address) || route_contains(ROUTE_RX_COMB,address); }
uint8_t output_route_set(uint8_t group,const uint8_t *route,uint8_t length)
{
    route_state *s;
    uint8_t *target,valid;
    if(group>=ROUTE_COUNT || radio_get_ptt_status()) return 0;
    s=states+group; target=route_bytes(group);
    valid=route_valid(route,length,group==ROUTE_BAND ? 15 : 10);
    if(valid && combo(group) && length) {
        uint8_t i,input=main_get_ptt_interlock_input();
        if(!input || input>7) valid=0;
        /* Local motherboard outputs have no autonomous TX/RX-mode support. */
        for(i=0;i<length;++i) if(route[i]==255 && !route[++i]) valid=0;
    }
    if(!valid) {
        invalid|=1u<<group; error_handler_set(ERROR_TYPE_STORAGE,1,0); main_update_critical_list(); return 0;
    }
    invalid&=~(1u<<group);
    if(s->length==length && (!length || !memcmp(target,route,length))) return 1;
    if(length) memcpy(target,route,length);
    s->length=length; s->position=0; s->phase=CLEAR;
    main_update_critical_list();
    return 1;
}
void output_route_clear(uint8_t group) { (void)output_route_set(group,0,0); }
uint8_t output_routes_busy(void)
{
    uint8_t i;
    if(invalid || release_wait) return 1;
    for(i=0;i<ROUTE_COUNT;++i) if(states[i].phase!=IDLE) return 1;
    return 0;
}
uint8_t output_route_uses(uint8_t group,uint8_t address)
{
    uint8_t i,*list;
    if(group>=ROUTE_COUNT) return 0;
    list=addresses(group);
    for(i=0;i<states[group].count;++i) if(list[i]==address) return 1;
    return route_contains(group,address);
}
static uint8_t send(uint8_t address,uint8_t command,uint8_t n,const uint8_t *data)
{
    if(address) {
        if(!bus_allowed_to_send() || !bus_tx_available()) return 0;
        return bus_add_tx_message(bus_get_address(),address,WMV_ACK_REQUEST,command,n,data)==WMV_OK;
    }
    if(internal_comm_is_tx_queue_full()) return 0;
    return internal_comm_add_tx_message(command,n,(char*)data);
}
void output_routes_poll(void)
{
    uint8_t group;
    if(radio_get_ptt_status()) return;
    /* Release every changed group before making any new connection. Only one
     * command is queued per call; full transports leave the work pending. */
    for(group=0;group<ROUTE_COUNT;++group) {
        route_state *s=states+group;
        if(s->phase==CLEAR || s->phase==MODE_OFF) {
            if(!s->count) { s->phase=ACTIVATE; continue; }
            {
                uint8_t address=addresses(group)[s->count-1u];
                uint8_t command=s->phase==MODE_OFF ? BUS_CMD_DRIVER_DEACTIVATE_TXRX_MODE : pgm_read_byte(&commands[group][1]);
                if(send(address,command,0,0)) {
                    release_wait=1;
                    if(s->phase==CLEAR && combo(group) && address && !mode_wanted(address)) s->phase=MODE_OFF;
                    else { --s->count; s->phase=CLEAR; }
                }
            }
            return;
        }
    }
    /* The internal UART and WMV bus run independently. Queue order alone
     * cannot prevent a new relay closing before an old relay on the other
     * link releases. Wait for both links and the existing relay settling time. */
    if(release_wait) {
        uint32_t now=event_queue_time();
        if(bus_check_critical_cmd_state() || internal_comm_check_critical_cmd_state()) {
            release_wait=1; return;
        }
        if(release_wait==1) { release_wait=2; release_deadline=now+CRITICAL_CMD_CHANGE_TAIL_TIME; }
        if((int32_t)(now-release_deadline)<0) return;
        release_wait=0;
    }
    if(invalid) return;
    for(group=0;group<ROUTE_COUNT;++group) {
        route_state *s=states+group;
        uint8_t *r=route_bytes(group), *list=addresses(group), end, address, i;
        if(s->phase==IDLE) continue;
        if(s->phase==MODE_MAP) {
            uint8_t data[2]={bus_get_address(),main_get_ptt_interlock_input()-1u};
            /* Legacy 0x25 uses a zero-based input. ACKed ordering makes mode
             * setup independent of whether the driver received our PING. */
            if(send(r[s->position-1u],BUS_CMD_SET_PTT_SETTINGS,2,data)) s->phase=MODE_ON;
            return;
        }
        if(s->phase==MODE_ON) {
            if(send(r[s->position-1u],BUS_CMD_DRIVER_ACTIVATE_TXRX_MODE,0,0)) s->phase=ACTIVATE;
            return;
        }
        if(s->position==s->length) { s->phase=IDLE; continue; }
        for(end=s->position;r[end]!=255;++end) {} /* Entire route already validated. */
        address=r[end+1u];
        if(send(address,pgm_read_byte(&commands[group][0]),end-s->position,r+s->position)) {
            for(i=0;i<s->count && list[i]!=address;++i) {}
            if(i==s->count) list[s->count++]=address;
            s->position=end+2u;
            if(combo(group) && address) s->phase=MODE_MAP;
        }
        return;
    }
}
