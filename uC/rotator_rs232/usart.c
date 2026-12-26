/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2012 Mikael Larsmark, SM2WMV */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <string.h>
#include "../atomic.h"
#include "usart.h"
#include "protocol.h"
#define RX_SIZE 32u
static uint8_t tx[ROTOR_FRAME_MAX], rx[RX_SIZE];
static volatile uint8_t tx_pos, tx_len, rx_head, rx_tail, rx_error;
#ifdef WMV_UPDATE_PROTOTYPE
static volatile uint8_t guarded;
static uint8_t tx_complete(void)
{
    /* tx_len is zero as soon as the last byte reaches UDR. TXC0 only
     * sets once both UDR and the shift register have finished. */
    return !tx_len && (!tx_pos || (UCSR0A&(1<<TXC0)));
}
void usart0_guard(uint8_t enable)
{
    OPENASC_ATOMIC { guarded=enable; rx_tail=rx_head; rx_error=0; }
}
uint8_t usart0_idle(void)
{
    uint8_t idle;
    OPENASC_ATOMIC { idle=tx_complete() && !rx_error && rx_head==rx_tail && !(UCSR0A&(1<<RXC0)); }
    return idle;
}
#endif
void usart0_init(uint16_t baudrate)
{
    UCSR0B=0; UCSR0A=0;
    UBRR0H=(uint8_t)(baudrate>>8); UBRR0L=(uint8_t)baudrate;
    UCSR0C=(1<<UCSZ01)|(1<<UCSZ00);
    tx_pos=tx_len=rx_head=rx_tail=rx_error=0;
#ifdef WMV_UPDATE_PROTOTYPE
    guarded=0;
#endif
    UCSR0B=(1<<RXEN0)|(1<<TXEN0)|(1<<RXCIE0);
}
uint8_t usart0_send_frame(const uint8_t *data, uint8_t length)
{
    uint8_t accepted=0;
    if(!data || !length || length>sizeof(tx)) return 0;
    OPENASC_ATOMIC {
#ifdef WMV_UPDATE_PROTOTYPE
        if(guarded && !tx_complete()) return 0;
        if(guarded) { rx_tail=rx_head; rx_error=0; }
#endif
        if(!tx_len) {
            memcpy(tx,data,length); tx_pos=0; tx_len=length;
            UCSR0B|=(1<<UDRIE0); accepted=1;
        }
    }
    return accepted;
}
int16_t usart0_read(void)
{
    int16_t result=-1;
    OPENASC_ATOMIC {
        if(rx_error) { rx_error=0; rx_tail=rx_head; result=-2; }
        else if(rx_tail!=rx_head) { result=rx[rx_tail]; rx_tail=(rx_tail+1)&(RX_SIZE-1); }
    }
    return result;
}
ISR(USART0_UDRE_vect)
{
    if(tx_len) {
        UDR0=tx[tx_pos++];
        if(tx_pos==tx_len) {
#ifdef WMV_UPDATE_PROTOTYPE
            UCSR0A=(1<<TXC0); /* Clear any previous completion, after writing UDR. */
#endif
            tx_len=0;
        }
    }
    if(!tx_len) UCSR0B&=~(1<<UDRIE0);
}
ISR(USART0_RX_vect)
{
    uint8_t status=UCSR0A, byte=UDR0, next=(rx_head+1)&(RX_SIZE-1);
#ifdef WMV_UPDATE_PROTOTYPE
    if(guarded && !tx_complete()) return; /* Never count a pre-query byte. */
#endif
    if((status&((1<<FE0)|(1<<DOR0)|(1<<UPE0))) || next==rx_tail) rx_error=1;
    else { rx[rx_head]=byte; rx_head=next; }
}
