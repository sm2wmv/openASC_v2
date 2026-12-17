/* SPDX-License-Identifier: GPL-3.0-or-later
 * AVR adapter for openASC's original electrical interface, with RX echo.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "bus_port.h"
#if defined(DEVICE_TYPE_MAIN_FRONT_UNIT) || defined(DEVICE_TYPE_AMP_CTRL_BOARD2)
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
#define BUS_TIMER_FLAGS TIFR2
#define BUS_TIMER_COMPARE (1u<<OCF2A)
#elif defined(DEVICE_TYPE_DRIVER_UNIT_V2) || defined(DEVICE_TYPE_GENERAL_IO) || \
      defined(DEVICE_TYPE_ROTATOR_UNIT) || defined(DEVICE_TYPE_ROTATOR_UNIT_RS232)
#define UART_A UCSR1A
#define UART_B UCSR1B
#define UART_C UCSR1C
#define UART_DATA UDR1
#define UART_BAUD_H UBRR1H
#define UART_BAUD_L UBRR1L
#define UART_RX_VECTOR USART1_RX_vect
#define UART_DATA_VECTOR USART1_UDRE_vect
#define UART_TX_VECTOR USART1_TX_vect
#define BUS_TIMER_VECTOR TIMER2_COMP_vect
#define BUS_TIMER_FLAGS TIFR
#define BUS_TIMER_COMPARE (1u<<OCF2)
#elif defined(DEVICE_TYPE_POWERMETER_PICKUP) || defined(DEVICE_TYPE_POWERMETER_PICKUP_V2)
#define UART_A UCSRA
#define UART_B UCSRB
#define UART_C UCSRC
#define UART_DATA UDR
#define UART_BAUD_H UBRRH
#define UART_BAUD_L UBRRL
#define UART_RX_VECTOR USART_RXC_vect
#define UART_DATA_VECTOR USART_UDRE_vect
#define UART_TX_VECTOR USART_TXC_vect
#define BUS_TIMER_VECTOR TIMER2_COMP_vect
#define BUS_TIMER_FLAGS TIFR
#define BUS_TIMER_COMPARE (1u<<OCF2)
/* ATmega32 shares the UCSRC and UBRRH address. Select UCSRC explicitly. */
#define UART_FORMAT_SELECT (1u<<URSEL)
#else
#error Unsupported openASC WMV board
#endif
#ifndef UART_FORMAT_SELECT
#define UART_FORMAT_SELECT 0
#endif
/* All supported crystals yield an exact 57600 baud in normal-speed mode. */
#ifdef CLOCK_FREQ_LOW
#define UART_BAUD_DIVISOR 7
#else
#define UART_BAUD_DIVISOR 15
#endif
/* USART control/status bit positions are shared by these AVR devices. */
#define UART_RX_IRQ (1U << 7)
#define UART_TX_IRQ (1U << 6)
#define UART_DATA_IRQ (1U << 5)
#define UART_ENABLE ((1U << 4) | (1U << 3) | UART_RX_IRQ)
static uint8_t frame[WMV_FRAME_MAX];
static uint8_t length, position;
void bus_port_init(void)
{
    UART_B = 0;
    UART_BAUD_H = 0; UART_BAUD_L = UART_BAUD_DIVISOR;
    UART_A = (1U << 6); /* Normal speed; write one to clear TXC. */
    UART_C = UART_FORMAT_SELECT | (1U << 2) | (1U << 1);
    length = position = 0;
    UART_B = UART_ENABLE;
}
void bus_port_poll(void)
{
    if (length && !bus_instance.transmitting) {
        UART_B = (1U << 4) | UART_RX_IRQ;
        length = position = 0;
        UART_A = (1U << 6);
        UART_B = UART_ENABLE;
    }
    if (length) return;
    length = bus_next_tx(frame);
    if (length) {
        position = 0;
        UART_A = (1U << 6);
        /* Arm TXC only after loading the LAST byte. */
        UART_B = UART_ENABLE | UART_DATA_IRQ;
    }
}
ISR(UART_RX_VECTOR)
{
    uint8_t status = UART_A; /* Status BEFORE data, as required by the AVR. */
    uint8_t byte = UART_DATA;
    if (status & ((1U << 4) | (1U << 3) | (1U << 2))) wmv_rx_error(&bus_instance);
#ifdef OPENASC_WMV_V2
    else {
        /* Use the receive edge before variable parser/queue work. A UART
         * fault, partial frame, malformed SYNC or bad CRC never moves TCNT2. */
        if(bus_instance.sync_ready && byte==0xfd) {
            TCNT2=0;
            BUS_TIMER_FLAGS=BUS_TIMER_COMPARE;
        }
        wmv_rx_byte(&bus_instance,byte);
    }
#else
    else if (wmv_rx_byte(&bus_instance, byte)) {
        TCNT2 = 0;
        BUS_TIMER_FLAGS = BUS_TIMER_COMPARE; /* Clear compare pending from the old phase. */
    }
#endif
}
ISR(UART_DATA_VECTOR)
{
    if (position < length) {
        UART_DATA = frame[position++];
        if (position == length) {
            UART_A = (1U << 6);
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
