/* SPDX-License-Identifier: GPL-3.0-or-later
 * Real gateway, bystander discovery, transport and hold. Simulate only the
 * Driver V2 targets and the hardware adapters. */
#include <assert.h>
#include <stdio.h>
#include <avr/eeprom.h>
#include "front_panel/gateway.h"
#include "bootloader/bus_pages.h"
#include "bootloader/scan_protocol.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/passive_hold.h"

#ifdef OPENASC_FINNPA_HOLD
#include "../finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/main.h"
enum { PANEL=7, PEER=BUS_ADDR, FAMILY=DEVICE_ID_AMP_CTRL_BOARD, FIRST=1 };
uint8_t PORTL,PORTD,PORTG,PORTJ,PORTC,PORTE,PINA,PINK,PINE,PING;
unsigned short a2dConvert10bit(unsigned char channel) { return channel ? 300 : 600; }
#else
enum { PANEL=4, PEER=19, FAMILY=DEVICE_ID_POWERMETER_PICKUP, FIRST=12 };
static uint8_t ee[16];
#endif
enum { SLOTS=25 };
static uint8_t releases;
static gw_state gw;
static wmv_bus panel;
static uint32_t now;

#ifndef OPENASC_FINNPA_HOLD
static uint8_t *offset(const void *p,size_t n)
{
    uintptr_t index=(uintptr_t)p-(E2END-15);
    assert(index<sizeof ee && n<=sizeof ee-index);
    return ee+index;
}
uint8_t eeprom_read_byte(const uint8_t *p) { return *offset(p,1); }
void eeprom_update_byte(uint8_t *p,uint8_t v) { *offset(p,1)=v; }
void eeprom_read_block(void *dst,const void *src,size_t n) { memcpy(dst,offset(src,n),n); }
#endif
void bus_port_init(void) {}
void bus_port_poll(void) {}
uint8_t gw_local_safe(void) { return 1; }
uint8_t gw_idle(void) { return !panel.tx_count; }
uint8_t gw_unlisted(const uint8_t *p,uint8_t n) { (void)p; (void)n; return 0; }
uint8_t gw_persist(const gw_record *r)
{
    return r->checkpoint ? wmv_hold_begin(&panel,r->id) : wmv_hold_end(&panel,r->id);
}
uint8_t gw_send(const wmv_message *m) { return wmv_send(&panel,m)==WMV_OK; }

static void transmit(wmv_bus *src,wmv_bus *dst)
{
    uint8_t frame[WMV_FRAME_MAX],i,n=wmv_next_tx(src,frame);
    assert(n);
    for(i=0;i<n;++i) wmv_rx_byte(dst,frame[i]);
    wmv_tx_complete(src);
}

static void reset_peer(void)
{
    memset(&bus_instance,0,sizeof bus_instance);
#ifdef OPENASC_FINNPA_HOLD
    PINA=PINK=PINE=PING=255;
    controller_init();
#endif
    bus_set_address(PEER); bus_init();
    bus_instance.device_count=SLOTS;
    bus_instance.synchronized=bus_instance.slot_active=1;
    passive_hold_init();
}

static void exchange_peer(const wmv_message *m)
{
    wmv_message rx;
    transmit(&panel,&bus_instance);
    if(bus_check_rx_status(&rx)) {
#ifdef OPENASC_FINNPA_HOLD
        bus_parse_message(&rx);
#else
        passive_hold_receive(&rx);
#endif
    }
    if(m->to_addr || m->cmd==WMV_FRAGMENT || m->cmd==WMV_COMMIT_PAGE) {
        assert(passive_hold_active() && !bus_instance.tx_count);
        return;
    }
    transmit(&bus_instance,&panel);
    assert(wmv_receive(&panel,&rx) && rx.from_addr==PEER && rx.to_addr==PANEL);
    if(m->cmd==WMV_DISCOVER || m->cmd==WMV_GROUP_PROBE) {
        assert(rx.cmd==WMV_UNIT_INFO && rx.data[5]==FAMILY && !rx.data[6]);
        assert(rx.data[7]==(UNIT_HOLD|(m->cmd==WMV_GROUP_PROBE ? UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED : 0)));
    } else {
        assert(gi_control_valid(&rx) && rx.data[1]==gw.saved.id.target);
        assert(rx.cmd==(m->cmd==WMV_HOLD_ALL ? WMV_HELD :
                        m->cmd==WMV_RESTORE ? WMV_REPLAYED : WMV_RELEASED));
        /* No new HOLD is sent after replay. Recover both the outstanding
         * release and a lost first RELEASED reply across bystander resets. */
        if(rx.cmd==WMV_RELEASED) ++releases;
        if(rx.cmd==WMV_REPLAYED || releases==1) reset_peer();
        assert(passive_hold_active()==(rx.cmd!=WMV_RELEASED));
        if(releases==1) return;
    }
    gw_receive(&gw,&rx,now);
}

