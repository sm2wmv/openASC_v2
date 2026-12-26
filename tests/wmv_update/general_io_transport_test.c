/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "bootloader/general_io_transport.h"
#include "wmv_bus/protocol.h"
#include "wmv_bus/update_hold.h"

static wmv_bus unit;

static void receive(uint8_t from,uint8_t to,uint8_t cmd,uint8_t flags,uint8_t value,uint8_t damage)
{
    uint8_t bytes[WMV_FRAME_MAX],i,n;
    wmv_message m={0};
    m.from_addr=from; m.to_addr=to; m.cmd=cmd; m.flags=flags;
    m.length=1; m.data[0]=value;
    n=wmv_encode(&m,bytes);
    assert(n==WMV_FRAME_MAX-WMV_PAYLOAD_MAX+1);
    if(damage) bytes[4]^=1;
    for(i=0;i<n;++i) wmv_rx_byte(&unit,bytes[i]);
}

#if OPENASC_GENERAL_IO==FW_DRIVER_V2
static const uint8_t expected_sync[]={0xfe,0xfc,1,0,0,WMV_SYNC,1,25,0xa9,0xcc,0xfd};
static uint8_t frame[WMV_FRAME_MAX];

static void ticks(unsigned n)
{
    while(n--) wmv_tick(&unit);
}

static void expect_sync(unsigned limit)
{
    uint8_t count=0;
    while(limit-- && !count) {
        wmv_tick(&unit);
        count=gi_transport_tx(&unit,frame);
    }
    assert(count==sizeof expected_sync && !memcmp(frame,expected_sync,count));
    assert(unit.transmitting && !unit.synchronized && !gi_transport_can_launch(&unit));
    assert(!gi_transport_ready(&unit) && unit.active_address==4);
}

static void echo(unsigned from,unsigned end)
{
    while(from<end) {
        ++from;
        assert(wmv_rx_byte(&unit,frame[from-1])==(from==sizeof expected_sync));
    }
}

static void master(void)
{
    unsigned i;
    assert(!gi_transport_start(&unit,1,DEF_NR_DEVICES));
    assert(gi_transport_start(&unit,1,4));
    assert(unit.master && unit.device_count==25);
    receive(1,0,WMV_SYNC,0,25,0); /* Stale copy before the first TX. */
    receive(4,1,WMV_ENTER_BOOT,0,1,0);
    assert(!unit.synchronized && !unit.rx_count);
    ticks(4);
    assert(!gi_transport_tx(&unit,frame));
    expect_sync(1);
    receive(2,0,WMV_SYNC,0,25,0); /* Wrong master. */
    receive(1,0,WMV_SYNC,0,26,0); /* Wrong count. */
    receive(1,0,WMV_SYNC,0,25,1); /* CRC failure. */
    wmv_tx_complete(&unit);
    receive(1,0,WMV_SYNC,0,25,0); /* Entire frame after TXC. */
    receive(4,0,WMV_FRAGMENT,0,1,0);
    assert(!unit.synchronized && !unit.rx_count && unit.device_count==25);

    /* A delayed final byte may complete a physical echo after TXC. */
    ticks(WMV_SYNC_TICKS-1);
    assert(!gi_transport_tx(&unit,frame));
    expect_sync(1);
    echo(0,10);
    assert(unit.sync_ready && !unit.synchronized);
    wmv_tx_complete(&unit);
    ticks(2);
    assert(!gi_transport_can_launch(&unit));
    echo(10,11);
    assert(unit.synchronized && unit.phase==0 && gi_transport_can_launch(&unit));

    /* A duplicate cannot rephase a running master. */
    ticks(22);
    receive(1,0,WMV_SYNC,0,25,0);
    assert(unit.synchronized && unit.phase==22);
    receive(2,1,WMV_FRAGMENT,0,9,0);
    assert(!unit.rx_count);
    receive(4,1,WMV_FRAGMENT,0,9,0);
    assert(gi_transport_ready(&unit));
    unit.rx_count=0;
    receive(4,0,WMV_COMMIT_PAGE,0,9,0);
    assert(gi_transport_ready(&unit));
    unit.rx_count=0;

    /* Simulate a foreground flash wait. Only the timer and UART run.
     * Each SYNC still uses our slot and preserves the gateway mailbox. */
    for(i=0;i<8;i++) {
        expect_sync(WMV_SYNC_TICKS+101);
        assert(unit.slot_active);
        echo(0,11);
        assert(unit.synchronized && !gi_transport_can_launch(&unit));
        wmv_tx_complete(&unit);
        assert(gi_transport_can_launch(&unit) && !unit.faults);
    }
    unit.master_age=WMV_SYNC_TICKS-1;
    unit.phase=5;
    unit.tx[0]=(wmv_message){1,4,0,0,WMV_BOOT_READY,1,{9}};
    unit.tx_count=1;
    expect_sync(1);
    assert(unit.tx_count);
    echo(0,8); /* TXC, then both CRC bytes and FD within the grace window. */
    wmv_tx_complete(&unit);
    ticks(1);
    echo(8,11);
    assert(unit.synchronized && !gi_transport_can_launch(&unit));
    ticks(6);
    assert(gi_transport_tx(&unit,frame)==11 && frame[5]==WMV_BOOT_READY);
    assert(!unit.tx_count && !gi_transport_can_launch(&unit));
    wmv_tx_complete(&unit);
    assert(gi_transport_can_launch(&unit));

    /* Expired and broken trailing echoes are never accepted. */
    expect_sync(WMV_SYNC_TICKS+101);
    echo(0,10);
    wmv_tx_complete(&unit);
    ticks(5);
    assert(!unit.sync_ready && !wmv_rx_byte(&unit,0xfd) && !unit.synchronized);
    receive(4,1,WMV_ENTER_BOOT,0,9,0);
    assert(!unit.rx_count);
    expect_sync(WMV_SYNC_TICKS);
    echo(0,10);
    wmv_tx_complete(&unit);
    wmv_rx_error(&unit);
    assert(!wmv_rx_byte(&unit,0xfd) && !unit.synchronized);
    expect_sync(WMV_SYNC_TICKS);
    echo(0,11);
    wmv_tx_complete(&unit);
    assert(unit.synchronized && !unit.faults);

    /* An isolated missed echo stalls the response, a long outage drops it.
     * A stalled UART cannot keep the loader wedged either. */
    unit.tx_count=1;
    unit.rx_count=1;
    unit.master_age=WMV_SYNC_TICKS-1;
    unit.phase=5;
    expect_sync(1);
    wmv_tx_complete(&unit);
    ticks(100);
    assert(!unit.synchronized && unit.tx_count && unit.rx_count && !gi_transport_tx(&unit,frame));
    ticks(48000-unit.sync_age);
    assert(!unit.tx_count && !unit.rx_count && (unit.faults&WMV_FAULT_SYNC));
    unit.faults=0;
    expect_sync(5);
    ticks(100);
    assert(!unit.transmitting && (unit.faults&WMV_FAULT_SYNC));
    expect_sync(5);
    echo(0,11);
    wmv_tx_complete(&unit);
    assert(unit.synchronized && gi_transport_can_launch(&unit));
    puts("Driver boot master SYNC, physical echo, late RX, mailbox isolation and recovery passed");
}
#endif

