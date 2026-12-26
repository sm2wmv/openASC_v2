/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include <avr/pgmspace.h>
#include "output_routes.h"
#include "route_codec.h"
#include "radio_interface.h"
#include "errors.h"
#include "main.h"
#include "sequencer.h"
#include "../internal_comm.h"
#include "../event_queue.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
enum { IDLE, CLEAR, MODE_OFF, ACTIVATE, MODE_MAP, MODE_ON };
/* Foreground only. Validate the full byte length before storing it. The
 * cursor never exceeds that length, including after the last address. */
typedef struct { uint8_t length:4, position:4, count:4, phase:4; } route_state;
enum { ROUTE_BYTES=ANTENNA_OUTPUT_COMB_SIZE, BAND_EXTRA=BAND_OUTPUT_STR_SIZE-ROUTE_BYTES,
       DESTINATIONS_PER_ROUTE=ROUTE_BYTES/3 };
typedef char route_state_fits[sizeof(route_state)==2 && ROUTE_BYTES<=15 &&
    BAND_OUTPUT_STR_SIZE==15 && MODE_ON<=15 ? 1 : -1];
static route_state states[ROUTE_COUNT];
/* Each ordinary destination needs at least one output, 0xff and a full
 * address byte. Only band_applied tracks destinations for ROUTE_BAND. */
static uint8_t desired[ROUTE_COUNT*ROUTE_BYTES+BAND_EXTRA];
static uint8_t destinations[(ROUTE_COUNT-1)*DESTINATIONS_PER_ROUTE];
/* A 15-byte band route holds at most 13 outputs. Track queued band outputs so
 * segment changes can retain their intersection, including during retargeting. */
typedef struct { uint8_t output,address; } band_output;
static band_output band_applied[13];
static uint8_t band_applied_count;
static uint16_t invalid;
static uint8_t release_wait;
static uint32_t release_deadline;
enum { REC_OFF, REC_DISCOVER, REC_CLEAR, REC_SETTLE, REC_IDLE };
/* One bit per address: a receiver is cleared at most once per panel boot. */
static uint8_t recovery_seen[32],recovery_pending[32],recovery_count,recovery_phase,recovery_cursor;
static uint32_t recovery_due;
void output_routes_discovered(uint8_t address)
{
    uint8_t mask=1u<<(address&7u),index=address>>3;
    if(!recovery_phase || address==255 || address==bus_get_address() || (recovery_seen[index]&mask)) return;
    recovery_seen[index]|=mask; recovery_pending[index]|=mask; ++recovery_count;
}
void output_routes_startup(uint32_t discover_until)
{
    memset(states,0,sizeof states); invalid=release_wait=0;
    band_applied_count=0;
    memset(recovery_seen,0,sizeof recovery_seen); memset(recovery_pending,0,sizeof recovery_pending);
    recovery_count=recovery_cursor=0; recovery_due=discover_until; recovery_phase=REC_DISCOVER;
    output_routes_discovered(0); /* The motherboard can also retain outputs. */
}
static uint8_t recovery_busy(void)
{
    if(!recovery_phase) return 0;
    /* A late, unrelated driver PING must not interrupt a transmission. It is
     * recovered at the next idle interval, before another transmission starts. */
    return recovery_phase!=REC_IDLE || (recovery_count && !radio_get_ptt_status());
}
static const uint8_t commands[ROUTE_COUNT][2] PROGMEM={
    {0x16,0x22},{0x12,0x32},{0x14,0x33},{0x1a,0x24},{0x1e,0x1d},{0x18,0x23},
    {0x26,0x28},{0x29,0x2b},{0x2c,0x2e},{0x2f,0x31}
};
static uint8_t *route_bytes(uint8_t group) { return desired+ROUTE_BYTES*group+(group>ROUTE_BAND ? BAND_EXTRA : 0u); }
static uint8_t *addresses(uint8_t group)
{
    if(group>ROUTE_BAND) --group;
    return destinations+DESTINATIONS_PER_ROUTE*group;
}
static uint8_t route_contains(uint8_t group,uint8_t address)
{
    uint8_t pos, *r=route_bytes(group);
    for(pos=0;pos<states[group].length;++pos) if(r[pos]==255) {
        if(r[++pos]==address) return 1;
    }
    return 0;
}
static uint8_t combo(uint8_t group) { return group==ROUTE_TX_COMB || group==ROUTE_RX_COMB; }
static uint8_t rx_only(uint8_t group) { return group==ROUTE_RX_ANT || group==ROUTE_RX_BAND; }
static uint8_t mode_wanted(uint8_t address)
{ return route_contains(ROUTE_TX_COMB,address) || route_contains(ROUTE_RX_COMB,address); }
uint8_t output_route_set(uint8_t group,const uint8_t *route,uint8_t length)
{
    route_state *s;
    uint8_t *target,valid;
#ifdef WMV_UPDATE_PROTOTYPE
    if(panel_held_driver()) return 0;
#endif
    if(group>=ROUTE_COUNT || (radio_get_ptt_status() && !rx_only(group))) return 0;
    s=states+group; target=route_bytes(group);
    valid=route_valid(route,length,group==ROUTE_BAND ? BAND_OUTPUT_STR_SIZE : ROUTE_BYTES);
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
    {
        uint8_t i;
        for(i=0;i<length;++i) if(route[i]==255) {
            ++i; if(!rx_only(group)) output_routes_discovered(route[i]);
        }
    }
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
    if(invalid || release_wait || recovery_busy()) return 1;
    for(i=0;i<ROUTE_COUNT;++i) if(states[i].phase!=IDLE) return 1;
    return 0;
}
uint8_t output_routes_critical_busy(void)
{
    uint8_t i;
#ifdef WMV_UPDATE_PROTOTYPE
    if(panel_held_driver()) return 1;
#endif
    if(invalid || release_wait || recovery_busy()) return 1;
    for(i=0;i<ROUTE_COUNT;++i) if(!rx_only(i) && states[i].phase!=IDLE) return 1;
    return 0;
}
uint8_t output_route_uses(uint8_t group,uint8_t address)
{
    uint8_t i,*list;
    if(group>=ROUTE_COUNT) return 0;
    if(group==ROUTE_BAND) {
        for(i=0;i<band_applied_count;++i) if(band_applied[i].address==address) return 1;
        return route_contains(group,address);
    }
    list=addresses(group);
    for(i=0;i<states[group].count;++i) if(list[i]==address) return 1;
    return route_contains(group,address);
}
#ifdef WMV_UPDATE_PROTOTYPE
uint8_t output_route_capture(uint8_t group,uint8_t address,uint8_t *command,uint8_t outputs[13])
{
    uint8_t begin=0,end,count=0;
    const uint8_t *route;
    if(group>=ROUTE_COUNT || !address || address==255) return 0;
    route=route_bytes(group);
    *command=pgm_read_byte(&commands[group][0]);
    for(end=0;end<states[group].length;++end) if(route[end]==255) {
        if(route[end+1u]==address) {
            memcpy(outputs+count,route+begin,end-begin);
            count+=end-begin;
        }
        ++end; begin=end+1u;
    }
    return count;
}
#endif
static uint8_t send(uint8_t address,uint8_t command,uint8_t n,const uint8_t *data)
{
    if(address) {
        if(!bus_allowed_to_send() || !bus_tx_available()) return 0;
        return bus_add_tx_message(bus_get_address(),address,WMV_ACK_REQUEST,command,n,data)==WMV_OK;
    }
    if(internal_comm_is_tx_queue_full()) return 0;
    return internal_comm_add_tx_message(command,n,(char*)data);
}
static uint8_t band_wants(uint8_t address,uint8_t output)
{
    const uint8_t *route=route_bytes(ROUTE_BAND);
    uint8_t begin=0,end,i;
    for(end=0;end<states[ROUTE_BAND].length;++end) if(route[end]==255) {
        if(route[end+1u]==address)
            for(i=begin;i<end;++i) if(route[i]==output) return 1;
        ++end; begin=end+1u;
    }
    return 0;
}
static uint8_t band_has(uint8_t address,uint8_t output)
{
    uint8_t i;
    for(i=0;i<band_applied_count;++i)
        if(band_applied[i].address==address && band_applied[i].output==output) return 1;
    return 0;
}
/* Queue at most one destination's difference. Do not remove and add in the
 * same phase: both transports must acknowledge releases before the 5 ms gap. */
