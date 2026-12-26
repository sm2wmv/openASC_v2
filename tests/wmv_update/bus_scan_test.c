/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "front_panel/bus_scan.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/bus_ping.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/compatibility.h"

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

static void check_queries(void)
{
    uint8_t i,p[SCAN_REQUEST]={FW_BUS_VERSION,SCAN_START_CHECK};
    wmv_message q={2,0,0,0,WMV_QUERY_VERSION,4,{0}},rx;
    const uint8_t rev=wmv_compat_revision(1,FW_FRONT);
    bus_init();
    assert(usb(SCAN_START_CHECK,0,0,0)==SCAN_OFFLINE);
    bus_instance.synchronized=1; bus_instance.device_count=250;
    bus_instance.stats.sync_losses=0xabcd;
    assert(usb(SCAN_START_CHECK,0,0,1)==SCAN_HELD && !bus_instance.tx_count);
    assert(!gw_index(out+SCAN_REVISION_OFFSET));
    fw_put(p+2,nonce); p[6]=1; fw_put(p+7,fw_crc(p,7));
    scan_request(p,sizeof p,out,0,0);
    assert(out[1]==SCAN_INVALID && !bus_instance.tx_count);
    p[6]=0; /* now the CRC is stale */
    scan_request(p,sizeof p,out,0,0);
    assert(out[1]==SCAN_INVALID && !bus_instance.tx_count);
    assert(usb(SCAN_START_CHECK,0,0,0)==SCAN_LISTENING);
    for(i=0;i<4;i++) {
        scan_poll(i*750u,0); scan_poll(i*750u+749u,0);
        assert(bus_instance.tx_count==i+1);
        assert(bus_instance.tx[i].cmd==((i&1) ? WMV_QUERY_VERSION : WMV_DISCOVER));
        assert(!bus_instance.tx[i].flags && !bus_instance.tx[i].to_addr &&
               bus_instance.tx[i].length==4 && fw_get(bus_instance.tx[i].data)==nonce);
    }
    assert(usb(SCAN_READ,0,3100,0)==SCAN_INVALID);
    assert(usb(SCAN_READ_CHECK,0,3500,0)==SCAN_READY && out[9]==1 && !out[10]);
    assert(rev && out[33]==rev && !out[34]);

    /* No unicast, ACK-requested, empty nonce or malformed replies. */
    bus_instance.tx_count=0;
    assert(wmv_discovery_reply(&q) && !bus_instance.tx_count);
    fw_put(q.data,nonce);
    q.flags=WMV_ACK_REQUEST; assert(wmv_discovery_reply(&q) && !bus_instance.tx_count);
    q.flags=0; q.to_addr=4; assert(wmv_discovery_reply(&q) && !bus_instance.tx_count);
    q.to_addr=0; q.length=5; assert(wmv_discovery_reply(&q) && !bus_instance.tx_count);
    assert(bus_add_rx_message(2,0,0,WMV_DISCOVER,4,q.data)==WMV_OK);
    assert(!bus_check_rx_status(&rx));
    assert(bus_add_rx_message(2,0,0,WMV_QUERY_VERSION,4,q.data)==WMV_OK);
    assert(!bus_check_rx_status(&rx) && bus_instance.tx_count==2);
    assert(bus_instance.tx[0].length==12 && bus_instance.tx[1].length==13);
    assert(bus_instance.tx[1].cmd==WMV_UNIT_INFO && bus_instance.tx[1].to_addr==2 &&
           !bus_instance.tx[1].flags && !memcmp(bus_instance.tx[0].data,bus_instance.tx[1].data,12) &&
           bus_instance.tx[1].data[12]==rev);

    assert(usb(SCAN_START_CHECK,0,4000,0)==SCAN_LISTENING);
    scan_poll(4750,1);
    assert(usb(SCAN_READ_CHECK,0,5000,0)==SCAN_READY && (out[10]&SCAN_CHANGED));
    assert(usb(SCAN_START_CHECK,0,6000,0)==SCAN_LISTENING);
    bus_instance.tx_count=BUS_TX_QUEUE_SIZE-1;
    scan_poll(6750,0);
    assert(usb(SCAN_READ_CHECK,0,9500,0)==SCAN_READY && (out[10]&SCAN_INCOMPLETE));
}

