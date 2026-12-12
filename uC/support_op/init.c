#include "init.h"

#include <avr/io.h>

void init_ports(void)
{
    /* PB4 is the active-low FOOTSW request sent to openASC.
       Load its idle level before enabling the output driver. PB2 is MUTE ON TX. */
    PORTB = _BV(PB4) | _BV(PB2);
    PORTD = _BV(PD3);  /* Keep the unused diagnostic UART TX pin at its idle level. */
    DDRA = 0xf3;
    DDRB = _BV(PB7) | _BV(PB4) | _BV(PB0);
    DDRC = 0;
    DDRD = _BV(PD3);
    DDRE = 0xfc;
    DDRF = 0x63;
    DDRG = 0x0b;
}

void init_timer_0(void)
{
    /* Preserve the installed board's Timer0 clock and sequencer tick. */
    TCCR0 = 0;
    TCNT0 = 0;
    OCR0 = 7;
    TIFR = _BV(OCF0);
    TIMSK |= _BV(OCIE0);
    TCCR0 = _BV(WGM01) | _BV(CS02) | _BV(CS01) | _BV(CS00);
}
