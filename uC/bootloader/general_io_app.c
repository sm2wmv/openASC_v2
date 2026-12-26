/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include "general_io_app.h"
#include "general_io_hold.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_port.h"
#include "atomic.h"
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
#include "driver_unit_v2/main.h"
#elif OPENASC_GENERAL_IO == FW_GENIO_PA
#include "pa.h"
#include "bsp.h"
#elif FW_IS_SERIAL(OPENASC_GENERAL_IO)
#include "rotator_rs232/hold.h"
#elif !FW_IS_PICKUP(OPENASC_GENERAL_IO)
#include "rotator.h"
#endif

/* Linked into the application and covered by its normal image CRC. */
const struct {
    char magic[sizeof(GW_GROUP_MAGIC)-1];
    uint8_t format,profile;
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
    char master[sizeof(GW_MASTER_MAGIC)-1];
} gi_group_marker PROGMEM = { GW_GROUP_MAGIC,1,OPENASC_GENERAL_IO,GW_MASTER_MAGIC };
#else
} gi_group_marker PROGMEM = { GW_GROUP_MAGIC,1,OPENASC_GENERAL_IO };
#endif

static uint8_t initialized,reported,announced,restoring,fault,group_member;
static wmv_update_scope scope,released;

/* Byte 14 was reserved (erased) in the original 16-byte hold. Keep the
 * CRC-protected identity intact through the final release acknowledgement.
 * A single bit fault cannot turn any of these stages into another. */
#define GI_STAGE (GI_RECORD+14)
#define GI_ANNOUNCED 0x3cu
#define GI_REPLAYED 0xa5u
#define GI_RELEASED 0x5au
static uint8_t save_stage(uint8_t stage)
{
    eeprom_write_byte(GI_STAGE,stage);
    if(eeprom_read_byte(GI_STAGE)!=stage) fault=1;
    return !fault;
}

static void stop_board(void)
{
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
    /* Continue sampling PTT until the receive state can be captured. */
#elif OPENASC_GENERAL_IO == FW_GENIO_PA
    pa_hold_begin();
#elif FW_IS_SERIAL(OPENASC_GENERAL_IO)
    serial_rotator_hold_begin();
#elif !FW_IS_PICKUP(OPENASC_GENERAL_IO)
    rotator_hold_begin();
#endif
}

static uint8_t safe(uint8_t flashing)
{
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
    (void)flashing;
    return !ptt_status_current;
#elif OPENASC_GENERAL_IO == FW_GENIO_PA
    /* All six TX_ACTIVE inputs inactive. Before reboot all bands must
     * already be powered off, including completion of normal cooldown. */
    return bsp_get_tx_active()==0x3f && pa_hold_ready(flashing);
#elif FW_IS_PICKUP(OPENASC_GENERAL_IO)
    (void)flashing;
    return 1; /* Pickup has no actuators. The hold mutes its reports. */
#elif FW_IS_SERIAL(OPENASC_GENERAL_IO)
    (void)flashing;
    return serial_rotator_hold_ready();
#else
    (void)flashing;
    return rotator_hold_ready();
#endif
}

static void persist(void)
{
    uint8_t r[15]={GI_MARK,OPENASC_GENERAL_IO,0,0,0,0,0,0,0,0,0,0,0,0xff,0xff};
    uint8_t selected;
    wmv_update_scope check;
    if(group_member) r[0]=GI_GROUP_MARK;
    r[2]=bus_get_address(); r[3]=scope.gateway; r[4]=scope.target;
    fw_put(r+5,scope.session); fw_put(r+9,fw_crc(r,9));
    if(eeprom_read_byte(GI_RECORD)!=0xff) {
        eeprom_write_byte(GI_RECORD,0xff);
        if(eeprom_read_byte(GI_RECORD)!=0xff) { fault=1; return; }
    }
    eeprom_write_block(r+1,GI_RECORD+1,sizeof r-1);
    eeprom_write_byte(GI_RECORD,r[0]);
    if(!gi_load_hold(&check,r[2],&selected) || selected!=group_member || !wmv_same_update(check,scope) ||
       eeprom_read_byte(GI_ADMISSION)!=0xff || eeprom_read_byte(GI_STAGE)!=0xff) fault=1;
}