static void driver(const wmv_message *m,uint8_t address)
{
    wmv_update_scope id=gw.saved.id;
    wmv_message r={0};
    if(m->to_addr && m->to_addr!=address) return;
    id.target=address;
    r.from_addr=address; r.to_addr=PANEL;
    switch(m->cmd) {
    case WMV_DISCOVER: case WMV_GROUP_PROBE:
        r.cmd=WMV_UNIT_INFO; r.length=4+SCAN_RECORD;
        memcpy(r.data,m->data,4);
        r.data[4]=address; r.data[5]=DEVICE_ID_DRIVER_POS; r.data[6]=FW_DRIVER_V2;
        r.data[7]=UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
        if(address==1) r.data[7]|=UNIT_MASTER;
        if(m->cmd==WMV_GROUP_PROBE) {
            r.data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED|UNIT_GROUP_LOADER;
            if(address==1) r.data[7]|=UNIT_GROUP_MASTER;
        }
        break;
    case WMV_HOLD_ALL: case WMV_RESTORE: case WMV_RELEASE_ALL:
        gi_reply(&r,id,m->cmd==WMV_HOLD_ALL ? WMV_HELD :
                 m->cmd==WMV_RESTORE ? WMV_REPLAYED : WMV_RELEASED,m->data[1]);
        break;
    case WMV_IDENTIFY: case WMV_ENTER_BOOT:
        gi_reply(&r,id,m->cmd==WMV_IDENTIFY ? WMV_IDENTIFIED : WMV_BOOT_READY,FW_DRIVER_V2);
        break;
    case WMV_BEGIN_IMAGE: case WMV_FINISH_IMAGE:
        r.cmd=WMV_IMAGE_RESULT; r.length=15;
        memcpy(r.data,m->data,11); r.data[5]=m->cmd; r.data[6]=FW_OK;
        fw_put(r.data+11,gi_crc(&r));
        break;
    case WMV_FRAGMENT: return;
    case WMV_COMMIT_PAGE:
        r.cmd=WMV_PAGE_RESULT; r.length=15;
        memcpy(r.data,m->data,6); r.data[6]=WRITTEN; memcpy(r.data+7,m->data+6,4);
        fw_put(r.data+11,fw_crc(r.data,11));
        break;
    case WMV_RUN_IMAGE:
        r.cmd=WMV_APP_READY; r.length=15;
        fw_put(r.data,id.session); r.data[4]=FW_DRIVER_V2;
        gw_set_index(r.data+5,gw.size/2); fw_put(r.data+7,gw.crc);
        fw_put(r.data+11,gi_crc(&r));
        break;
    default: assert(0);
    }
    gw_receive(&gw,&r,now);
}

#ifdef OPENASC_FINNPA_HOLD
/* A powered amplifier must block even a manually submitted update, before
 * the gateway persists a hold or issues a boot command. */
