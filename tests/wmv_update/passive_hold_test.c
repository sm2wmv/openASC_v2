/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <avr/eeprom.h>
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/bus_commands.h"
#include "wmv_bus/discovery.h"
#include "wmv_bus/passive_hold.h"
#include "wmv_bus/update_frames.h"
#include "wmv_bus/compatibility.h"

#ifdef OPENASC_RS232_BENCH
enum { LOCAL=10, FAMILY=DEVICE_ID_ROTATOR_UNIT };
#else
#ifdef DEVICE_TYPE_POWERMETER_PICKUP_V2
#include "powermeter/sensor_unit_v2/main.h"
enum { LOCAL=1, FAMILY=DEVICE_ID_POWERMETER_PICKUP };
#else
#include "powermeter/sensor_unit/main.h"
enum { LOCAL=16, FAMILY=DEVICE_ID_POWERMETER_PICKUP };
#endif
#include "powermeter/telemetry.h"
#endif

static uint8_t ee[16],fail;
static unsigned writes;
static uint8_t *cell(const void *p,size_t n)
{
    uintptr_t offset=(uintptr_t)p-(E2END-15);
    assert(offset<sizeof ee && n<=sizeof ee-offset);
    return ee+offset;
}
uint8_t eeprom_read_byte(const uint8_t *p) { return *cell(p,1); }
void eeprom_update_byte(uint8_t *p,uint8_t v)
{
    if(!fail && *cell(p,1)!=v) { *cell(p,1)=v; ++writes; }
}
void eeprom_read_block(void *dst,const void *p,size_t n) { memcpy(dst,cell(p,n),n); }
void bus_port_init(void) {}
void bus_port_poll(void) {}

static void restart(void)
{
    memset(&bus_instance,0,sizeof bus_instance);
    bus_set_address(LOCAL); bus_init(); bus_set_is_master(LOCAL==1,25);
    passive_hold_init();
    bus_instance.synchronized=1; bus_instance.device_count=25;
}

static wmv_message take(uint8_t cmd)
{
    wmv_message r=bus_instance.tx[bus_instance.tx_head];
    assert(bus_instance.tx_count==1 && r.cmd==cmd && r.from_addr==LOCAL);
    assert(wmv_cancel_tx_head(&bus_instance));
    return r;
}

static void probe(uint8_t cmd,uint8_t available)
{
    wmv_message m={0},r;
    m.cmd=cmd; m.from_addr=4; m.length=4; fw_put(m.data,123);
    assert(wmv_discovery_reply(&m));
    r=take(WMV_UNIT_INFO);
    assert(r.to_addr==4 && fw_get(r.data)==123 && r.data[4]==LOCAL && r.data[5]==FAMILY);
    assert(!r.data[6] && !fw_get(r.data+8));
    assert(r.data[7]==((LOCAL==1 ? UNIT_MASTER : 0) |
           (available ? UNIT_HOLD | (cmd==WMV_GROUP_PROBE ? UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED : 0) : 0)));
    if(cmd==WMV_QUERY_VERSION) assert(r.length==13 && r.data[12]==wmv_compat_revision(FAMILY,0));
}

static void control(wmv_update_scope id,uint8_t cmd,uint8_t expected)
{
    wmv_message m={0};
    wmv_control(&m,id,0,cmd,id.target);
    passive_hold_receive(&m);
    if(expected) {
        wmv_message r=take(expected);
        assert(gi_control_valid(&r) && r.to_addr==id.gateway && r.data[1]==id.target &&
               fw_get(r.data+2)==id.session);
    } else assert(!bus_instance.tx_count);
}

static void check_traffic(uint8_t held)
{
    uint8_t type=FAMILY;
    assert(bus_add_tx_message(LOCAL,0,0,BUS_CMD_PING,1,&type)==WMV_OK);
    take(BUS_CMD_PING);
    assert(passive_hold_active()==held);
#ifdef OPENASC_RS232_BENCH
    /* Neither the transport handshake nor a directed move gets a reply. */
    wmv_message m={0};
    uint8_t i,n,frame[WMV_FRAME_MAX];
    m.from_addr=4; m.to_addr=LOCAL; m.flags=3; m.length=3;
    m.cmd=BUS_CMD_ROTATOR_SET_ANGLE;
    wmv_prepare(&m); n=wmv_encode(&m,frame); assert(n);
    for(i=0;i<n;++i) wmv_rx_byte(&bus_instance,frame[i]);
    assert(!bus_instance.rx_count && !bus_instance.reply_count);
#else
    MeterTelemetry t={2000,0,0,1};
    struct_status reading={.curr_fwd_power=50,.curr_ref_power=1,.curr_vswr=1.3,.peak_fwd_power=100};
    meter_telemetry_sample(&t,50,reading.peak_fwd_power);
    assert(meter_telemetry_send(&t,1,&reading)==!held);
    assert(reading.peak_fwd_power==0); /* Never replay a peak after maintenance. */
    if(held) assert(!bus_instance.tx_count && t.transmit_ticks==2000 && t.valid);
    else take(BUS_CMD_POWERMETER_STATUS);
#endif
}

