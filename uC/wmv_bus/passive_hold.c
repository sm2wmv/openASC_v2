/* SPDX-License-Identifier: GPL-3.0-or-later
 * ISP-only listeners can join station maintenance but can never be targets.
 * The controller does not repeat HOLD during the final restore/release phases.
 * Retain the receipt across reset so a lost reply can always be retried.
 */
#include <avr/io.h>
#include <avr/eeprom.h>
#include "passive_hold.h"
#include "bus.h"
#include "bus_port.h"
#include "update_frames.h"
#include "../atomic.h"

#ifdef OPENASC_FINNPA_HOLD
#include "../amplifiers/finnpa/ctrl_board/main.h"
#include "../amplifiers/finnpa/ctrl_board/presets.h"
#if E2END != 4095 || PRESET_JOURNAL_ADDRESS+9u > E2END-15u
#error "Check FinnPA EEPROM allocation before enabling maintenance"
#endif
#elif !defined(DEVICE_TYPE_POWERMETER_PICKUP) && !defined(DEVICE_TYPE_POWERMETER_PICKUP_V2) && !defined(OPENASC_RS232_BENCH)
#error "Passive maintenance cannot be used with actuators"
#endif

/* Stage, local address, gateway, target, session32, group profile + mask24,
 * CRC32 over bytes 1..11. Commit the stage last, once per transition. */
#define RECORD ((uint8_t *)(E2END-15u))
enum { EMPTY=0xff, HELD=0x3c, REPLAYED=0xa5, RELEASED=0x5a, FAULT=0 };
static uint8_t stage;
static wmv_update_scope scope;
static uint32_t group;

uint8_t passive_hold_available(void)
{
#ifdef OPENASC_FINNPA_HOLD
    return stage!=FAULT && finnpa_maintenance_idle();
#else
    return stage!=FAULT;
#endif
}

uint8_t passive_hold_active(void)
{
    return stage==HELD || stage==REPLAYED;
}

static uint8_t save_stage(uint8_t next)
{
    eeprom_update_byte(RECORD,next);
    if(eeprom_read_byte(RECORD)!=next) { stage=FAULT; return 0; }
    stage=next;
    return 1;
}

static uint8_t begin(void)
{
    uint8_t ok;
#ifdef OPENASC_FINNPA_HOLD
    finnpa_hold_begin();
#endif
    OPENASC_ATOMIC { ok=wmv_hold_begin(&bus_instance,scope); }
    if(!ok) stage=FAULT;
    return ok;
}

static void load_receipt(void)
{
    uint8_t r[16];
    eeprom_read_block(r,RECORD,sizeof r);
    stage=r[0];
#ifdef OPENASC_FINNPA_HOLD
    /* A damaged stage byte must not present an active receipt as blank. */
    if(stage==EMPTY) {
        uint8_t i;
        for(i=1;i<sizeof r;i++) if(r[i]!=EMPTY) { stage=FAULT; break; }
        return;
    }
#endif
    if(stage==EMPTY) return;
    if((!passive_hold_active() && stage!=RELEASED) || fw_get(r+12)!=fw_crc(r+1,11)) {
        stage=FAULT;
        return;
    }
    if(r[1]!=bus_get_address()) {
        stage=stage==RELEASED ? EMPTY : FAULT;
        return;
    }
    scope.gateway=r[2]; scope.target=r[3];
    scope.session=fw_get(r+4); group=fw_get(r+8);
    if(passive_hold_active()) begin();
}

void passive_hold_init(void)
{
    load_receipt();
#ifdef OPENASC_FINNPA_HOLD
    if(stage==FAULT) finnpa_hold_begin();
#endif
}

static uint8_t persist(void)
{
    uint8_t r[16]={EMPTY,0,0,0}, i;
    r[1]=bus_get_address(); r[2]=scope.gateway; r[3]=scope.target;
    fw_put(r+4,scope.session); fw_put(r+8,group);
    fw_put(r+12,fw_crc(r+1,11));
#ifdef OPENASC_FINNPA_HOLD
    /* An interrupted receipt write must inhibit the amplifier on reboot. */
    if(!save_stage(FAULT)) return 0;
#else
    if(!save_stage(EMPTY)) return 0;
#endif
    for(i=1;i<sizeof r;i++) {
        eeprom_update_byte(RECORD+i,r[i]);
        if(eeprom_read_byte(RECORD+i)!=r[i]) { stage=FAULT; return 0; }
    }
    return save_stage(HELD);
}

