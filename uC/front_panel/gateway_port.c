/* SPDX-License-Identifier: GPL-3.0-or-later
 * One of the control boxes owns the USB session. Every updated panel,
 * including peers in normal operating mode, participates in the hold.
 */
#include <avr/eeprom.h>
#include "gateway_port.h"
#include "bus_scan.h"
#include "main.h"
#include "computer_interface.h"
#include "sequencer.h"
#include "radio_interface.h"
#include "output_routes.h"
#include "../atomic.h"
#include "../event_queue.h"
#include "../internal_comm.h"
#include "../wmv_bus/bus_port.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_ping.h"
#include "../wmv_bus/bus_commands.h"

#define RECORD ((uint8_t *)(E2END-15u))
static gw_state state;
static wmv_update_scope active,released;
/* Peers use the gateway record's identity field for the profile and
 * address mask. The gateway instead binds its complete OPEN by CRC. */
static uint32_t peer_group;
static uint8_t damaged,restoring,after_reset;
extern uint8_t sequencer_maintenance_idle(void);

uint8_t panel_held_driver(void)
{
    if(damaged) return 255;
    return gw_probing(&state) ? state.saved.id.target : active.target;
}
uint8_t panel_target_held(uint8_t address)
{
    uint8_t target=panel_held_driver();
    if(damaged || !address) return 0;
    if(target!=GW_GROUP_TARGET) return address==target;
    if(active.session && active.gateway!=bus_get_address())
        return !!(gw_profile_bit(peer_group>>24,address)&peer_group);
    return !!(gw_profile_bit(state.profile,address)&state.targets);
}
uint8_t gateway_locked(void) { return damaged || active.session || gw_probing(&state); }
uint8_t gw_idle(void)
{
    uint8_t idle;
    OPENASC_ATOMIC { idle=!bus_instance.rx_count && !bus_instance.occupied; }
    return idle && bus_tx_idle();
}
uint8_t gw_local_safe(void)
{
    return !damaged && sequencer_maintenance_idle() && !radio_get_ptt_status() &&
           !bus_check_critical_cmd_state() && !internal_comm_check_critical_cmd_state() &&
           !bus_ping_capacity_exceeded() && (after_reset || !output_routes_busy());
}
uint8_t gw_unlisted(const uint8_t *list,uint8_t count)
{
    uint8_t a;
    for(a=1;a<255;++a)
        if(bus_ping_device_is_present(a) && !memchr(list,a,count)) return a;
    return 0;
}
/* Each stage is a single committed EEPROM byte. No single-bit error can
 * turn a programming checkpoint into a release or an erased marker. */
