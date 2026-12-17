/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host prototype. The gateway, boxes and driver are separate protocol roles.
 * Calls reading driver_status represent a fresh driver-side status exchange.
 */
#include "interlock.h"
#include "bootloader/protocol.h"
#include "driver_unit_v2/main.h"
#include "front_panel/main.h"
#include "front_panel/output_routes.h"
#include "wmv_bus/bus_commands.h"

static uint8_t same(maintenance_id a,maintenance_id b)
{
    return wmv_same_update(a,b);
}

/* Cover the addresses and command too. An old ACK cannot serve as HELD. */
static uint32_t control_crc(const BUS_MESSAGE *m)
{
    uint8_t bytes[3+WMV_PAYLOAD_MAX-4]={m->from_addr,m->to_addr,m->cmd};
    memcpy(bytes+3,m->data,m->length-4);
    return fw_crc(bytes,m->length-1);
}

static void control(BUS_MESSAGE *m,maintenance_id id,uint8_t from,uint8_t to,uint8_t cmd)
{
    memset(m,0,sizeof *m);
    m->from_addr=from; m->to_addr=to; m->cmd=cmd; m->length=10;
    m->data[0]=1; m->data[1]=id.target;
    fw_put(m->data+2,id.session);
    fw_put(m->data+6,control_crc(m));
}

static uint8_t decode(const BUS_MESSAGE *m,uint8_t gateway,maintenance_id *id)
{
    if(!gateway || gateway==255 || m->flags || m->length!=10 || m->data[0]!=1 ||
       !m->data[1] || m->data[1]==255 || m->data[1]==gateway ||
       fw_get(m->data+6)!=control_crc(m)) return 0;
    id->session=fw_get(m->data+2); id->gateway=gateway; id->target=m->data[1];
    return id->session!=0;
}

uint8_t panel_command(panel_hold *p,uint8_t gateway,const BUS_MESSAGE *m)
{
    maintenance_id id;
    if(m->from_addr!=gateway || m->to_addr || !decode(m,gateway,&id)) return 0;
    if(m->cmd==HOLD_ALL) {
        if(p->id.session) return same(p->id,id);
        p->id=id;
        p->address=bus_get_address();
        return 1;
    }
    if(!same(id,p->id)) return 0;
    if(m->cmd==RESTORE && p->captured) {
        p->restoring=1; /* A duplicate must not restart a replay. */
        return 1;
    }
    if((m->cmd==RELEASE_ALL && p->replayed) || (m->cmd==CANCEL_HOLD && !p->restoring)) {
        memset(p,0,sizeof *p);
        return 1;
    }
    return 0;
}

void panel_ptt(const panel_hold *p,ptt_engine *ptt,const struct_ptt *config,uint8_t allowed,uint32_t now)
{
    if(p->id.session) ptt_engine_lock(ptt,now);
    ptt_engine_poll(ptt,config,allowed && !p->id.session,now);
}

static uint8_t capture(panel_hold *p)
{
    uint8_t group,mode=0,input=main_get_ptt_interlock_input();
    if(input>DRIVER_INPUTS) return 0;
    p->size=0;
    for(group=0;group<ROUTE_COUNT;++group) {
        uint8_t cmd,outputs[13];
        uint8_t n=output_route_capture(group,p->id.target,&cmd,outputs);
        if(!n) continue;
        if(group==ROUTE_TX_COMB || group==ROUTE_RX_COMB) mode=1;
        if((unsigned)p->size+2u+n>sizeof p->routes-6u) return 0;
        p->routes[p->size++]=cmd;
        p->routes[p->size++]=n;
        memcpy(p->routes+p->size,outputs,n);
        p->size+=n;
    }
    if(mode && !input) return 0;
    if(input && p->size) {
        p->routes[p->size++]=BUS_CMD_SET_PTT_SETTINGS;
        p->routes[p->size++]=2;
        p->routes[p->size++]=p->address;
        p->routes[p->size++]=input-1u;
    }
    if(mode) {
        p->routes[p->size++]=BUS_CMD_DRIVER_ACTIVATE_TXRX_MODE;
        p->routes[p->size++]=0;
    }
    return 1;
}

