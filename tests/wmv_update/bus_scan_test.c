/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "front_panel/bus_scan.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/bus_ping.h"
#include "wmv_bus/bus.h"

void bus_port_init(void) {}
void bus_port_poll(void) {}
static uint8_t out[SCAN_REPLY];
static const uint32_t nonce=UINT32_C(0xfdfefc08);

static uint8_t usb(uint8_t op,uint8_t cursor,uint32_t now,uint8_t locked)
{
    uint8_t p[SCAN_REQUEST]={FW_BUS_VERSION,op};
    fw_put(p+2,nonce); p[6]=cursor;
    fw_put(p+7,fw_crc(p,7));
    scan_request(p,sizeof p,out,now,locked);
    assert(fw_get(out+35)==fw_crc(out,35) && fw_get(out+2)==nonce && out[8]==cursor);
    return out[1];
}
int main(void)
{
    uint8_t i;
    uint32_t start=UINT32_MAX-100;
    wmv_message info={222,4,0,0,WMV_UNIT_INFO,12,{0,0,0,0,222,6,0,0}},rx;
    wmv_message ping={12,0,0,0,2,1,{2}};
    bus_set_address(4); bus_init();
    assert(usb(SCAN_START,0,0,0)==SCAN_OFFLINE);
    bus_instance.synchronized=1; bus_instance.device_count=250;
    bus_ping_new_stamp(12,2,0,NULL);
    bus_ping_new_stamp(20,1,0,NULL);
    assert(usb(SCAN_START,0,0,1)==SCAN_HELD && !bus_instance.tx_count);
    assert(usb(SCAN_START,0,start,0)==SCAN_LISTENING && out[9]==3);
    assert(bus_instance.tx_count==1 && bus_instance.tx[0].cmd==WMV_DISCOVER);
    scan_observe(&info);
    assert(usb(SCAN_READ,0,100,0)==SCAN_LISTENING && out[9]==3);
    fw_put(info.data,nonce);
    scan_observe(&info); scan_observe(&info); scan_observe(&ping);
    assert(usb(SCAN_READ,0,1500,0)==SCAN_LISTENING && bus_instance.tx_count==2);
    bus_instance.stats.bad_checksum=600;
    assert(usb(SCAN_READ,0,3400,0)==SCAN_READY && out[9]==4 && !out[10]);
    assert(out[11]==4 && (out[14]&UNIT_LOCAL) && out[19]==12 && out[22]==UNIT_FRESH);
    assert(gw_index(out+27)==600);
    ping.from_addr=16; scan_observe(&ping);
    assert(usb(SCAN_READ,2,4000,0)==SCAN_READY && out[9]==4);
    assert(out[11]==20 && !out[14] && out[19]==222 && (out[22]&UNIT_INFO));
    assert(usb(SCAN_READ,4,4000,0)==SCAN_INVALID);
    assert(usb(SCAN_START,0,5000,0)==SCAN_LISTENING);
    scan_observe(&info); info.data[6]=FW_DRIVER_V2; scan_observe(&info);
    for(i=30;i<70;i++) { ping.from_addr=i; scan_observe(&ping); }
    assert(usb(SCAN_READ,2,9000,0)==SCAN_READY && (out[10]&SCAN_OVERFLOW) &&
           out[9]==SCAN_CAPACITY && (out[22]&UNIT_CONFLICT));
    assert(usb(SCAN_START,0,10000,0)==SCAN_LISTENING);
    bus_instance.device_count=20;
    assert(usb(SCAN_READ,0,10100,0)==SCAN_READY && (out[10]&SCAN_CHANGED));
    bus_instance.tx_count=bus_instance.tx_head=0;
    assert(bus_add_rx_message(2,0,0,WMV_DISCOVER,4,info.data)==WMV_OK);
    assert(!bus_check_rx_status(&rx) && !bus_instance.rx_count && bus_instance.tx_count==1);
    assert(bus_instance.tx[0].cmd==WMV_UNIT_INFO && bus_instance.tx[0].to_addr==2 &&
           fw_get(bus_instance.tx[0].data)==nonce && bus_instance.tx[0].data[4]==4);
    puts("WMV2 discovery: sparse peers, nonce, held/offline, duplicate, cache, paging and overflow passed");
    return 0;
}
