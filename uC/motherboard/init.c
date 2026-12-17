/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/io.h>
#include "init.h"
#include "../millisecond_clock.h"
void init_ports(void)
{
    /* Latch supply relay before configuring the remaining ports. PB7 must
     * remain an output; the old DDRB=0x0f undid the startup hold circuit. */
    PORTB |= (1u << 7);
    DDRB = (1u << 7) | (1u << 4) | (1u << 2) | (1u << 1) | (1u << 0);
    PORTA = (1u << 3); DDRA = 0xf7;
    PORTC = 0; DDRC = 0xff;
    DDRD = (1u << 3);
    PORTE = (1u << 6) | (1u << 0) | (1u << 1);
    DDRE = (1u << 1);
    PORTF = 0; DDRF = 0x30;
}
void init_timer_0(void)
{
    TCCR0 = 0;
    TCNT0 = 0;
    OCR0 = MILLISECOND_CLOCK_INITIAL_COMPARE;
    TIFR = (1u << OCF0) | (1u << TOV0);
    TIMSK = (TIMSK & (unsigned char)~(1u << TOIE0)) | (1u << OCIE0);
    /* ATmega128 timer0: CS02 alone selects /64 (not the ATmega2560 encoding). */
    TCCR0 = (1u << WGM01) | (1u << CS02);
}