uint8_t panel_confirm(panel_hold *p,const ptt_engine *ptt,BUS_MESSAGE *reply)
{
    wmv_failure failure;
    if(!p->id.session || p->address!=bus_get_address() || ptt->held || ptt->outputs ||
       ptt->phase!=PTT_IDLE || output_routes_busy() || !bus_tx_idle() ||
       !bus_allowed_to_send() || bus_check_critical_cmd_state() || bus_get_failure(&failure)) return 0;
    if(!p->captured) {
        if(!capture(p)) return 0;
        p->captured=1;
    }
    if(p->restoring) {
        if(p->cursor!=p->size) return 0;
        p->replayed=1;
    }
    control(reply,p->id,p->address,p->id.gateway,p->replayed ? REPLAYED : HELD);
    return 1;
}

/* Only advance once the caller can submit a reliable, owner-addressed
 * command. A failed submission/delivery aborts the transaction. */
uint8_t panel_replay_next(panel_hold *p,BUS_MESSAGE *m)
{
    uint8_t n,total;
    if(!p->restoring || p->address!=bus_get_address() || p->cursor==p->size ||
       !bus_tx_idle() || !bus_allowed_to_send()) return 0;
    memset(m,0,sizeof *m);
    m->from_addr=p->address; m->to_addr=p->id.target; m->flags=WMV_ACK_REQUEST;
    m->cmd=WMV_RESTORE_DATA;
    fw_put(m->data,p->id.session);
    m->data[4]=p->routes[p->cursor];
    total=p->routes[p->cursor+1];
    n=total-p->offset;
    if(n>6) n=6;
    m->length=9+n;
    memcpy(m->data+5,p->routes+p->cursor+2+p->offset,n);
    fw_put(m->data+5+n,control_crc(m));
    p->offset+=n;
    if(p->offset==total) { p->cursor+=2+total; p->offset=0; }
    return 1;
}

static uint8_t listed(const maintenance *s,uint8_t address)
{
    uint8_t i;
    for(i=0;i<s->panels;++i) if(s->boxes[i]==address) return 1;
    return 0;
}

uint8_t maintenance_start(maintenance *s,maintenance_id id,const uint8_t *boxes,uint8_t count)
{
    uint8_t i;
    if(s->id.session || !id.session || !id.target || id.target==255 || id.gateway==id.target ||
       !boxes || !count || count>DEF_NR_DEVICES) return 0;
    for(i=0;i<count;++i) {
        if(!boxes[i] || boxes[i]==255 || boxes[i]==id.target || memchr(boxes,boxes[i],i)) return 0;
    }
    if(!memchr(boxes,id.gateway,count)) return 0;
    memset(s,0,sizeof *s);
    s->id=id; s->panels=s->count=count;
    memcpy(s->boxes,boxes,count);
    return 1;
}

uint8_t maintenance_add_board(maintenance *s,uint8_t address)
{
    if(!s->id.session || s->phase!=WAIT_HOLDS || !address || address==255 ||
       s->count==DEF_NR_DEVICES || memchr(s->boxes,address,s->count)) return 0;
    s->boxes[s->count++]=address;
    return 1;
}

uint8_t board_command(board_hold *p,wmv_bus *bus,uint8_t gateway,const BUS_MESSAGE *m)
{
    maintenance_id id;
    if(m->from_addr!=gateway || m->to_addr || !decode(m,gateway,&id)) return 0;
    if(m->cmd==HOLD_ALL) return wmv_hold_begin(bus,id);
    if(!same(id,bus->hold)) return 0;
    if(m->cmd==RESTORE) { p->restoring=1; return 1; }
    if((m->cmd==RELEASE_ALL && p->reported) || (m->cmd==CANCEL_HOLD && !p->restoring)) {
        if(!wmv_hold_end(bus,id)) return 0;
        memset(p,0,sizeof *p);
        return 1;
    }
    return 0;
}

