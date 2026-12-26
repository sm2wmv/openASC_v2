/* SPDX-License-Identifier: GPL-3.0-or-later
 * Run the panel adapter with the real EEPROM format and WMV hold filter.
 * A simulated cold reset loses every volatile gateway/participant flag.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t ee[16];
#define E2END ((uintptr_t)(ee+15))
static void eeprom_write_block(const void *src,void *dst,size_t n) { memcpy(dst,src,n); }
#include "front_panel/gateway_port.c"

wmv_bus bus_instance;
static uint32_t now;
static wmv_message sent;
static const wmv_update_scope session={1234,4,12};
uint8_t eeprom_read_byte(const uint8_t *p) { return *p; }
void eeprom_update_byte(uint8_t *p,uint8_t v) { *p=v; }
void eeprom_read_block(void *dst,const void *src,size_t n) { memcpy(dst,src,n); }
uint32_t event_queue_time(void) { return now; }
uint8_t bus_get_address(void) { return bus_instance.address; }
uint8_t bus_get_device_count(void) { return 25; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_idle(void) { return 1; }
uint8_t bus_check_critical_cmd_state(void) { return 0; }
uint8_t internal_comm_check_critical_cmd_state(void) { return 0; }
int8_t bus_ping_device_is_present(uint8_t address) { (void)address; return 0; }
uint8_t bus_ping_capacity_exceeded(void) { return 0; }
uint8_t radio_get_ptt_status(void) { return 0; }
uint8_t sequencer_maintenance_idle(void) { return 1; }
uint8_t output_routes_busy(void) { return 0; }
uint8_t computer_interface_is_active(void) { return 1; }
uint8_t main_enter_setup_now(void) { return 1; }
void main_set_inhibit_state(enum enum_inhibit_state value) { assert(value==INHIBIT_NOT_OK_TO_SEND); }
void main_update_ptt_status(void) {}
void main_update_critical_list(void) {}
void sequencer_lock_all(void) {}
void scan_poll(uint32_t time,uint8_t locked) { (void)time; (void)locked; }
void scan_observe(const wmv_message *m) { (void)m; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,
                              uint8_t length,const uint8_t *data)
{
    assert(length<=sizeof sent.data);
    sent.from_addr=from; sent.to_addr=to; sent.flags=flags; sent.cmd=cmd; sent.length=length;
    memcpy(sent.data,data,length);
    assert(wmv_hold_permitted(&bus_instance,&sent));
    return WMV_OK;
}

static void cold_start(uint8_t address)
{
    memset(&state,0,sizeof state);
    memset(&active,0,sizeof active);
    memset(&released,0,sizeof released);
    damaged=restoring=after_reset=0;
    peer_group=0;
    assert(wmv_init(&bus_instance,address,0,0));
    bus_instance.synchronized=1;
    bus_instance.device_count=25;
    gateway_init();
}
static void broadcast(uint8_t cmd,uint8_t reply)
{
    wmv_message m={0};
    wmv_control(&m,session,0,cmd,session.target);
    sent.cmd=0;
    assert(gateway_receive(&m) && sent.cmd==reply);
    if(reply) assert(gi_control_valid(&sent) && sent.from_addr==6 && sent.to_addr==4);
}
static void group_peer(void)
{
    const wmv_update_scope group={1235,4,GW_GROUP_TARGET};
    uint32_t mask=gw_target_bit(12)|gw_target_bit(13);
    wmv_message m={0};
    memset(ee,0xff,sizeof ee);
    cold_start(6);
    wmv_control(&m,group,0,WMV_HOLD_ALL,group.target);
    assert(gateway_receive(&m) && !gateway_locked()); /* no mask */
    wmv_group_hold(&m,group,FW_DRIVER_V2,mask|gw_target_bit(6));
    assert(gateway_receive(&m) && !gateway_locked()); /* cannot program this panel */
    wmv_group_hold(&m,group,FW_DRIVER_V2,mask);
    sent.cmd=0;
    assert(gateway_receive(&m) && sent.cmd==WMV_HELD && gateway_locked());
    cold_start(6);
    assert(panel_target_held(12) && panel_target_held(13) && !panel_target_held(14));
    wmv_group_hold(&m,group,FW_DRIVER_V2,mask|gw_target_bit(14));
    sent.cmd=0;
    assert(gateway_receive(&m) && !sent.cmd && !panel_target_held(14));
    wmv_control(&m,group,0,WMV_RELEASE_ALL,group.target);
    assert(gateway_receive(&m) && !sent.cmd && gateway_locked());
    wmv_control(&m,group,0,WMV_RESTORE,group.target);
    assert(gateway_receive(&m) && sent.cmd==WMV_REPLAYED);
    cold_start(6);
    assert(panel_target_held(13) && !panel_target_held(14));
    wmv_control(&m,group,0,WMV_RELEASE_ALL,group.target);
    assert(gateway_receive(&m) && sent.cmd==WMV_RELEASED && !gateway_locked());
    cold_start(6);
    wmv_group_hold(&m,group,FW_DRIVER_V2,mask);
    assert(gateway_receive(&m) && !gateway_locked());
}
static void open_session(void)
{
    uint8_t request[23]={FW_BUS_VERSION,GW_OPEN},response[GW_REPLY];
    fw_put(request+2,session.session);
    request[6]=session.target; request[7]=FW_DRIVER_V2;
    fw_put(request+8,256);
    request[16]=4; request[17]=6; request[18]=12;
    fw_put(request+19,fw_crc(request,19));
    gateway_usb(request,sizeof request,response);
    assert(response[1]==GW_HOLD && !response[13]);
}
static void discover(uint8_t address)
{
    wmv_message m={0};
    m.from_addr=address; m.to_addr=session.gateway;
    m.cmd=WMV_UNIT_INFO; m.length=4+SCAN_RECORD;
    fw_put(m.data,session.session);
    m.data[4]=address; m.data[5]=address==6 ? DEVICE_ID_MAINBOX : DEVICE_ID_DRIVER_POS;
    m.data[6]=address==6 ? FW_FRONT : FW_DRIVER_V2;
    m.data[7]=UNIT_HOLD|UNIT_LOADER;
    assert(gateway_receive(&m));
}
int main(void)
{
    group_peer();
    memset(ee,0xff,sizeof ee);
    cold_start(6);
    assert(!gateway_locked() && !gateway_record_pending());
    broadcast(WMV_CANCEL_HOLD,WMV_RELEASED);
    broadcast(WMV_HOLD_ALL,WMV_HELD);
    assert(gateway_locked() && gateway_record_pending());
    cold_start(6);
    broadcast(WMV_RELEASE_ALL,0);
    broadcast(WMV_RESTORE,WMV_REPLAYED);
    cold_start(6);
    broadcast(WMV_CANCEL_HOLD,0);
    assert(gateway_locked() && gateway_record_pending());
    broadcast(WMV_RELEASE_ALL,WMV_RELEASED);
    assert(!gateway_locked() && !gateway_record_pending());
    cold_start(6);
    broadcast(WMV_RELEASE_ALL,WMV_RELEASED);
    broadcast(WMV_HOLD_ALL,0);
    assert(!gateway_locked());
    ee[9]^=1;
    cold_start(6);
    assert(gateway_locked() && gateway_record_pending());
    broadcast(WMV_RELEASE_ALL,0);

    memset(ee,0xff,sizeof ee);
    cold_start(4);
    open_session();
    assert(gateway_locked() && !gateway_record_pending());
    gateway_tick();
    assert(sent.cmd==WMV_DISCOVER && !bus_instance.hold.session);
    now+=5001;
    gateway_tick();
    assert(!gateway_locked() && !gateway_record_pending());
    open_session();
    gateway_tick();
    discover(6); discover(12);
    now+=300;
    gateway_tick();
    assert(sent.cmd==WMV_DISCOVER && !gateway_record_pending());
    now+=500;
    gateway_tick();
    assert(gateway_record_pending() && wmv_same_update(bus_instance.hold,session));
    gateway_tick();
    assert(sent.cmd==WMV_HOLD_ALL);
    cold_start(4);
    assert(gateway_locked() && gateway_record_pending());
    open_session();
    gateway_tick();
    assert(sent.cmd==WMV_HOLD_ALL);
    puts("Gateway adapter: volatile discovery, hold, replay and release across cold resets passed");
    return 0;
}
