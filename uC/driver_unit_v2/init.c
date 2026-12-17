/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <avr/io.h>
#include "init.h"
#include "../millisecond_clock.h"
#if !defined(CLOCK_FREQ_HIGH) || defined(CLOCK_FREQ_LOW)
#error Driver unit v2 requires the original 14.7456 MHz clock
#endif
void init_ports(void)
{
    PORTA=PORTB=PORTC=PORTG=0;
    PORTD=(1u<<2)|(1u<<3); PORTF=1u<<7;
    DDRA=0x80; DDRB=0xf0; DDRC=0xff; DDRD=0xf8;
    DDRE=0; DDRF=0x7f; DDRG=0x1c;
}
void init_timer_0(void)
{
    TCCR0=0; TCNT0=0; OCR0=MILLISECOND_CLOCK_INITIAL_COMPARE;
    TIFR=(1u<<OCF0)|(1u<<TOV0);
    TIMSK=(TIMSK&(uint8_t)~(1u<<TOIE0))|(1u<<OCIE0);
    TCCR0=(1u<<WGM01)|(1u<<CS02); /* ATmega128 /64 at 14.7456 MHz. */
}
void init_timer_2(void)
{
    TCCR2=0; TCNT2=0; OCR2=30;
    TIFR=1u<<OCF2; TIMSK|=1u<<OCIE2;
    TCCR2=(1u<<WGM21)|(1u<<CS21)|(1u<<CS20); /* Original WMV /64 cadence. */
}
