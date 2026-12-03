/* SPDX-License-Identifier: GPL-3.0-or-later
 * AVR adapter for openASC's original electrical interface, with RX echo.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "bus_port.h"
#if defined(DEVICE_TYPE_MAIN_FRONT_UNIT)
#define UART_A UCSR2A
#define UART_B UCSR2B
#define UART_C UCSR2C
#define UART_DATA UDR2
#define UART_BAUD_H UBRR2H
#define UART_BAUD_L UBRR2L
#define UART_RX_VECTOR USART2_RX_vect
#define UART_DATA_VECTOR USART2_UDRE_vect
#define UART_TX_VECTOR USART2_TX_vect
#define BUS_TIMER_VECTOR TIMER2_COMPA_vect
#else
#error This adapter targets the openASC ATmega2560 front panel
#endif
#define UART_RX_IRQ (1U << RXCIE2)
#define UART_TX_IRQ (1U << TXCIE2)
#define UART_DATA_IRQ (1U << UDRIE2)
#define UART_ENABLE ((1U << RXEN2) | (1U << TXEN2) | UART_RX_IRQ)
static uint8_t frame[WMV_FRAME_MAX];
static uint8_t length, position;
void bus_port_init(void)
{
    UART_B = 0;
    UART_BAUD_H = 0; UART_BAUD_L = 15; /* 14.7456 MHz, 57600 baud */
    UART_A = (1U << TXC2); /* Normal speed; write one to clear TXC. */
    UART_C = (1U << UCSZ21) | (1U << UCSZ20);
    length = position = 0;
    UART_B = UART_ENABLE;
}
void bus_port_poll(void)
{
    if (length && !bus_instance.transmitting) {
        UART_B = (1U << RXEN2) | UART_RX_IRQ;
        length = position = 0;
        UART_A = (1U << TXC2);
        UART_B = UART_ENABLE;
    }
    if (length) return;
    length = wmv_next_tx(&bus_instance, frame);
    if (length) {
        position = 0;
        UART_A = (1U << TXC2);
        /* Arm TXC only after loading the LAST byte. */
        UART_B = UART_ENABLE | UART_DATA_IRQ;
    }
}
ISR(UART_RX_VECTOR)
{
    uint8_t status = UART_A; /* Status BEFORE data, as required by the AVR. */
    uint8_t byte = UART_DATA;
    if (status & ((1U << FE2) | (1U << DOR2) | (1U << UPE2))) wmv_rx_error(&bus_instance);
    else if (wmv_rx_byte(&bus_instance, byte)) {
        TCNT2 = 0;
        TIFR2 = (1U << OCF2A); /* Clear any compare pending from the old phase. */
    }
}
ISR(UART_DATA_VECTOR)
{
    if (position < length) {
        UART_DATA = frame[position++];
        if (position == length) {
            UART_A = (1U << TXC2);
            UART_B = UART_ENABLE | UART_TX_IRQ;
        }
    } else UART_B = UART_ENABLE;
}
ISR(UART_TX_VECTOR)
{
    UART_B = UART_ENABLE;
    if (length && position == length) {
        wmv_tx_complete(&bus_instance);
        length = position = 0;
    }
}
ISR(BUS_TIMER_VECTOR)
{
    wmv_tick(&bus_instance);
    bus_port_poll();
}
