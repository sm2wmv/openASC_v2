/* SPDX-License-Identifier: GPL-3.0-or-later
 * PS/2 lines use open-drain behavior: drive low or release to input with pullup.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "keyboard.h"
#include "../atomic.h"
#include "../internal_comm.h"
#include "../internal_comm_commands.h"
static ps2_decoder decoder;
static volatile uint8_t received[16], head, count, sending, tx_bit, tx_byte, tx_parity, edge_seen;
static uint32_t phase_start, last_enable, last_key, last_edge;
static uint8_t request_phase, break_prefix, pending_key, key_ready;
static void data_low(void) { PORTA&=(uint8_t)~(1U<<3); DDRA|=(1U<<3); }
static void data_release(void) { DDRA&=(uint8_t)~(1U<<3); PORTA|=(1U<<3); }
static void clock_low(void) { PORTE&=(uint8_t)~(1U<<6); DDRE|=(1U<<6); }
static void clock_release(void) { DDRE&=(uint8_t)~(1U<<6); PORTE|=(1U<<6); }
void keyboard_init(void)
{
    head=count=sending=tx_bit=edge_seen=0; decoder.bit=0;
    last_enable=UINT32_MAX-60000U; /* Enable scanning on the first foreground poll. */
    last_key=UINT32_MAX-250U;
    data_release(); clock_release();
    EICRB=(EICRB & (uint8_t)~((1U<<ISC61)|(1U<<ISC60))) | (1U<<ISC61);
    EIFR=(1U<<INTF6); EIMSK|=(1U<<INT6);
}
void keyboard_poll(uint32_t now)
{
    uint8_t byte=0, available=0, had_edge;
    OPENASC_ATOMIC { had_edge=edge_seen; edge_seen=0; }
    if (had_edge) last_edge=now;
    if (!sending && (uint32_t)(now-last_edge)>10) { OPENASC_ATOMIC { decoder.bit=0; } }
    if (request_phase==1 && (uint32_t)(now-phase_start)>=1) {
        OPENASC_ATOMIC {
            data_low();
            EIFR=(1U<<INTF6); EIMSK|=(1U<<INT6);
            clock_release();
        }
        request_phase=2; phase_start=now;
    } else if (request_phase==2 && !sending) {
        /* RX of the keyboard's FA response may already have started. */
        request_phase=0;
    } else if (request_phase==2 && (uint32_t)(now-phase_start)>25) {
        OPENASC_ATOMIC { sending=0; decoder.bit=0; data_release(); clock_release(); }
        request_phase=0;
    }
    if (!request_phase && (uint32_t)(now-last_enable)>=60000U) {
        OPENASC_ATOMIC {
            EIMSK&=(uint8_t)~(1U<<INT6); /* Ignore our own inhibit-clock edge. */
            tx_byte=0xf4; tx_parity=0; /* F4 has five ones, odd parity bit is 0. */
            tx_bit=0; sending=1; decoder.bit=0; data_release(); clock_low();
        }
        request_phase=1; phase_start=last_enable=now;
    }
    if (key_ready) {
        if (internal_comm_add_tx_message(INT_COMM_PS2_KEYPRESSED,1,(char *)&pending_key)) key_ready=0;
        return;
    }
    OPENASC_ATOMIC {
        if (count) { byte=received[head]; head=(uint8_t)((head+1)&15); --count; available=1; }
    }
    if (!available) return;
    if (byte==0xf0) break_prefix=1;
    else if (byte!=0xe0) {
        if (break_prefix && (uint32_t)(now-last_key)>250) { pending_key=byte; key_ready=1; last_key=now; }
        break_prefix=0;
    }
}
ISR(INT6_vect)
{
    uint8_t byte;
    edge_seen=1;
    if (sending) {
        if (tx_bit<8) { if (tx_byte&(1U<<tx_bit)) data_release(); else data_low(); }
        else if (tx_bit==8) { if (tx_parity) data_release(); else data_low(); }
        else if (tx_bit==9) data_release();
        else { sending=0; data_release(); decoder.bit=0; }
        ++tx_bit;
    } else if (ps2_receive_bit(&decoder,(PINA&(1U<<3))!=0,&byte)) {
        if (count<16) { received[(head+count)&15]=byte; ++count; }
    }
}