int main(void)
{
    wmv_update_scope id={15,4,2},other={16,4,2},g={17,4,GW_GROUP_TARGET};
    wmv_message m={0};
    unsigned committed;
    memset(ee,0xff,sizeof ee); restart();
    probe(WMV_DISCOVER,1); probe(WMV_GROUP_PROBE,1); probe(WMV_QUERY_VERSION,1);
    check_traffic(0);
    control(id,WMV_RESTORE,0); control(id,WMV_RELEASE_ALL,0);
    control(id,WMV_CANCEL_HOLD,WMV_RELEASED);
    control((wmv_update_scope){15,4,LOCAL},WMV_HOLD_ALL,0);
    control((wmv_update_scope){15,LOCAL,3},WMV_HOLD_ALL,0);
    control(g,WMV_HOLD_ALL,0);
    wmv_control(&m,id,0,WMV_HOLD_ALL,id.target); m.data[6]^=1;
    passive_hold_receive(&m);
    wmv_group_hold(&m,g,FW_GENIO_SJ2W,gw_target_bit(11)|gw_target_bit(LOCAL));
    passive_hold_receive(&m);
    assert(!writes && !bus_instance.tx_count && !passive_hold_active());
    control(id,WMV_HOLD_ALL,WMV_HELD); committed=writes;
    restart(); check_traffic(1);
    control(id,WMV_HOLD_ALL,WMV_HELD);
    control(other,WMV_HOLD_ALL,0); control(other,WMV_CANCEL_HOLD,0);
    control(id,WMV_RELEASE_ALL,0); control(other,WMV_RESTORE,0);
    control(id,WMV_ENTER_BOOT,0);
    assert(writes==committed && passive_hold_active());
    control(id,WMV_CANCEL_HOLD,WMV_RELEASED);
    restart(); check_traffic(0);
    control(id,WMV_HOLD_ALL,0);
    wmv_group_hold(&m,g,FW_DRIVER_V2,3);
    passive_hold_receive(&m); take(WMV_HELD);
    wmv_group_hold(&m,g,FW_DRIVER_V2,5);
    passive_hold_receive(&m); assert(!bus_instance.tx_count);
    control(g,WMV_RESTORE,WMV_REPLAYED);
    restart(); control(g,WMV_CANCEL_HOLD,0);
    bus_instance.synchronized=0; control(g,WMV_RELEASE_ALL,0);
    bus_instance.synchronized=1; bus_instance.occupied=1; control(g,WMV_RELEASE_ALL,0);
    bus_instance.occupied=0; assert(passive_hold_active());
    control(g,WMV_RELEASE_ALL,WMV_RELEASED);
    restart(); control(g,WMV_RELEASE_ALL,WMV_RELEASED);
    check_traffic(0);
    if(LOCAL!=1) {
        wmv_update_scope master={18,4,1};
        control(master,WMV_HOLD_ALL,WMV_HELD);
        control(master,WMV_CANCEL_HOLD,WMV_RELEASED);
        g.session=19;
        wmv_group_hold(&m,g,FW_DRIVER_V2,GW_DRIVER_MASTER|gw_target_bit(2));
        passive_hold_receive(&m); take(WMV_HELD);
        restart(); check_traffic(1);
        control(g,WMV_CANCEL_HOLD,WMV_RELEASED);
    }
    ee[6]^=1; restart(); probe(WMV_GROUP_PROBE,0);
    control(other,WMV_HOLD_ALL,0);
    memset(ee,0xff,sizeof ee); restart(); fail=1;
    control(other,WMV_HOLD_ALL,0); assert(!passive_hold_available());
    puts("Passive hold, capability, traffic and recovery checks passed");
    return 0;
}