static void report(wmv_update_scope id,uint8_t command)
{
    uint8_t target=id.target;
    wmv_message reply;
    id.target=bus_get_address();
    gi_reply(&reply,id,command,target);
    bus_add_tx_message(id.target,id.gateway,0,command,reply.length,reply.data);
}

void passive_hold_receive(const wmv_message *m)
{
    wmv_update_scope id;
    uint32_t selection=0;
    uint8_t local=bus_get_address(),slots=bus_get_device_count(),done;
    if(stage==FAULT || m->to_addr || !m->from_addr || m->from_addr==local ||
       m->from_addr>=slots || !bus_allowed_to_send()) return;
    if(m->cmd!=WMV_HOLD_ALL && m->cmd!=WMV_RESTORE && m->cmd!=WMV_CANCEL_HOLD &&
       m->cmd!=WMV_RELEASE_ALL) return;
    if(m->cmd==WMV_HOLD_ALL && m->length>=2 && m->data[1]==GW_GROUP_TARGET) {
        uint8_t first;
        uint32_t mask;
        if(!gi_group_hold_valid(m)) return;
        first=gw_first_address(m->data[6]);
        mask=gw_mask(m->data+7);
        /* Driver bit 23 is address 1 and fits all valid gateway schedules. */
        if(m->data[6]==FW_DRIVER_V2) mask&=~GW_DRIVER_MASTER;
        if(gi_group_selected(m,local) || slots<=first ||
           (slots-first<24 && (mask>>(slots-first)))) return;
        selection=fw_get(m->data+6);
    } else if(!gi_control_valid(m)) return;
    id.gateway=m->from_addr; id.target=m->data[1]; id.session=fw_get(m->data+2);
    if(id.target!=GW_GROUP_TARGET && (!id.target || id.target>31 || id.target>=slots ||
       id.target==local || id.target==id.gateway)) return;

    if(!passive_hold_active()) {
        /* A peer that missed HOLD has nothing to cancel. */
        if(m->cmd==WMV_CANCEL_HOLD) { report(id,WMV_RELEASED); return; }
        if(stage==RELEASED && wmv_same_update(scope,id)) {
            if(m->cmd==WMV_RELEASE_ALL) report(id,WMV_RELEASED);
            return;
        }
        if(m->cmd!=WMV_HOLD_ALL) return;
#ifdef OPENASC_FINNPA_HOLD
        /* Preflight is not a reservation. Recheck before muting the controls. */
        if(!finnpa_maintenance_idle()) return;
#endif
        scope=id; group=selection;
        if(!begin() || !persist()) return;
    }
    if(!wmv_same_update(scope,id) || !bus_tx_idle()) return;
#ifdef OPENASC_FINNPA_HOLD
    if(!finnpa_hold_ready()) return;
#endif
    if(m->cmd==WMV_HOLD_ALL && group==selection) report(id,WMV_HELD);
    else if(m->cmd==WMV_RESTORE) {
        /* There are no outputs to replay. */
        if(stage!=REPLAYED && !save_stage(REPLAYED)) return;
#ifdef OPENASC_FINNPA_HOLD
        if(!finnpa_hold_ready()) return;
#endif
        report(id,WMV_REPLAYED);
    } else if((m->cmd==WMV_RELEASE_ALL && stage==REPLAYED) ||
              (m->cmd==WMV_CANCEL_HOLD && stage==HELD)) {
        OPENASC_ATOMIC { done=wmv_hold_end(&bus_instance,id); }
        if(!done) return;
#ifdef OPENASC_FINNPA_HOLD
        /* Commit RELEASED only after transport and controller both agree.
         * Only foreground can drive outputs. On a failed check or write,
         * re-arm both interlocks and purge new commands before returning. */
        if(!finnpa_hold_end() || !save_stage(RELEASED)) { begin(); return; }
#else
        if(!save_stage(RELEASED)) return;
#endif
        report(id,WMV_RELEASED);
    }
}
