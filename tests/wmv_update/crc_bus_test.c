/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wmv_bus/protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t reference(const uint8_t *p,unsigned n)
{
    uint16_t c=0xffff;
    while(n--) {
        unsigned i;
        c^=(uint16_t)*p++<<8;
        for(i=0;i<8;i++) c=(uint16_t)((c<<1)^((c&0x8000)?0x1021:0));
    }
    return c;
}
static unsigned feed(wmv_bus *b,const uint8_t *p,unsigned n)
{
    unsigned phased=0;
    while(n--) {
        uint8_t edge=b->sync_ready && *p==0xfd;
        uint8_t r=wmv_rx_byte(b,*p++);
        assert(r==edge);
        phased+=r;
    }
    return phased;
}
static void reject_bits(const uint8_t *wire,unsigned size)
{
    unsigned bit;
    for(bit=0;bit<size*8;bit++) {
        wmv_bus b;
        uint8_t damaged[WMV_FRAME_MAX];
        assert(wmv_init(&b,4,0,0));
        memcpy(damaged,wire,size);
        damaged[bit/8]^=1u<<(bit%8);
        b.synchronized=1; b.device_count=25; b.phase=37;
        assert(!feed(&b,damaged,size));
        assert(b.synchronized && b.phase==37 && !b.rx_count && !b.reply_count);
    }
}
int main(void)
{
    static const uint8_t golden[]={0xfe,0xfc,1,0,0,1,1,25,0xa9,0xcc,0xfd};
    static const uint8_t legacy[]={0xfe,0xfe,1,0,28,0,1,1,25,0xfd};
    static const uint8_t oversized[]={0xfe,0xfc,3,4,1,0x10,255};
    wmv_message sync={1,0,0,0,WMV_SYNC,1,{25}},m={3,4,0,3,0x10,15,{0xfe,0xfc,0xfd,3,4}},rx;
    wmv_bus b,sender;
    uint8_t wire[WMV_FRAME_MAX],reply[WMV_FRAME_MAX];
    unsigned n,i;
    assert(reference((const uint8_t *)"123456789",9)==0x29b1);
    n=wmv_encode(&sync,wire);
    assert(n==sizeof golden && !memcmp(golden,wire,n));
    reject_bits(wire,n);
    assert(wmv_init(&b,4,0,0));
    assert(!feed(&b,legacy,sizeof legacy));
    feed(&b,reply,wmv_encode(&m,reply));
    assert(!b.rx_count && !b.reply_count); /* No commands before a valid SYNC. */
    assert(!feed(&b,oversized,sizeof oversized) && !feed(&b,golden,n));
    for(i=0;i<5;i++) wmv_tick(&b);
    assert(!feed(&b,golden,n-1) && b.sync_ready && !b.synchronized);
    wmv_rx_error(&b);
    assert(!feed(&b,golden+n-1,1) && !b.synchronized);
    assert(!feed(&b,golden,n-1));
    for(i=0;i<5;i++) wmv_tick(&b);
    assert(!b.sync_ready && !feed(&b,golden+n-1,1));
    assert(feed(&b,golden,n)==1 && b.synchronized);
    for(i=0;i<=15;i++) {
        m.length=i; n=wmv_encode(&m,wire);
        assert(n==10+i && reference(wire+2,5+i)==wmv_checksum(&m));
        reject_bits(wire,n);
    }
    /* Balanced errors used to survive the sum. No NACK to a damaged address. */
    wire[10]++; wire[11]--;
    assert(!feed(&b,wire,n) && b.stats.bad_checksum==1 && !b.reply_count && !b.rx_count);

    assert(wmv_init(&sender,3,0,0) && feed(&sender,golden,sizeof golden));
    sender.slot_active=1; b.defer_critical_ack=1;
    m.flags=WMV_ACK_REQUEST;
    assert(wmv_send(&sender,&m)==WMV_OK);
    assert(wmv_next_tx(&sender,wire)==10 && wire[5]==WMV_SEQUENCE_OPEN);
    wmv_tx_complete(&sender);
    feed(&b,wire,10);
    b.slot_active=1;
    assert(wmv_next_tx(&b,reply)==12 && !reply[4]);
    wmv_tx_complete(&b);
    feed(&sender,reply,12);
    assert(wmv_next_tx(&sender,wire)==n);
    wmv_tx_complete(&sender);
    feed(&b,wire,n); feed(&b,wire,n);
    assert(b.rx_count==1 && !b.reply_count);
    assert(feed(&b,golden,sizeof golden) && wmv_receive(&b,&rx));
    b.slot_active=1; n=wmv_next_tx(&b,reply);
    assert(n==12 && reply[5]==WMV_ACK);
    wmv_tx_complete(&b);
    {
        wmv_message wrong={4,3,0,2,WMV_ACK,2,{0}};
        wrong.data[0]=reply[7]^1; wrong.data[1]=reply[8];
        feed(&sender,wire,wmv_encode(&wrong,wire));
        assert(sender.waiting_ack && sender.tx_count);
        wrong.data[0]^=1; wrong.from_addr=5;
        feed(&sender,wire,wmv_encode(&wrong,wire));
        assert(sender.waiting_ack && sender.tx_count);
    }
    feed(&sender,reply,n);
    assert(!sender.waiting_ack && !sender.tx_count);
    assert(wmv_init(&b,4,1,25) && !feed(&b,golden,sizeof golden));
    puts("WMV2 CRC, single-bit faults at all lengths, SYNC timing, deferred and stale ACK checks passed");
    return 0;
}
