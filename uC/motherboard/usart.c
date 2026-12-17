/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/io.h>
#include "usart.h"
/* Byte movement and error handling are owned by serial_avr.inc. */
void usart0_init(unsigned int baud)
{
    UCSR0B = 0; UCSR0A = (1u << TXC0);
    UBRR0H = baud >> 8; UBRR0L = baud;
    UCSR0C = (1u << UCSZ01) | (1u << UCSZ00);
    UCSR0B = (1u << RXEN0) | (1u << TXEN0) | (1u << RXCIE0);
}
void usart1_init(unsigned int baud)
{
    UCSR1B = 0; UCSR1A = (1u << TXC1);
    UBRR1H = baud >> 8; UBRR1L = baud;
    UCSR1C = (1u << UCSZ11) | (1u << UCSZ10);
    UCSR1B = (1u << RXEN1) | (1u << TXEN1) | (1u << RXCIE1);
}
