/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Fixed-buffer AVR UART adapter.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "usart.h"
#include "../atomic.h"
#define RX_MASK 127u
#define TX_MASK 63u
static volatile uint8_t rx[128], rx_head, rx_tail, rx_lost;
static volatile uint8_t tx1[64], tx1_head, tx1_tail, tx1_started;
static volatile uint8_t tx3[64], tx3_head, tx3_tail, tx3_started;
static volatile uint8_t bridge, radio_model, pc_open, pc_idle, radio_idle, faults;
static void observe(uint8_t byte)
{
    uint8_t next=(rx_head+1u)&RX_MASK;
    if(next==rx_tail) { rx_lost=1; faults|=1; }
    else { rx[rx_head]=byte; rx_head=next; }
}
static void to_pc(uint8_t byte)
{
    uint8_t next=(tx1_head+1u)&TX_MASK;
    if(next==tx1_tail) { faults|=2; return; }
    tx1[tx1_head]=byte; tx1_head=next; tx1_started=1;
    UCSR1A=(1u<<TXC1); UCSR1B|=(1u<<UDRIE1);
}
static void to_radio(uint8_t byte)
{
    uint8_t next=(tx3_head+1u)&TX_MASK;
    if(next==tx3_tail) { faults|=4; return; }
    tx3[tx3_head]=byte; tx3_head=next; tx3_started=1;
    UCSR3A=(1u<<TXC3); UCSR3B|=(1u<<UDRIE3);
}
void usart0_init(unsigned int baudrate)
{
    UCSR0B=0; UBRR0H=baudrate>>8; UBRR0L=baudrate;
    UCSR0A=0; UCSR0C=(1u<<UCSZ01)|(1u<<UCSZ00);
    UCSR0B=(1u<<RXEN0)|(1u<<TXEN0)|(1u<<RXCIE0);
}
void usart1_init(unsigned int baudrate,unsigned char stopbits)
{
    OPENASC_ATOMIC {
        UCSR1B=0; UBRR1H=baudrate>>8; UBRR1L=baudrate;
        UCSR1A=(1u<<TXC1); UCSR1C=(1u<<UCSZ11)|(1u<<UCSZ10)|(stopbits==2 ? (1u<<USBS1) : 0);
        tx1_head=tx1_tail=tx1_started=0;
        UCSR1B=(1u<<RXEN1)|(1u<<TXEN1)|(1u<<RXCIE1);
    }
}
void usart3_init(unsigned int baudrate,unsigned char stopbits)
{
    OPENASC_ATOMIC {
        UCSR3B=0; UBRR3H=baudrate>>8; UBRR3L=baudrate;
        UCSR3A=(1u<<TXC3); UCSR3C=(1u<<UCSZ31)|(1u<<UCSZ30)|(stopbits==2 ? (1u<<USBS3) : 0);
        tx3_head=tx3_tail=tx3_started=0;
        UCSR3B=(1u<<RXEN3)|(1u<<TXEN3)|(1u<<RXCIE3);
    }
}
void usart_set_cat_mode(uint8_t enabled,uint8_t model)
{
    OPENASC_ATOMIC {
        bridge=enabled; radio_model=model; pc_open=0; pc_idle=radio_idle=0;
        rx_head=rx_tail=rx_lost=faults=0;
        tx1_head=tx1_tail=tx1_started=0; tx3_head=tx3_tail=tx3_started=0;
        UCSR1B&=~(1u<<UDRIE1); UCSR3B&=~(1u<<UDRIE3);
    }
}
void usart_1ms_tick(void)
{
    if(pc_idle<255) ++pc_idle;
    if(radio_idle<255) ++radio_idle;
}
uint8_t usart_receive(uint8_t *byte)
{
    uint8_t result=0;
    if(!byte) return 0;
    OPENASC_ATOMIC {
        if(rx_lost) { rx_tail=rx_head; rx_lost=0; result=2; }
        else if(rx_tail!=rx_head) { *byte=rx[rx_tail]; rx_tail=(rx_tail+1u)&RX_MASK; result=1; }
    }
    return result;
}
uint8_t usart1_tx_free(void)
{
    uint8_t count;
    OPENASC_ATOMIC { count=(tx1_tail-tx1_head-1u)&TX_MASK; }
    return count;
}
uint8_t usart1_write(const uint8_t *data,uint8_t length)
{
    uint8_t ok=0,i;
    if(!data || !length || length>TX_MASK) return 0;
    OPENASC_ATOMIC {
        if(length<=((tx1_tail-tx1_head-1u)&TX_MASK)) {
            for(i=0;i<length;++i) to_pc(data[i]);
            ok=1;
        }
    }
    return ok;
}
uint8_t usart1_tx_idle(void)
{
    uint8_t idle;
    OPENASC_ATOMIC { idle=tx1_tail==tx1_head && (!tx1_started || (UCSR1A&(1u<<TXC1))); }
    return idle;
}
uint8_t usart3_poll(const uint8_t *data,uint8_t length)
{
    uint8_t ok=0,i;
    if(!data || !length || length>TX_MASK) return 0;
    OPENASC_ATOMIC {
        if(bridge && !pc_open && pc_idle>=100 && radio_idle>=100 && tx3_head==tx3_tail &&
           (!tx3_started || (UCSR3A&(1u<<TXC3)))) {
            for(i=0;i<length;++i) to_radio(data[i]);
            pc_idle=0; ok=1;
        }
    }
    return ok;
}
uint8_t usart_take_faults(void)
{
    uint8_t result;
    OPENASC_ATOMIC { result=faults; faults=0; }
    return result;
}
ISR(USART1_RX_vect)
{
    uint8_t error=UCSR1A, byte=UDR1;
    if(error&((1u<<FE1)|(1u<<DOR1)|(1u<<UPE1))) {
        if(!bridge) rx_lost=1;
        faults|=1; return;
    }
    if(bridge) {
        pc_idle=0;
        pc_open=radio_model==0 ? byte!=';' : (byte!=0xfd && byte!=0xfc);
        to_radio(byte);
    } else observe(byte);
}
ISR(USART3_RX_vect)
{
    uint8_t error=UCSR3A, byte=UDR3;
    if(!bridge) return;
    if(error&((1u<<FE3)|(1u<<DOR3)|(1u<<UPE3))) { rx_lost=1; faults|=1; return; }
    radio_idle=0; to_pc(byte); observe(byte);
}
ISR(USART1_UDRE_vect)
{
    if(tx1_tail!=tx1_head) { UDR1=tx1[tx1_tail]; tx1_tail=(tx1_tail+1u)&TX_MASK; }
    if(tx1_tail==tx1_head) UCSR1B&=~(1u<<UDRIE1);
}
ISR(USART3_UDRE_vect)
{
    if(tx3_tail!=tx3_head) { UDR3=tx3[tx3_tail]; tx3_tail=(tx3_tail+1u)&TX_MASK; }
    if(tx3_tail==tx3_head) UCSR3B&=~(1u<<UDRIE3);
}