uint8_t board_confirm(board_hold *p,const wmv_bus *bus,uint8_t safe,BUS_MESSAGE *reply)
{
    if(!safe || !bus->hold.session || !bus->synchronized || bus->transmitting ||
       bus->tx_count || bus->rx_count || bus->reply_count || bus->critical_failed || bus->faults) return 0;
    control(reply,bus->hold,bus->address,bus->hold.gateway,p->restoring ? REPLAYED : HELD);
    if(p->restoring) p->reported=1;
    return 1;
}

/* Periodic independent broadcasts also reach a newly started box. Normal
 * firmware fragments are unicast and invisible to other applications. */
uint8_t maintenance_hold(const maintenance *s,BUS_MESSAGE *m)
{
    if(!s->id.session || s->phase==COMPLETE || s->phase==CANCELLED) return 0;
    control(m,s->id,s->id.gateway,0,HOLD_ALL);
    return 1;
}

uint8_t maintenance_cancel(maintenance *s)
{
    if(!s->id.session || s->phase!=WAIT_HOLDS) return 0;
    s->phase=CANCELLED;
    return 1;
}

uint8_t maintenance_command(const maintenance *s,BUS_MESSAGE *m)
{
    uint8_t cmd;
    if(!s->id.session) return 0;
    switch(s->phase) {
    case WAIT_HOLDS: return maintenance_hold(s,m);
    case RESTORING: cmd=RESTORE; break;
    case COMPLETE: cmd=RELEASE_ALL; break;
    case CANCELLED: cmd=CANCEL_HOLD; break;
    default: return 0;
    }
    control(m,s->id,s->id.gateway,0,cmd);
    return 1;
}

uint8_t maintenance_confirm(maintenance *s,const BUS_MESSAGE *m)
{
    uint8_t i;
    maintenance_id id;
    if(m->to_addr!=s->id.gateway || !decode(m,s->id.gateway,&id) || !same(id,s->id)) return 0;
    if((m->cmd==HELD || m->cmd==REPLAYED) && !memchr(s->boxes,m->from_addr,s->count)) {
        if(s->phase!=CANCELLED && s->phase!=COMPLETE)
            s->phase=s->phase==WAIT_HOLDS ? CANCELLED : FAILED;
        return 0;
    }
    if(!((s->phase==WAIT_HOLDS && m->cmd==HELD) ||
         (s->phase==RESTORING && m->cmd==REPLAYED))) return 0;
    for(i=0;i<s->count;++i) if(s->boxes[i]==m->from_addr) {
        s->confirmed[i]=1;
        return 1;
    }
    return 0;
}

/* Explicit byte order. Include dormant TX contacts and their owners, not
 * only the relays energized in receive. Exclude struct padding and flags. */
static uint32_t fingerprint(void)
{
    const driver_status_struct *d=&driver_status;
    uint8_t data[12+4*DRIVER_OUTPUTS+2*DRIVER_INPUTS];
    fw_put(data,d->driver_output_state);
    fw_put(data+4,d->driver_output_state_rx_comb);
    fw_put(data+8,d->driver_output_state_tx_comb);
    memcpy(data+12,d->driver_output_owner,DRIVER_OUTPUTS);
    memcpy(data+12+DRIVER_OUTPUTS,d->driver_output_type,DRIVER_OUTPUTS);
    memcpy(data+12+2*DRIVER_OUTPUTS,d->driver_output_owner_rx_comb,DRIVER_OUTPUTS);
    memcpy(data+12+3*DRIVER_OUTPUTS,d->driver_output_owner_tx_comb,DRIVER_OUTPUTS);
    memcpy(data+12+4*DRIVER_OUTPUTS,d->ptt_interlock_input,DRIVER_INPUTS);
    memcpy(data+12+4*DRIVER_OUTPUTS+DRIVER_INPUTS,d->txrx_mode_enabled,DRIVER_INPUTS);
    return fw_crc(data,sizeof data);
}

