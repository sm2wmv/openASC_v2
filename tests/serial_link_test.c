#include "serial_link.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "serial line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static void feed(serial_link *s, uint8_t *frame, unsigned length)
{ unsigned i; for (i = 0; i < length; ++i) sl_rx_byte(s, frame[i]); }
int main(void)
{
    serial_link a, b;
    sl_message at[3], ar[3], bt[3], br[3], m;
    uint8_t frame[SL_FRAME_MAX], reply[SL_FRAME_MAX];
    char data[SL_PAYLOAD_MAX];
    unsigned length, value, i, attempt;
    for (length = 0; length <= SL_PAYLOAD_MAX; ++length) for (value = 0; value < 256; ++value) {
        unsigned n;
        sl_init(&a,at,3,ar,3,20,20,7); sl_init(&b,bt,3,br,3,20,20,7);
        memset(data, value, sizeof data);
        CHECK(sl_send(&a,0x80,(uint8_t)length,data)); n = sl_next_tx(&a,frame);
        CHECK(n == length + 6 && frame[2] == (uint8_t)(0x80 + length + length * value));
        CHECK(!sl_next_tx(&a,reply)); feed(&b,frame,n); sl_tx_complete(&a);
        CHECK(sl_receive(&b,&m) && m.length == length && !memcmp(data,m.data,length));
        CHECK(sl_next_tx(&b,reply) == 6 && reply[2] == 0xfa && reply[3] == 0xfa);
        feed(&a,reply,6); sl_tx_complete(&b); CHECK(!a.tx_count && !a.waiting_ack);
    }
    sl_init(&a,at,3,ar,3,15,100,6);
    CHECK(!sl_send(&a,0x80,16,data)); CHECK(!sl_send(&a,0x80,1,NULL));
    CHECK(sl_send(&a,0x16,1,data)); CHECK(sl_critical_pending(&a));
    for (attempt = 0; attempt < 6; ++attempt) {
        CHECK(sl_next_tx(&a,frame) == 7); sl_tx_complete(&a);
        for (i = 0; i < 100; ++i) sl_tick(&a);
    }
    CHECK(!sl_next_tx(&a,frame) && !a.tx_count && (a.faults & SL_FAULT_DELIVERY));
    a.faults=0; CHECK(sl_critical_pending(&a)); /* Lost relay delivery survives fault collection. */
    sl_init(&a,at,3,ar,3,15,100,6); sl_init(&b,bt,3,br,3,15,100,6);
    CHECK(sl_send(&a,0x80,1,data)); CHECK(sl_next_tx(&a,frame)==7); sl_tx_complete(&a);
    frame[2]++; feed(&b,frame,7); CHECK(sl_next_tx(&b,reply)==6 && reply[3]==0xfb);
    feed(&a,reply,6); CHECK(a.retry_due); CHECK(sl_next_tx(&a,frame)==7);
    sl_tx_complete(&a); sl_tx_complete(&b);
    for (i=0;i<4;++i) feed(&b,frame,7);
    CHECK(b.rx_count==3 && b.reply_count==3 && (b.faults & SL_FAULT_RX_FULL));
    /* A bad frame followed by a valid one must receive NACK then ACK. */
    sl_init(&b,bt,3,br,3,15,100,6);
    frame[2]++; feed(&b,frame,7); frame[2]--; feed(&b,frame,7);
    CHECK(b.rx_count==1 && b.reply_count==2);
    CHECK(sl_next_tx(&b,reply)==6 && reply[3]==0xfb); sl_tx_complete(&b);
    CHECK(sl_next_tx(&b,reply)==6 && reply[3]==0xfa); sl_tx_complete(&b);
    reply[2]++; feed(&b,reply,6); CHECK(!b.reply_count);
    sl_init(&a,at,3,ar,3,15,100,6);
    sl_rx_byte(&a,0xfe); sl_rx_byte(&a,0xfe); sl_rx_byte(&a,0x80);
    for (i=0;i<10;++i) sl_tick(&a);
    CHECK(!a.receiving); CHECK(sl_send(&a,0x80,1,data)); CHECK(sl_next_tx(&a,frame));
    for (i=0;i<100;++i) sl_tick(&a);
    CHECK(!a.transmitting && !a.tx_count && (a.faults & SL_FAULT_DELIVERY));
    a.faults=0; CHECK(!sl_critical_pending(&a)); /* Unrelated traffic does not latch relay uncertainty. */
    sl_init(&a,at,3,ar,3,15,100,6);
    CHECK(sl_send(&a,0x80,1,data)); CHECK(sl_send(&a,0x22,0,NULL));
    CHECK(sl_next_tx(&a,frame));
    for(i=0;i<100;++i) sl_tick(&a);
    a.faults=0; CHECK(sl_critical_pending(&a) && !a.tx_count); /* Physical abort lost a queued clear. */
    sl_init(&a,at,3,ar,3,15,100,6); CHECK(!sl_critical_pending(&a));
    {
        static const uint8_t rx[]={0x1a,0x1b,0x1c,0x1d,0x1e,0x24};
        for(i=0;i<sizeof rx;++i) {
            sl_init(&a,at,3,ar,3,15,100,6);
            CHECK(sl_send(&a,rx[i],0,NULL) && !sl_critical_pending(&a));
        }
        CHECK(sl_send(&a,0x14,0,NULL) && sl_critical_pending(&a));
    }
    puts("Internal/PC serial transport: all payload bytes/lengths, ACK/NACK, bounds and timeouts passed");
    return 0;
}