static uint8_t stage_code(uint8_t stage)
{
    return stage==GW_LOCKED ? 0x3c : stage==GW_ARMED ? 0xa5 :
           stage==GW_RELEASING ? 0x5a : stage==GW_CANCELLING ? 0xc3 : 0x69;
}
static uint8_t valid_record(const uint8_t *raw)
{
    return raw[1] && raw[1]!=255 && raw[2] && raw[2]!=255 && raw[3] &&
           raw[2]!=raw[3] && fw_get(raw+4) && fw_get(raw+12)==fw_crc(raw+1,11);
}
uint8_t gateway_record_pending(void)
{
    uint8_t raw[16],marker=eeprom_read_byte(RECORD);
    if(marker==0xff) return 0;
    if(marker!=stage_code(GW_CLEAR)) return 1;
    eeprom_read_block(raw,RECORD,sizeof raw);
    return !valid_record(raw);
}
static uint8_t read_record(gw_record *r)
{
    uint8_t raw[16];
    eeprom_read_block(raw,RECORD,sizeof raw);
    if(raw[0]==0xff) return 0;
    r->checkpoint=raw[0]==stage_code(GW_LOCKED) ? GW_LOCKED :
                  raw[0]==stage_code(GW_ARMED) ? GW_ARMED :
                  raw[0]==stage_code(GW_RELEASING) ? GW_RELEASING :
                  raw[0]==stage_code(GW_CANCELLING) ? GW_CANCELLING : GW_CLEAR;
    if(raw[0]!=stage_code(r->checkpoint) || !valid_record(raw) ||
       (r->checkpoint && raw[1]!=bus_get_address())) {
        damaged=1;
        return 0;
    }
    if(raw[1]!=bus_get_address()) return 0;
    r->id.gateway=raw[2]; r->id.target=raw[3];
    r->id.session=fw_get(raw+4); r->identity=fw_get(raw+8);
    return 1;
}
uint8_t gw_persist(const gw_record *r)
{
    uint8_t ok=0;
    gw_record check;
    if(!r->checkpoint) {
        uint8_t marker=r->id.gateway==bus_get_address() ? 0xff : stage_code(GW_CLEAR);
        OPENASC_ATOMIC { ok=wmv_hold_end(&bus_instance,r->id); }
        if(!ok) return 0;
        eeprom_update_byte(RECORD,marker);
        if(eeprom_read_byte(RECORD)!=marker) { damaged=1; return 0; }
        released=active;
        memset(&active,0,sizeof active);
        restoring=after_reset=0; peer_group=0;
        main_update_critical_list();
        return 1;
    }
    if(!active.session) {
        uint8_t raw[16];
        OPENASC_ATOMIC { ok=wmv_hold_begin(&bus_instance,r->id); }
        if(!ok) return 0;
        active=r->id;
        main_update_ptt_status(); sequencer_lock_all();
        raw[1]=bus_get_address(); raw[2]=active.gateway; raw[3]=active.target;
        fw_put(raw+4,active.session); fw_put(raw+8,r->identity);
        fw_put(raw+12,fw_crc(raw+1,11));
        /* Retire any previous peer receipt before changing its payload. */
        eeprom_update_byte(RECORD,0xff);
        if(eeprom_read_byte(RECORD)!=0xff) { damaged=1; return 0; }
        eeprom_write_block(raw+1,RECORD+1,15);
    }
    if(!wmv_same_update(active,r->id)) return 0;
    eeprom_update_byte(RECORD,stage_code(r->checkpoint));
    if(!read_record(&check) || !wmv_same_update(check.id,r->id) ||
       check.checkpoint!=r->checkpoint || check.identity!=r->identity) {
        damaged=1; return 0;
    }
    return 1;
}
void gateway_init(void)
{
    gw_record record;
    if(read_record(&record)) {
        if(!record.checkpoint) { released=record.id; return; }
        after_reset=1; active=record.id;
        wmv_hold_begin(&bus_instance,active);
        if(active.gateway==bus_get_address()) state.saved=record;
        else {
            peer_group=record.identity;
            restoring=record.checkpoint==GW_RELEASING;
        }
    }
}
uint8_t gw_send(const wmv_message *m)
{
    uint8_t ready;
    OPENASC_ATOMIC { ready=!bus_instance.update_gap; }
    return ready && bus_add_tx_message(m->from_addr,m->to_addr,0,m->cmd,m->length,m->data)==WMV_OK;
}
static uint8_t acknowledge(wmv_update_scope id,uint8_t cmd)
{
    wmv_message reply;
    uint8_t target=id.target;
    id.target=bus_get_address();
    gi_reply(&reply,id,cmd,target);
    return gw_send(&reply);
}
uint8_t gateway_receive(const wmv_message *m)
{
    uint8_t local=bus_get_address();
    if(gw_probing(&state) || (active.session && active.gateway==local))
        gw_receive(&state,m,event_queue_time());
    if(m->cmd==WMV_UNIT_INFO) { scan_observe(m); return 1; }
    if(!damaged && !m->to_addr && m->from_addr && m->from_addr!=local &&
       m->from_addr!=255 && (gi_control_valid(m) || gi_group_hold_valid(m))) {
        gw_record peer={{fw_get(m->data+2),m->from_addr,m->data[1]},0,GW_LOCKED};
        if(!peer.id.target || peer.id.target==local ||
           peer.id.target==peer.id.gateway) return 1;
        if(peer.id.target==GW_GROUP_TARGET) {
            if(m->cmd==WMV_HOLD_ALL) {
                if(!gi_group_hold_valid(m) || gi_group_selected(m,local)) return 1;
                peer.identity=gw_mask(m->data+7)|((uint32_t)m->data[6]<<24);
                if(active.session && peer.identity!=peer_group) return 1;
            } else peer.identity=peer_group;
        }
        if(!active.session && m->cmd==WMV_CANCEL_HOLD) {
            /* A peer that missed HOLD has nothing to undo. */
            acknowledge(peer.id,WMV_RELEASED);
            return 1;
        }
        if(!active.session && wmv_same_update(released,peer.id)) {
            if(m->cmd==WMV_RELEASE_ALL) acknowledge(released,WMV_RELEASED);
            return 1;
        }
        if(!gateway_locked() && m->cmd==WMV_HOLD_ALL && bus_allowed_to_send()) {
            if(!gw_persist(&peer)) return 1;
            peer_group=peer.identity;
        }
        if(wmv_same_update(active,peer.id) && gw_idle() && bus_allowed_to_send()) {
            if(m->cmd==WMV_HOLD_ALL && gw_local_safe()) acknowledge(active,WMV_HELD);
            if(m->cmd==WMV_RESTORE && gw_local_safe()) {
                peer.checkpoint=GW_RELEASING;
                if(!restoring) restoring=gw_persist(&peer);
                if(restoring) acknowledge(active,WMV_REPLAYED);
            }
            if((m->cmd==WMV_RELEASE_ALL && restoring && gw_local_safe()) ||
               (m->cmd==WMV_CANCEL_HOLD && !restoring)) {
                peer.checkpoint=GW_CLEAR;
                if(gw_persist(&peer)) acknowledge(released,WMV_RELEASED);
            }
        }
    }
    return m->cmd>=WMV_FRAGMENT && m->cmd<=WMV_RELEASED;
}
void gateway_usb(const uint8_t *p,uint8_t n,uint8_t reply[GW_REPLY])
{
    uint8_t slots=bus_allowed_to_send() && !damaged &&
        (!active.session || active.gateway==bus_get_address()) ? bus_get_device_count() : 0;
    /* A box configured as master cannot service a second master. */
    if(n>=19 && bus_instance.master && p[7]==FW_DRIVER_V2 &&
       (((p[1]==GW_OPEN || p[1]==GW_OPEN_ISOLATED) && p[6]==1) ||
        ((p[1]==GW_OPEN_GROUP || p[1]==GW_OPEN_GROUP_ISOLATED) && (gw_mask(p+16)&GW_DRIVER_MASTER))))
        slots=0;
    gw_request(&state,bus_get_address(),slots,event_queue_time(),p,n,reply);
}
void gateway_tick(void)
{
    scan_poll(event_queue_time(),gateway_locked());
    if(!gateway_locked()) return;
    main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND);
    sequencer_lock_all();
    if(!damaged && (gw_probing(&state) || active.gateway==bus_get_address())) {
        if(after_reset && !computer_interface_is_active()) main_enter_setup_now();
        gw_poll(&state,event_queue_time(),bus_allowed_to_send() ? bus_get_device_count() : 0);
    }
}
