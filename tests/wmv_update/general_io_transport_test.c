/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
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

int main(void)
{
    unsigned i;
    unit.address=12; unit.active_address=4;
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
