/*! \file front_panel/rotary_encoder.c
 *  \brief Rotary encoder functions
 *  \ingroup front_panel_group
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2017-11-08
 *  \code #include "front_panel/rotary_encoder.c" \endcode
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

//Parts of this coden is taken from Ben Buxton, https://github.com/buxtronix/arduino/tree/master/libraries/Rotary

#include <avr/pgmspace.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include "board.h"
#include "rotary_encoder.h"
#include "../atomic.h"

#define ENCODER_CW 0x10u
#define ENCODER_CCW 0x20u
#define WAIT_FOR_REST 6u
#define QUEUE_SIZE 32u
/* Preserve the legacy half-step response: one event at both 00 and 11.
 * States 0 and 3 are the 11 and 00 resting phases respectively. */
static const uint8_t transitions[6][4] PROGMEM = {
    {3, 2, 1, 0},
    {3|ENCODER_CCW, 0, 1, 0},
    {3|ENCODER_CW, 2, 0, 0},
    {3, 5, 4, 0},
    {3, 3, 4, ENCODER_CW},
    {3, 5, 3, ENCODER_CCW}
};
static volatile uint8_t state, last_pins, head, count;
/* One bit per direction keeps all 32 events in four bytes. A signed net
 * counter would lose the order of quick reversals at a menu/range boundary. */
static volatile uint8_t directions[QUEUE_SIZE/8u];
static uint8_t pins(void)
{
    uint8_t snapshot=PINE; /* Both phases must come from the same port read. */
    return ((snapshot>>PULSE_SENSOR_BIT1)&1u) | (((snapshot>>PULSE_SENSOR_BIT2)&1u)<<1);
}
static uint8_t rest_state(uint8_t value)
{ return value==0 ? 3 : (value==3 ? 0 : WAIT_FOR_REST); }
void rotary_encoder_init(void)
{
    OPENASC_ATOMIC {
        EIMSK&=(uint8_t)~((1u<<INT6)|(1u<<INT7));
        EICRB=(EICRB & (uint8_t)~((1u<<ISC61)|(1u<<ISC60)|(1u<<ISC71)|(1u<<ISC70))) |
            (1u<<ISC60)|(1u<<ISC70); /* Any logical change on either phase. */
        last_pins=pins(); state=rest_state(last_pins); head=count=0;
        EIFR=(1u<<INTF6)|(1u<<INTF7);
        EIMSK|=(1u<<INT6)|(1u<<INT7);
    }
}
static inline __attribute__((always_inline)) void capture(void)
{
    uint8_t current=pins(), next, slot, mask;
    if(current==last_pins) return;
    if((current^last_pins)==3 || state==WAIT_FOR_REST) {
        /* A two-bit jump has ambiguous direction; restart at a resting phase.
         * Also ignore an incomplete phase that was already present at boot. */
        last_pins=current; state=rest_state(current); return;
    }
    last_pins=current;
    next=pgm_read_byte(&transitions[state][current]); state=next&0x0fu;
    if(!(next&(ENCODER_CW|ENCODER_CCW)) || count==QUEUE_SIZE) return;
    slot=(head+count)&(QUEUE_SIZE-1u); mask=1u<<(slot&7u);
    if(next&ENCODER_CW) directions[slot>>3]|=mask;
    else directions[slot>>3]&=(uint8_t)~mask;
    ++count;
}
ISR(INT6_vect) { capture(); }
#ifdef __AVR__
/* Both phases take the same port snapshot. One shared ISR also avoids duplicate
 * code and the extra register saves required by an out-of-line capture call. */
ISR(INT7_vect, ISR_ALIASOF(INT6_vect));
#else
ISR(INT7_vect) { capture(); }
#endif
unsigned char rotary_encoder_pending(void)
{
    /* A byte load is atomic on AVR. New interrupts append after this snapshot. */
    return count;
}
int rotary_encoder_poll(void)
{
    int movement=0;
    OPENASC_ATOMIC {
        if(count) {
            movement=(directions[head>>3]&(1u<<(head&7u))) ? 1 : -1;
            head=(head+1u)&(QUEUE_SIZE-1u); --count;
        }
    }
    return movement;
}