static uint8_t band_delta(uint8_t removing)
{
    uint8_t data[13],count=0,address=0,i,j;
    if(removing) {
        for(i=0;i<band_applied_count;++i) {
            const band_output *p=band_applied+i;
            if((!count || address==p->address) && !band_wants(p->address,p->output)) {
                address=p->address; data[count++]=p->output;
            }
        }
    } else {
        const uint8_t *route=route_bytes(ROUTE_BAND);
        uint8_t begin=0,end;
        for(end=0;end<states[ROUTE_BAND].length;++end) if(route[end]==255) {
            uint8_t target=route[end+1u];
            if(!count || address==target) for(i=begin;i<end;++i) if(!band_has(target,route[i])) {
                for(j=0;j<count && data[j]!=route[i];++j) {}
                if(j==count) { address=target; data[count++]=route[i]; }
            }
            ++end; begin=end+1u;
        }
    }
    if(!count) return 0;
    /* Legacy 0x19 was defined but not handled by the old boards. Their 0x17
     * handler releases the named outputs owned by this box, regardless of type. */
    if(send(address,removing ? BUS_CMD_DRIVER_DEACTIVATE_ANT_OUTPUT : BUS_CMD_DRIVER_ACTIVATE_BAND_OUTPUT,count,data)) {
        if(removing) {
            uint8_t kept=0;
            for(i=0;i<band_applied_count;++i) {
                band_output p=band_applied[i];
                for(j=0;j<count && (p.address!=address || p.output!=data[j]);++j) {}
                if(j==count) band_applied[kept++]=p;
            }
            band_applied_count=kept; release_wait=1;
        } else for(i=0;i<count;++i) {
            band_applied[band_applied_count].address=address;
            band_applied[band_applied_count++].output=data[i];
        }
    }
    return 1;
}
static void recovery_poll(void)
{
    uint32_t now;
    uint8_t i;
    if(!recovery_phase || (recovery_phase==REC_IDLE && !recovery_count) || sequencer_inputs_held()) return;
    now=event_queue_time();
    if(recovery_phase==REC_DISCOVER) {
        if((int32_t)(now-recovery_due)<0) return;
        recovery_phase=REC_CLEAR;
    }
    if(recovery_phase==REC_IDLE) {
        if(!recovery_count) return;
        recovery_phase=REC_CLEAR;
    }
    if(recovery_count) {
        recovery_phase=REC_CLEAR;
        /* Bound each search and enqueue at most one owner-specific clear. */
        for(i=0;i<16;++i,++recovery_cursor) {
            uint8_t mask=1u<<(recovery_cursor&7u),index=recovery_cursor>>3;
            if(!(recovery_pending[index]&mask)) continue;
            if(send(recovery_cursor,BUS_CMD_DRIVER_DEACTIVATE_ALL_OUTPUTS,0,0)) {
                recovery_pending[index]&=(uint8_t)~mask; --recovery_count; ++recovery_cursor;
            }
            return;
        }
        return;
    }
    if(bus_check_critical_cmd_state() || internal_comm_check_critical_cmd_state()) {
        recovery_phase=REC_CLEAR; return;
    }
    if(recovery_phase==REC_CLEAR) {
        recovery_due=now+RELAY_RELEASE_DELAY_MS; recovery_phase=REC_SETTLE;
    }
    if((int32_t)(now-recovery_due)>=0) recovery_phase=REC_IDLE;
}
static uint8_t activate_route(uint8_t group)
{
    route_state *s=states+group;
    uint8_t *r=route_bytes(group), end, address, i;
    if(s->phase==IDLE) return 0;
    if(group==ROUTE_BAND) {
        if(band_delta(0)) return 1;
        s->phase=IDLE; return 0;
    }
    if(s->phase==MODE_MAP) {
        uint8_t data[2]={bus_get_address(),main_get_ptt_interlock_input()-1u};
        /* Legacy 0x25 uses a zero-based input. */
        if(send(r[s->position-1u],BUS_CMD_SET_PTT_SETTINGS,2,data)) s->phase=MODE_ON;
        return 1;
    }
    if(s->phase==MODE_ON) {
        if(send(r[s->position-1u],BUS_CMD_DRIVER_ACTIVATE_TXRX_MODE,0,0)) s->phase=ACTIVATE;
        return 1;
    }
    if(s->position==s->length) { s->phase=IDLE; return 0; }
    for(end=s->position;r[end]!=255;++end) {} /* Entire route already validated. */
    address=r[end+1u];
    if(send(address,pgm_read_byte(&commands[group][0]),end-s->position,r+s->position)) {
        uint8_t *list=addresses(group);
        for(i=0;i<s->count && list[i]!=address;++i) {}
        if(i==s->count) list[s->count++]=address;
        s->position=end+2u;
        if(combo(group) && address) s->phase=MODE_MAP;
    }
    return 1;
}
static uint8_t poll_rx_routes(void)
{
    uint8_t group;
    for(group=ROUTE_RX_ANT;group<=ROUTE_RX_BAND;++group) {
        route_state *s=states+group;
        if(invalid&(1u<<group)) continue;
        if(s->phase==CLEAR) {
            if(s->count) {
                if(send(addresses(group)[s->count-1u],pgm_read_byte(&commands[group][1]),0,0)) --s->count;
                return 1;
            }
            s->phase=ACTIVATE;
        }
        if(activate_route(group)) return 1;
    }
    return 0;
}
void output_routes_poll(void)
{
    uint8_t group;
    if(!radio_get_ptt_status()) recovery_poll();
    if(recovery_busy()) return;
    /* RX-only changes retain FIFO clear/set ordering but do not enter the
     * transmitter's cross-link relay settling delay or block PTT. */
    if(poll_rx_routes() || radio_get_ptt_status()) return;
    /* Release every changed group before making any new connection. Only one
     * command is queued per call; full transports leave the work pending. */
    for(group=0;group<ROUTE_COUNT;++group) {
        route_state *s=states+group;
        if(rx_only(group)) continue;
        if(s->phase==CLEAR || s->phase==MODE_OFF) {
            if(group==ROUTE_BAND) {
                if(band_delta(1)) return;
                s->phase=ACTIVATE; continue;
            }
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
     * link releases. Wait for both links, then the separate relay release time;
     * the 200 ms post-activation PTT holdoff is handled by application.c. */
    if(release_wait) {
        uint32_t now=event_queue_time();
        if(bus_check_critical_cmd_state() || internal_comm_check_critical_cmd_state()) {
            release_wait=1; return;
        }
        if(release_wait==1) { release_wait=2; release_deadline=now+RELAY_RELEASE_DELAY_MS; }
        if((int32_t)(now-release_deadline)<0) return;
        release_wait=0;
    }
    if(invalid) return;
    for(group=0;group<ROUTE_COUNT;++group) {
        if(!rx_only(group) && activate_route(group)) return;
    }
}
