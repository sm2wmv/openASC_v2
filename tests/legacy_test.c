/* Compile the unchanged 6440242 legacy implementation with register/UART shims.
 * This verifies bytes and the counter sequence against real old firmware code.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define BUS_TX_QUEUE_SIZE 12
#define BUS_RX_QUEUE_SIZE 8
#define ISR_BUS_USART_RECV legacy_receive
#define ISR_BUS_USART_DATA legacy_empty
#define ISR_BUS_USART_TRANS legacy_complete
#define ISR_BUS_TIMER_COMPARE legacy_tick
#define UDR_DATA UDR2
#include "wmv_bus/bus.c"
#include "wmv_bus/protocol.h"
uint8_t UCSR2A, UCSR2B, UCSR2C, UDR2, UBRR2H, UBRR2L, TCNT2, TIFR2;
static uint8_t legacy_wire[24];
static unsigned legacy_length, checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "legacy line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
void bus_ping_init(void) {}
void bus_usart_init(unsigned int baud) { CHECK(baud == 15); }
unsigned char bus_usart_transmit(unsigned char value)
{ CHECK(legacy_length < sizeof legacy_wire); legacy_wire[legacy_length++] = value; return 0; }
static void feed_both(wmv_bus *b, const uint8_t *frame, unsigned length)
{
    unsigned i;
    for (i = 0; i < length; ++i) { wmv_rx_byte(b, frame[i]); UDR2 = frame[i]; legacy_receive(); }
}
static void reset_both(wmv_bus *b)
{
    const uint8_t sync[] = {0xfe,0xfe,1,0,28,0,1,1,25,0xfd};
    wmv_init(b, 2, 0, 0); bus_set_address(2); bus_init();
    queue_drop_all_bus_tx(); queue_drop_all_bus_rx();
    counter_130us = counter_sync_timeout = counter_master_last_sync = 0;
    timer_bus_timeout = 0; legacy_length = 0;
    feed_both(b, sync, sizeof sync); CHECK(b->synchronized && bus_allowed_to_send());
}
int main(void)
{
    wmv_bus b;
    unsigned length, value, i, tick;
    uint8_t frame[24], newer[24], payload[15];
    const uint8_t ack[] = {0xfe,0xfe,3,2,255,0,0xfa,0,0xfd};
    for (length = 0; length <= 15; ++length) {
        reset_both(&b);
        for (i = 0; i < 15; ++i) payload[i] = (uint8_t)(0xfd + i);
        wmv_message m = {2,3,0,1,0x80,(uint8_t)length,{0}};
        memcpy(m.data, payload, length); CHECK(wmv_send(&b, &m) == WMV_OK);
        bus_add_tx_message(2,3,1,0x80,(uint8_t)length,payload);
        for (tick = 0; tick < 200; ++tick) {
            unsigned n;
            wmv_tick(&b); legacy_tick();
            CHECK(b.phase == bus_status.frame_counter);
            CHECK(b.slot_active == !!(bus_status.flags & (1U << BUS_STATUS_TIME_SLOT_ACTIVE)));
            n = wmv_next_tx(&b, newer); legacy_length = 0; bus_check_tx_status();
            CHECK(n == legacy_length);
            if (n) {
                CHECK(!memcmp(newer, legacy_wire, n));
                wmv_tx_complete(&b); legacy_complete();
                feed_both(&b, ack, sizeof ack); bus_message_acked(3);
                CHECK(!b.tx_count && queue_is_empty_bus_tx());
                break;
            }
        }
        CHECK(tick < 200);
    }
    for (value = 0; value < 256; ++value) {
        BUS_MESSAGE old;
        wmv_message received, m = {3,2,0,0,0x80,15,{0}};
        reset_both(&b); memset(m.data, value, 15);
        length = wmv_encode(&m, frame); feed_both(&b, frame, length);
        CHECK(wmv_receive(&b, &received) && bus_check_rx_status(&old));
        CHECK(received.from_addr == old.from_addr && received.to_addr == old.to_addr && received.length == old.length);
        CHECK(!memcmp(received.data, old.data, 15));
    }
    reset_both(&b);
    for (i = 0; i < 40000; ++i) {
        wmv_tick(&b); legacy_tick(); CHECK(b.phase == bus_status.frame_counter);
        CHECK(b.slot_active == !!(bus_status.flags & (1U << BUS_STATUS_TIME_SLOT_ACTIVE)));
    }
    /* A stopped master is not a reliable bus mute. After the SYNC timeout
     * inject one directed, ACK-requested message into both implementations. */
    for (; i < 48100; ++i) { wmv_tick(&b); legacy_tick(); }
    CHECK(!b.synchronized && !bus_allowed_to_send());
    {
        wmv_message request = {3,2,0,1,0x80,1,{0x55}};
        length = wmv_encode(&request, frame);
        feed_both(&b, frame, length);
        legacy_length = 0;
        for (tick = 0; tick < 200 && !legacy_length; ++tick) {
            wmv_tick(&b); legacy_tick();
            CHECK(!wmv_next_tx(&b, newer));
            bus_check_tx_status();
        }
        CHECK(legacy_length == 9 && legacy_wire[6] == WMV_ACK);
    }
    printf("Unmodified legacy firmware comparison: %u assertions passed\n", checks);
    return 0;
}
