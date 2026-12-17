#include "wmv_bus/bus_port.h"
#include <avr/io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(DEVICE_TYPE_DRIVER_UNIT_V2) || defined(DEVICE_TYPE_GENERAL_IO) || defined(DEVICE_TYPE_ROTATOR_UNIT) || defined(DEVICE_TYPE_ROTATOR_UNIT_RS232)
#define UCSR2A UCSR1A
#define UCSR2B UCSR1B
#define UCSR2C UCSR1C
#define UDR2 UDR1
#define UBRR2H UBRR1H
#define UBRR2L UBRR1L
#define TIFR2 TIFR
#define OCF2A OCF2
#define USART2_RX_vect USART1_RX_vect
#define USART2_UDRE_vect USART1_UDRE_vect
#define USART2_TX_vect USART1_TX_vect
#define TIMER2_COMPA_vect TIMER2_COMP_vect
#elif defined(DEVICE_TYPE_POWERMETER_PICKUP) || defined(DEVICE_TYPE_POWERMETER_PICKUP_V2)
#define UCSR2A UCSRA
#define UCSR2B UCSRB
#define UCSR2C UCSRC
#define UDR2 UDR
#define UBRR2H UBRRH
#define UBRR2L UBRRL
#define TIFR2 TIFR
#define OCF2A OCF2
#define USART2_RX_vect USART_RXC_vect
#define USART2_UDRE_vect USART_UDRE_vect
#define USART2_TX_vect USART_TXC_vect
#define TIMER2_COMPA_vect TIMER2_COMP_vect
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "AVR adapter line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
wmv_bus bus_instance;
uint8_t bus_next_tx(uint8_t frame[WMV_FRAME_MAX]) { return wmv_next_tx(&bus_instance,frame); }
uint8_t UCSR2A, UCSR2B, UCSR2C, UDR2, UBRR2H, UBRR2L, TCNT2, TIFR2;
void USART2_RX_vect(void);
void USART2_UDRE_vect(void);
void USART2_TX_vect(void);
void TIMER2_COMPA_vect(void);
static void receive(uint8_t byte)
{ UDR2 = byte; UCSR2A = 0; USART2_RX_vect(); }
int main(void)
{
    uint8_t wire[24];
    unsigned i, count = 0;
    CHECK(wmv_init(&bus_instance, 1, 1, 25)); bus_port_init();
    CHECK(UBRR2H == 0);
#ifdef CLOCK_FREQ_LOW
    CHECK(UBRR2L == 7);
#else
    CHECK(UBRR2L == 15);
#endif
#if defined(DEVICE_TYPE_POWERMETER_PICKUP) || defined(DEVICE_TYPE_POWERMETER_PICKUP_V2)
    CHECK(UCSR2C == ((1u<<URSEL) | 6));
#else
    CHECK(UCSR2C == 6);
#endif
    CHECK((UCSR2B & (1U << RXCIE2)) && !(UCSR2B & (1U << TXCIE2)));
    bus_port_poll(); CHECK(bus_instance.transmitting && (UCSR2B & (1U << UDRIE2)));
    while (UCSR2B & (1U << UDRIE2)) {
        CHECK(count < sizeof wire);
        USART2_UDRE_vect(); wire[count++] = UDR2;
        if (count < 10) CHECK(!(UCSR2B & (1U << TXCIE2)));
        TCNT2 = 77; receive(UDR2);
        if (count == 9) CHECK(TCNT2 == 0 && TIFR2 == (1U << OCF2A));
    }
    CHECK(count == 10 && bus_instance.synchronized && bus_instance.transmitting);
    CHECK(UCSR2B & (1U << TXCIE2));
    USART2_TX_vect(); CHECK(!bus_instance.transmitting);
    CHECK(!(UCSR2B & ((1U << TXCIE2) | (1U << UDRIE2))));
    CHECK(wmv_send(&bus_instance, &(wmv_message){1,2,0,1,0x80,1,{0xfd}}) == WMV_OK);
    for (i = 0; i < 120 && !bus_instance.transmitting; ++i) TIMER2_COMPA_vect();
    CHECK(bus_instance.transmitting);
    count = 0;
    while (UCSR2B & (1U << UDRIE2)) { USART2_UDRE_vect(); wire[count++] = UDR2; receive(UDR2); }
    CHECK(count == 10 && !bus_instance.rx_count && bus_instance.transmitting);
    USART2_TX_vect(); CHECK(bus_instance.waiting_ack);
    receive(0xfe); receive(0xfe);
    UCSR2A = (1U << DOR2); UDR2 = 0x80; USART2_RX_vect();
    CHECK(bus_instance.stats.uart_errors == 1 && !bus_instance.receiving);
    CHECK(wmv_init(&bus_instance, 1, 1, 25)); bus_port_init(); bus_port_poll();
    for (i = 0; i < 100; ++i) TIMER2_COMPA_vect();
    CHECK(bus_instance.stats.tx_aborts == 1 && !bus_instance.transmitting);
    CHECK(!(UCSR2B & ((1U << UDRIE2) | (1U << TXCIE2))));
    puts("AVR adapter: UART configuration, SYNC echo/phase, final TX completion and abort passed");
    return 0;
}