static void check_powered_preflight(void)
{
    uint8_t p[23]={FW_BUS_VERSION,GW_OPEN,41},out[GW_REPLY];
    wmv_message rx,on={PANEL,PEER,0,0,BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,1,{0}};
    unsigned writes=ee_writes;
    bus_parse_message(&on);
    assert(main_status.amp_flags&(1u<<AMP_STATUS_MAINS));
    p[6]=FIRST; p[7]=FW_DRIVER_V2;
    fw_put(p+8,FW_PAGE); fw_put(p+12,0x76543210);
    p[16]=PANEL; p[17]=PEER; p[18]=FIRST;
    fw_put(p+19,fw_crc(p,19));
    gw_request(&gw,PANEL,SLOTS,0,p,sizeof p,out);
    assert(!out[13] && gw_probing(&gw));
    for(now=0;now<=300;now+=300) {
        gw_poll(&gw,now,SLOTS);
        assert(panel.tx_count==1);
        assert(panel.tx[panel.tx_head].cmd==(now ? WMV_GROUP_PROBE : WMV_DISCOVER));
        transmit(&panel,&bus_instance);
        assert(!bus_check_rx_status(&rx));
        transmit(&bus_instance,&panel);
        assert(wmv_receive(&panel,&rx) && rx.cmd==WMV_UNIT_INFO && rx.from_addr==PEER && !rx.data[7]);
        gw_receive(&gw,&rx,now);
    }
    assert(gw.phase==GW_FAILED && gw.error==GW_MISSING && gw.detail==PEER);
    assert(!gw.saved.checkpoint && !passive_hold_active() && ee_writes==writes);
    assert(PORTJ&(1u<<5));
}
#endif

static void run(uint8_t group)
{
    uint8_t p[44]={FW_BUS_VERSION},out[GW_REPLY],n=group ? 19 : 16;
    p[1]=group ? GW_OPEN_GROUP : GW_OPEN;
    fw_put(p+2,42+group); p[6]=group ? GW_GROUP_TARGET : FIRST; p[7]=FW_DRIVER_V2;
    fw_put(p+8,FW_PAGE); fw_put(p+12,0x76543210);
    if(group) gw_set_mask(p+16,gw_profile_bit(FW_DRIVER_V2,FIRST)|gw_profile_bit(FW_DRIVER_V2,FIRST+1));
    p[n++]=PANEL; p[n++]=PEER; p[n++]=FIRST;
    if(group) p[n++]=FIRST+1;
    releases=0;
    for(now=0;now<15000;now+=5) {
#ifdef OPENASC_FINNPA_HOLD
        controller_poll(5,1);
        /* Periodic OFF reports must never be mistaken for hold replies. */
        while(bus_instance.tx_count) {
            wmv_message status;
            transmit(&bus_instance,&panel);
            assert(wmv_receive(&panel,&status) && !status.to_addr &&
                   status.cmd==BUS_CMD_AMPLIFIER_GET_STATUS && status.length==6 &&
                   status.data[2]==AMP_OP_STATUS_OFF);
            gw_receive(&gw,&status,now);
        }
        assert(!main_status.amp_flags && !(PORTJ&0x69) && !(PORTE&0x40));
        assert(!(PORTL&0xfc) && !(PORTD&0x30));
#endif
        fw_put(p+n,fw_crc(p,n));
        gw_request(&gw,PANEL,SLOTS,now,p,n+4,out);
        assert(!out[13] && out[11]==3+group);
        if(out[1]==GW_DONE) break;
        if(releases==1) assert(out[12]==out[11]-1);
        p[1]=out[10] ? GW_DATA : GW_POLL; n=out[10] ? 40 : 6;
        gw_set_index(p+6,gw_index(out+8));
        gw_poll(&gw,now,SLOTS);
        if(panel.tx_count) {
            wmv_message m=panel.tx[panel.tx_head];
            exchange_peer(&m);
            driver(&m,FIRST);
            if(group) driver(&m,FIRST+1);
        }
    }
    assert(gw.phase==GW_DONE && out[12]==out[11] && !out[15] && releases>=3);
    assert(!passive_hold_active());
}

int main(void)
{
#ifdef OPENASC_FINNPA_HOLD
    uint8_t presets[E2END-15];
    ee_legacy();
#else
    memset(ee,0xff,sizeof ee);
#endif
    assert(wmv_init(&panel,PANEL,0,0));
    panel.device_count=SLOTS;
    panel.synchronized=panel.slot_active=1;
    reset_peer();
#ifdef OPENASC_FINNPA_HOLD
    memcpy(presets,ee_bytes,sizeof presets);
    check_powered_preflight();
    reset_peer();
#endif
    run(0); run(1);
#ifdef OPENASC_FINNPA_HOLD
    assert(!memcmp(presets,ee_bytes,sizeof presets));
    puts("FinnPA 13 with gateway 7: Driver 1 alone and with 2, reset and lost release reply passed");
#else
    puts("Pickup with gateway: individual and group transfers, reset and lost release reply passed");
#endif
    return 0;
}