uint8_t maintenance_admit(maintenance *s)
{
    uint8_t i;
    const driver_status_struct *d=&driver_status;
    if(!s->id.session || s->phase!=WAIT_HOLDS || ptt_status_current ||
       memchr(s->confirmed,0,s->count)) return 0;
    for(i=0;i<DRIVER_OUTPUTS;++i) {
        if((d->driver_output_owner[i] && !listed(s,d->driver_output_owner[i])) ||
           (d->driver_output_owner_tx_comb[i] && !listed(s,d->driver_output_owner_tx_comb[i])) ||
           (d->driver_output_owner_rx_comb[i] && !listed(s,d->driver_output_owner_rx_comb[i]))) return 0;
    }
    for(i=0;i<DRIVER_INPUTS;++i) {
        if((d->ptt_interlock_input[i] && !listed(s,d->ptt_interlock_input[i])) ||
           (d->txrx_mode_enabled[i] && !listed(s,d->txrx_mode_enabled[i]))) return 0;
    }
    s->fingerprint=fingerprint();
    memset(s->confirmed,0,sizeof s->confirmed);
    s->phase=PROGRAMMING;
    return 1;
}

uint8_t maintenance_rebooted(maintenance *s,maintenance_id ready)
{
    if(s->phase!=PROGRAMMING || !same(s->id,ready) || !driver_stage_begin()) return 0;
    s->phase=RESTORING;
    return 1;
}

/* Only a session-bound envelope can enter the staged relay image. Never
 * open a window in which arbitrary ordinary commands reach the actuator. */
uint8_t maintenance_restore_data(const maintenance *s,const BUS_MESSAGE *m)
{
    BUS_MESSAGE inner={0};
    uint8_t i;
    if(s->phase!=RESTORING || !listed(s,m->from_addr) || m->to_addr!=s->id.target ||
       m->cmd!=WMV_RESTORE_DATA || m->flags!=WMV_ACK_REQUEST || m->length<9 ||
       m->length>WMV_PAYLOAD_MAX || fw_get(m->data)!=s->id.session ||
       fw_get(m->data+m->length-4)!=control_crc(m) || ptt_status_current) return 0;
    inner.from_addr=m->from_addr; inner.to_addr=m->to_addr;
    inner.cmd=m->data[4]; inner.length=m->length-9;
    memcpy(inner.data,m->data+5,inner.length);
    switch(inner.cmd) {
    case BUS_CMD_DRIVER_ACTIVATE_TXRX_MODE: if(inner.length) return 0; break;
    case BUS_CMD_SET_PTT_SETTINGS:
        if(inner.length!=2 || inner.data[0]!=inner.from_addr || inner.data[1]>=DRIVER_INPUTS) return 0;
        break;
    case 0x12: case 0x14: case 0x16: case 0x18: case 0x1a: case 0x1e:
    case 0x26: case 0x29: case 0x2c: case 0x2f:
        if(!inner.length) return 0;
        for(i=0;i<inner.length;++i) if(!inner.data[i] || inner.data[i]>DRIVER_OUTPUTS) return 0;
        break;
    default: return 0;
    }
    if(!driver_message_ready(&inner)) return 0;
    bus_parse_message(&inner);
    return 1;
}

uint8_t maintenance_verify(maintenance *s,uint32_t now)
{
    if(s->phase!=RESTORING || memchr(s->confirmed,0,s->count)) return 0;
    if(s->fingerprint!=fingerprint() || !driver_stage_apply()) {
        s->phase=FAILED;
        return 0;
    }
    s->settle_until=now+CRITICAL_CMD_CHANGE_TAIL_TIME;
    s->phase=SETTLING;
    return 1;
}

uint8_t maintenance_finish(maintenance *s,uint32_t now)
{
    if(s->phase!=SETTLING) return 0;
    if(ptt_status_current || s->fingerprint!=fingerprint()) {
        s->phase=FAILED;
        return 0;
    }
    if((int32_t)(now-s->settle_until)<0) return 0;
    s->phase=COMPLETE;
    return 1;
}