static uint8_t report(wmv_update_scope local,uint8_t cmd)
{
    wmv_message reply;
    uint8_t value=cmd==WMV_IDENTIFIED ? OPENASC_GENERAL_IO : local.target;
    local.target=bus_get_address();
    if(cmd==WMV_APP_READY) {
        uint8_t header[FW_HEADER],i;
        for(i=0;i<FW_HEADER;i++) header[i]=boot_flash_byte(fw_limit(OPENASC_GENERAL_IO)+i);
        if(!fw_header_valid(header,OPENASC_GENERAL_IO)) return 0;
        if(!announced && !save_stage(GI_ANNOUNCED)) return 0;
        gi_app_ready(&reply,local,header);
    } else gi_reply(&reply,local,cmd,value);
    return bus_add_tx_message(local.target,local.gateway,0,cmd,reply.length,reply.data)==WMV_OK;
}

static uint8_t stage_valid(uint8_t stage,uint8_t target)
{
    uint8_t admission=eeprom_read_byte(GI_ADMISSION);
    if(!target && admission!=0xff) return 0;
    switch(stage) {
    case 0xff: return admission==0xff || admission==GI_START || admission==GI_DONE;
    case GI_ANNOUNCED: return target && admission==GI_DONE;
    case GI_REPLAYED: return !target || admission==GI_DONE;
    case GI_RELEASED: return admission==0xff || admission==GI_DONE;
    default: return 0;
    }
}

static void resume_hold(uint8_t address)
{
    uint8_t stage=eeprom_read_byte(GI_STAGE);
    uint8_t saved_address=stage==GI_RELEASED ? eeprom_read_byte(GI_RECORD+2) : address;
    if(!gi_load_hold(&scope,saved_address,&group_member) ||
       !stage_valid(stage,group_member || scope.target==saved_address))
        fault=1;
    if(!fault && stage==GI_RELEASED) {
        if(saved_address==address) released=scope;
        group_member=0;
        memset(&scope,0,sizeof scope);
        return;
    }
    stop_board();
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
    driver_hold_resume();
#endif
    restoring=stage==GI_REPLAYED;
    announced=stage==GI_ANNOUNCED || restoring;
    if(!fault) OPENASC_ATOMIC { if(!wmv_hold_begin(&bus_instance,scope)) fault=1; }
}

static uint8_t target_role_valid(uint8_t address)
{
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
    if(address==1)
        return bus_is_master() && bus_get_device_count()==DEF_NR_DEVICES && boot_master_installed();
#endif
    return address>1 && !bus_is_master();
}

static uint8_t loader_ready(void)
{
    return group_member ? boot_group_installed(OPENASC_GENERAL_IO) : boot_installed(OPENASC_GENERAL_IO);
}

uint8_t gi_hold_active(void)
{
    return fault || scope.session!=0;
}

