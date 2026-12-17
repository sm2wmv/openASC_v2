/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wmv_bus/protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static unsigned checks;
static void feed(wmv_bus *b, const uint8_t *wire, size_t count)
{ size_t i; for (i = 0; i < count; ++i) wmv_rx_byte(b, wire[i]); }
static void sync_bus(wmv_bus *b)
{
    static const uint8_t sync[] = {0xfe,0xfe,1,0,28,0,1,1,25,0xfd};
    CHECK(wmv_init(b, 2, 0, 0)); feed(b, sync, sizeof sync); CHECK(b->synchronized);
}
static uint8_t transmit(wmv_bus *b, uint8_t *wire)
{
    unsigned tick;
    for (tick = 0; tick < 2000; ++tick) {
        uint8_t count;
        wmv_tick(b); count = wmv_next_tx(b, wire);
        if (count) return count;
    }
    return 0;
}
static void golden_frames(void)
{
    unsigned length, value, i;
    wmv_bus b;
    for (length = 0; length <= 15; ++length) for (value = 0; value < 256; ++value) {
        uint8_t frame[24], expected[24] = {0xfe,0xfe,3,2,0,0,0x80,0}, sum;
        wmv_message message = {0}, received;
        sync_bus(&b);
        message.from_addr = 3; message.to_addr = 2; message.cmd = 0x80;
        message.length = (uint8_t)length; memset(message.data, (int)value, length);
        expected[7] = (uint8_t)length;
        sum = (uint8_t)(3 + 2 + 0x80 + length);
        for (i = 0; i < length; ++i) { expected[8+i] = (uint8_t)value; sum = (uint8_t)(sum + value); }
        expected[4] = sum; expected[8+length] = 0xfd;
        CHECK(wmv_encode(&message, frame) == 9 + length);
        CHECK(!memcmp(frame, expected, 9 + length));
        feed(&b, expected, 9 + length);
        CHECK(wmv_receive(&b, &received));
        CHECK(received.from_addr == 3 && received.to_addr == 2 && received.length == length);
        CHECK(!memcmp(received.data, message.data, length)); CHECK(!b.reply_count);
    }
}
static void reliability(void)
{
    wmv_bus b;
    uint8_t wire[24];
    unsigned attempt, i;
    wmv_message m = {2,3,0,1,0x16,1,{1}};
    static const uint8_t wrong_ack[] = {0xfe,0xfe,4,2,0,0,0xfa,0,0xfd};
    static const uint8_t ack[] = {0xfe,0xfe,3,2,255,0,0xfa,0,0xfd};
    static const uint8_t nack[] = {0xfe,0xfe,3,2,1,0,0xfb,1,0,0xfd};
    sync_bus(&b); CHECK(wmv_send(&b, &m) == WMV_OK);
    feed(&b, ack, sizeof ack); CHECK(b.tx_count == 1); /* Unsent ACK ignored. */
    CHECK(transmit(&b, wire) == 10); CHECK(wmv_critical_pending(&b));
    CHECK(!wmv_next_tx(&b, wire)); wmv_tx_complete(&b);
    feed(&b, wrong_ack, sizeof wrong_ack); CHECK(b.tx_count == 1 && b.waiting_ack);
    feed(&b, nack, sizeof nack); CHECK(b.retry_due);
    CHECK(transmit(&b, wire) == 10); wmv_tx_complete(&b);
    feed(&b, ack, sizeof ack); CHECK(!b.tx_count && !wmv_critical_pending(&b));
    sync_bus(&b); CHECK(wmv_send(&b, &m) == WMV_OK);
    for (attempt = 0; attempt < 8; ++attempt) {
        CHECK(transmit(&b, wire) == 10); wmv_tx_complete(&b);
    }
    for (i = 0; i < 700; ++i) { wmv_tick(&b); CHECK(!wmv_next_tx(&b, wire)); }
    CHECK(b.stats.exhausted == 1 && b.stats.retries == 7 && !b.tx_count);
    CHECK(b.faults & WMV_FAULT_DELIVERY);
    CHECK(b.failure.reason==WMV_FAILURE_ACK && b.failure.address==3 && b.failure.command==0x16 && b.failure.attempts==8);
    wmv_record_failure(&b,WMV_FAILURE_TX,4,0x18,1);
    CHECK(b.failure.address==3 && b.failure.command==0x16); /* Keep the original failed operation. */
    b.faults=0; CHECK(wmv_critical_pending(&b)); /* Acknowledging the error cannot prove relay state. */
    sync_bus(&b); m.flags = 0; CHECK(wmv_send(&b, &m) == WMV_OK);
    CHECK(transmit(&b, wire) == 10); CHECK(b.tx_count && wmv_critical_pending(&b));
    wmv_tx_complete(&b); CHECK(!b.tx_count && !b.waiting_ack);
    sync_bus(&b); m.to_addr = 0; m.flags = 1; CHECK(wmv_send(&b, &m) == WMV_OK);
    CHECK(transmit(&b, wire) == 10); CHECK(wire[5] == 0); wmv_tx_complete(&b);
    CHECK(!b.tx_count);
    sync_bus(&b); m.to_addr=3; CHECK(wmv_send(&b,&m)==WMV_OK);
    wmv_tx_abort(&b); b.faults=0; CHECK(wmv_critical_pending(&b));
    sync_bus(&b); m.cmd=0x80; CHECK(wmv_send(&b,&m)==WMV_OK);
    wmv_tx_abort(&b); b.faults=0; CHECK(!wmv_critical_pending(&b));
    {
        static const uint8_t rx[]={0x1a,0x1b,0x1c,0x1d,0x1e,0x24};
        for(i=0;i<sizeof rx;++i) {
            sync_bus(&b); m.cmd=rx[i]; CHECK(!b.failure.reason && !wmv_is_critical(m.cmd));
            CHECK(wmv_send(&b,&m)==WMV_OK && !wmv_critical_pending(&b));
        }
        CHECK(wmv_is_critical(0x14) && wmv_is_critical(0x15) && wmv_is_critical(0x33));
        /* A failed ACK reply belongs to its recipient, not the queued data head. */
        sync_bus(&b); m.cmd=0x16; CHECK(wmv_send(&b,&m)==WMV_OK);
        m.from_addr=4; m.to_addr=2; m.cmd=0x80;
        feed(&b,wire,wmv_encode(&m,wire));
        CHECK(transmit(&b,wire)==9 && wire[6]==WMV_ACK); wmv_tx_abort(&b);
        CHECK(b.failure.reason==WMV_FAILURE_TX && b.failure.address==4 && b.failure.command==WMV_ACK);
    }
}
static void malformed_and_queues(void)
{
    wmv_bus b;
    wmv_message m = {3,2,0,1,0x80,1,{0xfe}}, received;
    uint8_t wire[24], n;
    unsigned i;
    sync_bus(&b); n = wmv_encode(&m, wire);
    wire[4]++; feed(&b, wire, n);
    CHECK(!b.rx_count && b.reply_count == 1 && b.stats.bad_checksum == 1);
    CHECK(transmit(&b, wire) == 10 && wire[6] == WMV_NACK); wmv_tx_complete(&b);
    sync_bus(&b); n = wmv_encode(&m, wire);
    for (i = 0; i < BUS_RX_QUEUE_SIZE; ++i) feed(&b, wire, n);
    CHECK(b.rx_count == BUS_RX_QUEUE_SIZE && b.reply_count == WMV_REPLY_CAPACITY);
    feed(&b, wire, n); CHECK(b.stats.rx_full == 1 && b.rx_count == BUS_RX_QUEUE_SIZE);
    CHECK(wmv_receive(&b, &received)); feed(&b, wire, n);
    CHECK(b.stats.reply_full == 1 && b.rx_count == BUS_RX_QUEUE_SIZE-1);
    sync_bus(&b); m.from_addr = 2; m.to_addr = 3;
    for (i = 0; i < BUS_TX_QUEUE_SIZE; ++i) CHECK(wmv_send(&b, &m) == WMV_OK);
    CHECK(wmv_send(&b, &m) == WMV_FULL);
    m.length = 16; CHECK(wmv_send(&b, &m) == WMV_INVALID); CHECK(!wmv_encode(&m, wire));
    sync_bus(&b); n = wmv_encode(&(wmv_message){3,2,0,0,0x80,0,{0}}, wire);
    wire[7] = 255; feed(&b, wire, n); CHECK(b.stats.malformed == 1 && b.receiving);
    for (i = 0; i < 5; ++i) wmv_tick(&b);
    CHECK(!b.occupied && !b.receiving);
    n = wmv_encode(&(wmv_message){3,2,0,0,0x80,0,{0}}, wire);
    feed(&b, wire, n); CHECK(wmv_receive(&b, &received));
    feed(&b, wire, 5); wmv_rx_error(&b); CHECK(!b.receiving && b.stats.uart_errors == 1);
    for (i = 0; i < 5; ++i) wmv_tick(&b);
    CHECK(!b.occupied);
    sync_bus(&b); m = (wmv_message){3,0,0,1,0x80,1,{0xfd}};
    n = wmv_encode(&m, wire); feed(&b, wire, n); CHECK(b.rx_count == 1 && !b.reply_count);
}
static void timing_and_sync(void)
{
    wmv_bus b;
    uint8_t wire[24];
    unsigned i, phase = 0;
    static const uint8_t damaged[] = {0xfe,0xfe,1,0,0,0,1,1,19,0xfd};
    sync_bus(&b);
    for (i = 0; i < 1000; ++i) {
        wmv_tick(&b); CHECK(b.slot_active == (phase >= 9 && phase < 11));
        phase = phase == 100 ? 0 : phase + 1; CHECK(b.phase == phase);
    }
    feed(&b, damaged, sizeof damaged);
    CHECK(b.phase == 0 && b.device_count == 25 && b.stats.bad_checksum == 1);
    for (i = 0; i < 48000; ++i) wmv_tick(&b);
    CHECK(!b.synchronized && b.stats.sync_losses == 1);
    CHECK(wmv_send(&b, &(wmv_message){2,3,0,0,0x80,0,{0}}) == WMV_UNSYNCHRONIZED);
    CHECK(!wmv_init(&b, 0, 0, 0)); CHECK(!wmv_init(&b, 25, 1, 25));
    CHECK(wmv_init(&b, 1, 1, 25)); CHECK(wmv_next_tx(&b, wire) == 10);
    CHECK(!b.synchronized); feed(&b, wire, 10); CHECK(b.synchronized);
    wmv_tx_complete(&b);
    CHECK(wmv_init(&b, 1, 1, 25)); CHECK(wmv_next_tx(&b, wire) == 10);
    for (i = 0; i < 100; ++i) wmv_tick(&b);
    CHECK(!b.transmitting && !b.synchronized && b.stats.tx_aborts == 1);
    CHECK(b.failure.reason==WMV_FAILURE_TX && !b.failure.address && b.failure.command==WMV_SYNC && b.failure.attempts==1);
    CHECK(wmv_init(&b, 200, 0, 0));
    i = wmv_encode(&(wmv_message){1,0,0,0,WMV_SYNC,1,{250}}, wire);
    feed(&b, wire, i);
    for (i = 0; i < 802; ++i) wmv_tick(&b);
    CHECK(b.slot_active); /* Phase cannot overflow at 255 as in old firmware. */
}
static void hostile_stream(void)
{
    struct { uint32_t before; wmv_bus b; uint32_t after; } guarded;
    uint32_t random = 0x12345678;
    unsigned i;
    guarded.before = guarded.after = 0xa5c35a3c; sync_bus(&guarded.b);
    for (i = 0; i < 300000; ++i) {
        random = random * 1664525U + 1013904223U;
        wmv_rx_byte(&guarded.b, (uint8_t)(random >> 24));
        if (!(i % 7)) wmv_tick(&guarded.b);
        /* In discard state position counts remaining rejected payload bytes. */
        CHECK(guarded.b.receiving<=2 && (guarded.b.receiving==2 || guarded.b.position<=22) &&
              guarded.b.tx_count<=BUS_TX_QUEUE_SIZE && guarded.b.rx_count<=BUS_RX_QUEUE_SIZE);
        CHECK(guarded.before == 0xa5c35a3c && guarded.after == 0xa5c35a3c);
    }
}
static void deferred_driver_ack(void)
{
    wmv_bus b;
    wmv_message request={3,2,0,1,0x22,0,{0}},seen,wrong;
    uint8_t wire[WMV_FRAME_MAX],n;
    unsigned i;
    sync_bus(&b); b.defer_critical_ack=1;
    n=wmv_encode(&request,wire);
    for(i=0;i<20;++i) feed(&b,wire,n);
    CHECK(b.rx_count==1 && !b.reply_count && !b.stats.rx_full);
    CHECK(wmv_peek(&b,&seen) && !b.reply_count);
    wrong=seen; wrong.cmd=0x23;
    CHECK(!wmv_consume(&b,&wrong) && b.rx_count==1 && !b.reply_count);
    CHECK(wmv_consume(&b,&seen) && !b.rx_count && b.reply_count==1);
    CHECK(transmit(&b,wire)==9 && wire[6]==WMV_ACK); wmv_tx_complete(&b);
    /* A lost ACK permits an idempotent retry after the first command ran. */
    n=wmv_encode(&request,wire); feed(&b,wire,n);
    CHECK(wmv_receive(&b,&seen) && b.reply_count==1);
    sync_bus(&b); CHECK(!b.defer_critical_ack); b.defer_critical_ack=1;
    /* Non-relay replies may fill the FIFO before a ready relay is consumed. */
    request.cmd=0x80; n=wmv_encode(&request,wire);
    for(i=0;i<WMV_REPLY_CAPACITY;++i) { feed(&b,wire,n); CHECK(wmv_receive(&b,&seen)); }
    request.cmd=0x22; n=wmv_encode(&request,wire); feed(&b,wire,n);
    CHECK(wmv_peek(&b,&seen) && !wmv_consume(&b,&seen) && b.rx_count==1);
    CHECK(transmit(&b,wire)==9); wmv_tx_complete(&b);
    CHECK(wmv_consume(&b,&seen) && !b.rx_count && b.reply_count==WMV_REPLY_CAPACITY);
    sync_bus(&b); b.defer_critical_ack=1;
    request.to_addr=0; n=wmv_encode(&request,wire); feed(&b,wire,n);
    CHECK(wmv_receive(&b,&seen) && !b.reply_count); /* Broadcasts never ACK. */
    request.to_addr=2; n=wmv_encode(&request,wire); feed(&b,wire,n);
    CHECK(wmv_peek(&b,&seen));
    for(i=0;i<48000;++i) wmv_tick(&b);
    CHECK(!b.rx_count && !wmv_consume(&b,&seen) && !b.reply_count);
}
int main(void)
{
    golden_frames(); reliability(); malformed_and_queues(); timing_and_sync(); hostile_stream(); deferred_driver_ack();
    printf("WMV protocol: %u assertions passed\n", checks);
    return 0;
}
