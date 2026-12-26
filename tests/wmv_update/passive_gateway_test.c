/* SPDX-License-Identifier: GPL-3.0-or-later
 * Real gateway, pickup discovery, transport and hold. Simulate only the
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

enum { PANEL=4, METER=19, FIRST=12, SLOTS=25 };
static uint8_t ee[16],releases;
static gw_state gw;
static wmv_bus panel;
static uint32_t now;

static uint8_t *offset(const void *p,size_t n)
{
    uintptr_t index=(uintptr_t)p-(E2END-15);
    assert(index<sizeof ee && n<=sizeof ee-index);
    return ee+index;
}
uint8_t eeprom_read_byte(const uint8_t *p) { return *offset(p,1); }
void eeprom_update_byte(uint8_t *p,uint8_t v) { *offset(p,1)=v; }
void eeprom_read_block(void *dst,const void *src,size_t n) { memcpy(dst,offset(src,n),n); }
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

static void reset_pickup(void)
{
    memset(&bus_instance,0,sizeof bus_instance);
    bus_set_address(METER); bus_init();
    bus_instance.device_count=SLOTS;
    bus_instance.synchronized=bus_instance.slot_active=1;
    passive_hold_init();
}

static void pickup(const wmv_message *m)
{
    wmv_message rx;
    transmit(&panel,&bus_instance);
    if(bus_check_rx_status(&rx)) passive_hold_receive(&rx);
    if(m->to_addr || m->cmd==WMV_FRAGMENT || m->cmd==WMV_COMMIT_PAGE) {
        assert(passive_hold_active() && !bus_instance.tx_count);
        return;
    }
    transmit(&bus_instance,&panel);
    assert(wmv_receive(&panel,&rx) && rx.from_addr==METER && rx.to_addr==PANEL);
    if(m->cmd==WMV_DISCOVER || m->cmd==WMV_GROUP_PROBE) {
        assert(rx.cmd==WMV_UNIT_INFO && rx.data[5]==DEVICE_ID_POWERMETER_PICKUP && !rx.data[6]);
        assert(rx.data[7]==(UNIT_HOLD|(m->cmd==WMV_GROUP_PROBE ? UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED : 0)));
    } else {
        assert(gi_control_valid(&rx) && rx.data[1]==gw.saved.id.target);
        assert(rx.cmd==(m->cmd==WMV_HOLD_ALL ? WMV_HELD :
                        m->cmd==WMV_RESTORE ? WMV_REPLAYED : WMV_RELEASED));
        /* No new HOLD is sent after replay. Recover both the outstanding
         * release and a lost first RELEASED reply across pickup resets. */
        if(rx.cmd==WMV_RELEASED) ++releases;
        if(rx.cmd==WMV_REPLAYED || releases==1) reset_pickup();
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
        if(m->cmd==WMV_GROUP_PROBE) r.data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED|UNIT_GROUP_LOADER;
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

static void run(uint8_t group)
{
    uint8_t p[44]={FW_BUS_VERSION},out[GW_REPLY],n=group ? 19 : 16;
    p[1]=group ? GW_OPEN_GROUP : GW_OPEN;
    fw_put(p+2,42+group); p[6]=group ? GW_GROUP_TARGET : FIRST; p[7]=FW_DRIVER_V2;
    fw_put(p+8,FW_PAGE); fw_put(p+12,0x76543210);
    if(group) gw_set_mask(p+16,gw_target_bit(FIRST)|gw_target_bit(FIRST+1));
    p[n++]=PANEL; p[n++]=METER; p[n++]=FIRST;
    if(group) p[n++]=FIRST+1;
    releases=0;
    for(now=0;now<15000;now+=5) {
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
            pickup(&m);
            driver(&m,FIRST);
            if(group) driver(&m,FIRST+1);
        }
    }
    assert(gw.phase==GW_DONE && out[12]==out[11] && !out[15] && releases>=3);
    assert(!passive_hold_active());
}

int main(void)
{
    memset(ee,0xff,sizeof ee);
    assert(wmv_init(&panel,PANEL,0,0));
    panel.device_count=SLOTS;
    panel.synchronized=panel.slot_active=1;
    reset_pickup();
    run(0); run(1);
    puts("Pickup with gateway: individual and group transfers, reset and lost release reply passed");
    return 0;
}