uint8_t gi_app_poll(const wmv_message *m)
{
    uint8_t address=bus_get_address(),target,permit=0,selected=0;
    if(!initialized) {
        /* The asynchronous configuration writer owns the EEPROM registers
         * until it disables its ready interrupt. Retry from the idle loop. */
        if((EECR&(1u<<EERIE)) || !eeprom_is_ready()) return 1;
        initialized=1;
        if(eeprom_read_byte(GI_RECORD)!=0xff) resume_hold(address);
    }
    if(fault) return 1;
    if(!m) return 0;
    if((EECR&(1u<<EERIE)) || !eeprom_is_ready())
        return scope.session || m->cmd==WMV_HOLD_ALL;
    if(m->cmd==WMV_HOLD_ALL && m->length>=2 && m->data[1]==GW_GROUP_TARGET) {
        /* A short single-target HOLD must never create a group session.
         * Repeated HOLDs cannot promote an unselected station member. */
        if(!gi_group_hold_valid(m)) return 1;
        selected=gi_group_selected(m,address);
        if((scope.session && selected!=group_member) ||
           (selected && (m->data[6]!=OPENASC_GENERAL_IO || !target_role_valid(address) ||
                         !boot_group_installed(OPENASC_GENERAL_IO)))) return 1;
    } else if(!gi_control_valid(m)) return scope.session!=0;
    if(!scope.session && !m->to_addr &&
       m->from_addr && m->from_addr!=255 && m->from_addr!=address &&
       m->data[1] && m->data[1]!=m->from_addr && bus_allowed_to_send()) {
        wmv_update_scope incoming={fw_get(m->data+2),m->from_addr,m->data[1]};
        /* Missing every HOLD leaves no state to undo. Acknowledge the
         * cancellation without changing this board's last release receipt. */
        if(m->cmd==WMV_CANCEL_HOLD) { report(incoming,WMV_RELEASED); return 1; }
        if(wmv_same_update(released,incoming)) {
            if(m->cmd==WMV_RELEASE_ALL) report(released,WMV_RELEASED);
            return 1;
        }
        if(m->cmd!=WMV_HOLD_ALL) return 0;
        scope=incoming; group_member=selected;
        OPENASC_ATOMIC { if(!wmv_hold_begin(&bus_instance,scope)) fault=1; }
        stop_board();
        if(fault) return 1;
        persist();
    }
    if(!scope.session) return 0;
    /* While held no normal application request is dispatched, even if a
     * foreign command was buffered by the application before the hold. */
    if(fault || m->from_addr!=scope.gateway ||
       fw_get(m->data+2)!=scope.session || !bus_allowed_to_send()) return 1;
    target=group_member || address==scope.target;
    if(!m->to_addr && m->data[1]==scope.target) {
        if(m->cmd==WMV_HOLD_ALL && safe(target) && !bus_check_critical_cmd_state() && bus_tx_idle()) {
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
            if(!driver_hold_capture(scope)) return 1;
#endif
            if(report(scope,WMV_HELD)) reported=1;
        } else if(m->cmd==WMV_RESTORE && (!target || announced) && safe(target) && bus_tx_idle()) {
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
            if(!driver_hold_restore(scope)) return 1;
#endif
            if(!restoring && !save_stage(GI_REPLAYED)) return 1;
            restoring=1;
            report(scope,WMV_REPLAYED);
        } else if(((m->cmd==WMV_RELEASE_ALL && restoring) ||
                  (m->cmd==WMV_CANCEL_HOLD && !restoring && eeprom_read_byte(GI_ADMISSION)==0xff)) &&
                  safe(0)) {
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
            /* The driver may have rebooted since REPLAYED or even before
             * admission. Validate the snapshot and wait for contacts to settle
             * on both paths. A never-frozen, busy driver has no snapshot. */
            if(driver_frozen && !driver_hold_restore(scope)) return 1;
#endif
            OPENASC_ATOMIC { permit=wmv_hold_end(&bus_instance,scope); }
            if(permit) {
                if(!save_stage(GI_RELEASED)) return 1;
#if OPENASC_GENERAL_IO == FW_DRIVER_V2
                driver_hold_end();
#elif OPENASC_GENERAL_IO == FW_GENIO_PA
                pa_hold_end();
#elif FW_IS_SERIAL(OPENASC_GENERAL_IO)
                if(!serial_rotator_hold_end()) { fault=1; return 1; }
#elif !FW_IS_PICKUP(OPENASC_GENERAL_IO)
                if(!rotator_hold_end()) { fault=1; return 1; }
#endif
                released=scope; memset(&scope,0,sizeof scope); reported=announced=restoring=group_member=0;
                report(released,WMV_RELEASED);
            }
        }
    } else if(target && m->to_addr==address && m->cmd==WMV_IDENTIFY) {
        if(reported && target_role_valid(address) && safe(1) && loader_ready())
            report(scope,WMV_IDENTIFIED);
    } else if(target && m->to_addr==address && m->data[1]==OPENASC_GENERAL_IO) {
        if(m->cmd==WMV_RUN_IMAGE && safe(1) && eeprom_read_byte(GI_ADMISSION)==GI_DONE) {
            if(report(scope,WMV_APP_READY)) announced=1;
        }
        if(m->cmd==WMV_ENTER_BOOT && reported && !restoring && target_role_valid(address) &&
           safe(1) && bus_tx_idle() && loader_ready()) {
            uint8_t admission=eeprom_read_byte(GI_ADMISSION);
            if(admission==0xff) eeprom_write_byte(GI_ADMISSION,GI_START);
            if(eeprom_read_byte(GI_ADMISSION)!=GI_START || !safe(1)) return 1;
            /* A SYNC or PING can start while EEPROM commits admission.
             * Leave it intact and wait for the next directed ENTER. */
            OPENASC_ATOMIC {
                if(bus_tx_idle()) {
                    BOOT_MAIL[0]=GI_START;
                    wdt_enable(WDTO_15MS);
                    for(;;) {}
                }
            }
        }
    }
    return 1;
}