int main(void)
{
    unsigned i;
    assert(!gi_transport_start(&unit,0,4));
    assert(!gi_transport_start(&unit,1,1));
#if OPENASC_GENERAL_IO==FW_DRIVER_V2
    master();
    memset(&unit,0,sizeof unit);
#else
    assert(!gi_transport_start(&unit,1,4));
#endif
    assert(gi_transport_start(&unit,12,4) && !unit.master);
    receive(4,12,WMV_FRAGMENT,0,9,0);
    receive(1,0,WMV_SYNC,0,25,1);
    assert(!unit.synchronized && !unit.rx_count);
    receive(1,0,WMV_SYNC,0,25,0);
    assert(unit.synchronized && unit.device_count==25);
    receive(4,12,WMV_FRAGMENT,3,9,0); /* ACK bit and sequence 1 */
    receive(5,12,WMV_FRAGMENT,0,9,0);
    receive(4,13,WMV_FRAGMENT,0,9,0);
    receive(4,12,WMV_FRAGMENT,0,9,1);
    assert(!unit.reply_count && !unit.rx_count);
    receive(4,0,WMV_ENTER_BOOT,0,9,0);
    receive(4,0,WMV_BEGIN_IMAGE,0,9,0);
    receive(4,0,WMV_FINISH_IMAGE,0,9,0);
    receive(4,0,WMV_RUN_IMAGE,0,9,0);
    receive(5,0,WMV_FRAGMENT,0,9,0);
    receive(4,0,WMV_COMMIT_PAGE,0,9,1);
    assert(!unit.reply_count && !unit.rx_count);
    receive(4,0,WMV_FRAGMENT,0,9,0);
    assert(unit.rx_count==1 && !unit.rx[0].to_addr && unit.rx[0].cmd==WMV_FRAGMENT);
    unit.rx_count=0;
    receive(4,0,WMV_COMMIT_PAGE,0,10,0);
    assert(unit.rx_count==1 && !unit.rx[0].to_addr && unit.rx[0].cmd==WMV_COMMIT_PAGE);
    unit.rx_count=0;
    receive(4,12,WMV_FRAGMENT,0,9,0);
    receive(4,12,WMV_FRAGMENT,0,10,0);
    assert(unit.rx_count==1 && unit.rx[0].data[0]==9);
    unit.tx_count=1;
    receive(1,0,WMV_SYNC,0,12,0);
    assert(!unit.synchronized && !unit.rx_count && !unit.tx_count);
    receive(1,0,WMV_SYNC,0,25,0);
    for(i=0;i<47999;++i) wmv_tick(&unit);
    assert(unit.synchronized);
    wmv_tick(&unit);
    assert(!unit.synchronized);
    puts("General IO boot transport: SYNC, gateway mailbox, no legacy ACK, slot withdrawal and timeout passed");
    return 0;
}
