/*! \file amplifiers/finnpa/ctrl_board/ctrl_board/init.c
 *  \brief Initialization routines for the control board
 *  \ingroup ctrl_board_group 
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2011-02-05
 *  \code #include "4cx1500b/ctrl_board/init.c" \endcode
 */
//    Copyright (C) 2008  Mikael Larsmark, SM2WMV
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include <stdio.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include "usart.h"
#include "board.h"

/* Keep the established nominal timing: ~1 ms scheduler, ~1.58 ms stepper,
 * and ~130 us WMV bus at the board's 14.7456 MHz clock. */
static int console_put(char c,FILE *stream) { (void)stream; usart0_transmit(c); return 0; }
static int console_get(FILE *stream) { (void)stream; return usart0_receive_loopback(); }
void init_usart_computer(void)
{
    usart0_init(7); fdevopen(console_put,console_get);
}
void init_timer_0(void)
{
    TCCR0B=0; TCNT0=0; TCCR0A=1u<<WGM01; OCR0A=14;
    TIFR0=1u<<OCF0A; TIMSK0=1u<<OCIE0A; TCCR0B=(1u<<CS02)|(1u<<CS00);
}
void init_timer_1(void)
{
    TCCR1B=0; TCCR1A=0; TCNT1=0; OCR1A=90;
    TIFR1=1u<<OCF1A; TIMSK1=1u<<OCIE1A;
    /* Hardware clears the counter; no low-before-high 16-bit ISR writes. */
    TCCR1B=(1u<<WGM12)|(1u<<CS12);
}
void init_timer_2(void)
{
    TCCR2B=0; TCNT2=0; TCCR2A=1u<<WGM21; OCR2A=30;
    TIFR2=1u<<OCF2A; TIMSK2=1u<<OCIE2A; TCCR2B=1u<<CS22;
}
void init_ports(void)
{
    /* Set safe output latches before enabling their drivers. */
    PORTJ=0; PORTC=0; PORTL=0; PORTD=0; PORTE=0; PORTG=1u<<5;
    DDRA=0; DDRB=0xf7; DDRC=0xff; DDRD=0xfb;
    DDRE=0xc2; /* PE0 USB RX is input; PE1 USB TX is output. */
    DDRF=0; DDRG=0x1c; DDRH=0xfe; DDRJ=0x7f; DDRK=0; DDRL=0xff;
    PORTH|=(1u<<0)|(1u<<1);
}