static void check_revisions(void)
{
    uint8_t i;
    wmv_message info={222,4,0,0,WMV_UNIT_INFO,13,{0,0,0,0,222,6,0,0,0,0,0,0,7}};
    wmv_message ping={12,0,0,0,2,1,{2}};
    bus_init();
    bus_instance.synchronized=1; bus_instance.device_count=250;
    bus_instance.stats.sync_losses=0xabcd;
    bus_ping_new_stamp(12,2,0,NULL);
    bus_ping_new_stamp(20,1,0,NULL);
    assert(usb(SCAN_START_CHECK,0,0,0)==SCAN_LISTENING);
    scan_poll(750,0);
    scan_observe(&info); /* stale nonce */
    fw_put(info.data,nonce);
    info.to_addr=6; scan_observe(&info);
    info.to_addr=4; info.flags=1; scan_observe(&info);
    info.flags=0; info.length=14; scan_observe(&info);
    info.length=13; info.data[4]=223; scan_observe(&info);
    info.data[4]=222; info.data[7]=UNIT_LOCAL; scan_observe(&info);
    assert(usb(SCAN_READ_CHECK,0,850,0)==SCAN_LISTENING && out[9]==3 && !out[33] && !out[34]);
    info.data[7]=0; scan_observe(&info); scan_observe(&info);
    info.length=12; scan_observe(&info); /* delayed ordinary reply */
    info.from_addr=info.data[4]=20; info.data[5]=1; info.data[6]=FW_FRONT;
    scan_observe(&info); /* earlier WMV2 peer, no revision */
    info.from_addr=info.data[4]=12; info.data[5]=2; info.data[6]=FW_DRIVER_V2;
    info.data[7]=UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE;
    fw_put(info.data+8,UINT32_C(0xdeadbeef));
    scan_observe(&info);
    info.length=13; info.data[12]=9; scan_observe(&info); scan_observe(&ping);
    scan_poll(1500,0); scan_poll(2250,0);
    assert(usb(SCAN_READ_CHECK,0,3500,0)==SCAN_READY && out[9]==4 && !out[10]);
    assert(out[19]==12 && out[34]==9 && fw_get(out+23)==UINT32_C(0xdeadbeef));
    info.data[12]=5; scan_observe(&info); /* frozen snapshot */
    assert(usb(SCAN_READ_CHECK,0,3550,0)==SCAN_READY && out[34]==9);
    assert(usb(SCAN_READ_CHECK,2,3600,0)==SCAN_READY && out[11]==20 && !out[33] &&
           (out[14]&UNIT_INFO) && out[19]==222 && out[34]==7 && !(out[22]&UNIT_CONFLICT));

    /* Conflicting revisions and mismatched identities must not yield a
     * usable revision even when a duplicate answer restores the first one. */
    assert(usb(SCAN_START_CHECK,0,4000,0)==SCAN_LISTENING);
    scan_poll(4750,0);
    scan_observe(&info); info.data[12]=0; scan_observe(&info);
    info.data[12]=5; scan_observe(&info);
    info.from_addr=info.data[4]=20; info.data[5]=1; info.data[6]=FW_FRONT;
    scan_observe(&info); info.length=12; info.data[8]++; scan_observe(&info);
    assert(usb(SCAN_READ_CHECK,0,7500,0)==SCAN_READY && (out[22]&UNIT_CONFLICT) && !out[34]);
    assert(usb(SCAN_READ_CHECK,2,7550,0)==SCAN_READY && (out[14]&UNIT_CONFLICT) && !out[33]);

    /* A fresh scan clears revisions even if an address remains cached. */
    assert(usb(SCAN_START_CHECK,0,8000,0)==SCAN_LISTENING);
    scan_poll(8750,0);
    assert(usb(SCAN_READ_CHECK,0,11500,0)==SCAN_READY && out[19]==12 && !out[22] && !out[34]);
    assert(usb(SCAN_START,0,12000,0)==SCAN_LISTENING);
    info.length=13; scan_observe(&info);
    assert(usb(SCAN_READ_CHECK,0,12100,0)==SCAN_INVALID);
    assert(usb(SCAN_READ,2,15500,0)==SCAN_READY && !out[14] && gw_index(out+33)==0xabcd);

    /* Verify every bitmap byte and the final full page on a busy bus. */
    bus_init();
    bus_instance.synchronized=1; bus_instance.device_count=250;
    assert(usb(SCAN_START_CHECK,0,16000,0)==SCAN_LISTENING);
    scan_poll(16750,0);
    for(i=1;i<=SCAN_CAPACITY;i++) {
        info.from_addr=info.data[4]=100+i; info.data[12]=i;
        scan_observe(&info); scan_observe(&info);
    }
    assert(usb(SCAN_READ_CHECK,24,19500,0)==SCAN_READY && out[9]==SCAN_CAPACITY &&
           (out[10]&SCAN_OVERFLOW) && out[11]==124 && out[19]==125 && out[33]==24 && out[34]==25);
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
    check_queries();
    check_revisions();
    puts("WMV2 discovery: mixed revisions, sparse peers, nonce, hold, cache, paging and overflow passed");
    return 0;
}
