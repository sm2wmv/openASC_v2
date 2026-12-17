/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV. Fixed-buffer AVR UART adapter.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "usart.h"
#include "radio_interface.h"
#include "yaesu_cat.h"
#include "../atomic.h"
#define RX_MASK 127u
#define TX_MASK 63u
#define USB_PREAMP_GAP_MS 25u
static volatile uint8_t rx[128], rx_tag[128], rx_head, rx_tail, rx_lost;
static volatile uint8_t tx1[64], tx1_head, tx1_tail, tx1_started;
static volatile uint8_t tx3[64], tx3_head, tx3_tail, tx3_started;
static volatile uint8_t bridge, cat_usb, radio_model, pc_open, pc_idle, radio_idle, faults;
/* ASCII CAT has no transaction IDs. Track the six read commands we inject,
 * including AI (read only), and never poll over an outstanding logger read.
 * No frame buffer or frequency decoding is used in the IRQ. */
static volatile uint16_t own_reads, filtered_reads, control_read;
static volatile uint8_t pc_reads[11], ai_state, control_epoch;
static volatile uint8_t pc_prefix[4], pc_count, radio_prefix[6], radio_count;
static volatile uint16_t radio_key;
static volatile uint8_t radio_hidden, ai_changed;
static volatile uint8_t civ_used, civ_blocked, civ_target, civ_previous;
static volatile uint16_t poll_age;
static volatile uint8_t usb_queries,usb_query_control;
/* MP/MKV responses have no framing. Serialize whole commands, allowing at
 * most one reply on the wire. The queue holds 15 complete logger commands.
 * Neither ISR searches binary data for ASCII/CI-V terminators. */
#define BIN_MASK 15u
static volatile uint8_t bin_commands[16][5], bin_owners[16], bin_head, bin_tail;
static volatile uint8_t bin_pc[5], bin_count, bin_kind, bin_owned, bin_first;
static volatile uint8_t bin_disabled, bin_poisoned, bin_used;
static volatile uint16_t bin_left, bin_age;
static uint8_t ascii_cat(void)
{ return radio_model==RADIO_MODEL_KENWOOD || (radio_model>=RADIO_MODEL_FT2000 && radio_model<=RADIO_MODEL_TS590); }
static uint8_t binary_cat(void)
{ return radio_model==RADIO_MODEL_FT1000MP || radio_model==RADIO_MODEL_FT1000MKV; }
static uint8_t civ_cat(void)
{ return radio_model==RADIO_MODEL_ICOM || radio_model==RADIO_MODEL_ICOM_TX; }
static uint16_t read_key(uint8_t a,uint8_t b)
{
    if(a=='I' && b=='F') return 1;
    if(a=='F' && b=='A') return 2;
    if(a=='F' && b=='B') return 4;
    if(a=='F' && b=='T') return 8;
    if(a=='O' && b=='I') return 16;
    if(a=='A' && b=='I') return 32;
    if(radio_model==RADIO_MODEL_FTDX101 || radio_model==RADIO_MODEL_ELECRAFT_K3) {
        if(a=='P' && b=='A') return 64;
        if(a=='P' && b=='C') return 512;
        if(radio_model==RADIO_MODEL_ELECRAFT_K3) {
            if(a=='O' && b=='M') return 128;
            if(a=='A' && b=='R') return 256;
            if(a=='I' && b=='C') return 1024;
        }
    }
    return 0;
}
static uint8_t key_index(uint16_t key)
{ uint8_t i=0; while(key>1) { key>>=1; ++i; } return i; }
static uint8_t logger_waiting(void)
{ uint8_t i; for(i=0;i<sizeof pc_reads;++i) if(pc_reads[i]) return 1; return 0; }
static void observe_tag(uint8_t byte,uint8_t tag)
{
    uint8_t next=(rx_head+1u)&RX_MASK;
    if(next==rx_tail) { rx_lost=1; faults|=1; }
    else { rx[rx_head]=byte; rx_tag[rx_head]=tag; rx_head=next; }
}
static void observe(uint8_t byte) { observe_tag(byte,1); }
static void radio_input(uint8_t error,uint8_t byte);
static void to_usb(uint8_t byte)
{
    uint8_t next=(tx1_head+1u)&TX_MASK;
    if(next==tx1_tail) { faults|=2; return; }
    tx1[tx1_head]=byte; tx1_head=next; tx1_started=1;
    UCSR1A=(1u<<TXC1); UCSR1B|=(1u<<UDRIE1);
}
static void to_pc(uint8_t byte) { if(!cat_usb) to_usb(byte); }
static void to_radio(uint8_t byte)
{
    uint8_t next=(tx3_head+1u)&TX_MASK;
    if(cat_usb) { to_usb(byte); return; }
    if(next==tx3_tail) { faults|=4; return; }
    tx3[tx3_head]=byte; tx3_head=next; tx3_started=1;
    UCSR3A=(1u<<TXC3); UCSR3B|=(1u<<UDRIE3);
}
/* Called inside the UART ISR or an atomic block. */
static uint8_t radio_tx_free(void)
{ return cat_usb ? (tx1_tail-tx1_head-1u)&TX_MASK : (tx3_tail-tx3_head-1u)&TX_MASK; }
static uint8_t radio_tx_idle(void)
{
    return cat_usb ? (tx1_head==tx1_tail && (!tx1_started || (UCSR1A&(1u<<TXC1)))) :
        (tx3_head==tx3_tail && (!tx3_started || (UCSR3A&(1u<<TXC3))));
}
/* Called atomically. Only the FTDX101 FT/IF/OI context is scheduled here; all
 * writes, other profiles and the inline logger bridge retain their behavior. */
static void usb_query_next(void)
{
    uint8_t key=(usb_queries&8u) ? 8u : (usb_queries&1u) ? 1u : 16u;
    usb_queries&=~key; own_reads=key; control_read=usb_query_control ? key : 0;
    filtered_reads|=key; poll_age=0; pc_idle=0;
    to_radio(key==8 ? 'F' : key==1 ? 'I' : 'O');
    to_radio(key==8 ? 'T' : key==1 ? 'F' : 'I'); to_radio(';');
}
void usart3_poll_continue(uint8_t polling_allowed,uint8_t transmitting)
{
    if(!usb_queries) return;
    OPENASC_ATOMIC {
        if(bridge && cat_usb && usb_queries && !own_reads && !radio_count &&
           pc_idle>=100 && radio_tx_idle() &&
           (usb_query_control ? !transmitting : polling_allowed)) usb_query_next();
    }
}
static void binary_fault(uint8_t fault)
{
    /* No delimiter can recover a lost byte. Keep all later replies private
     * and stop issuing commands until the user restarts the CAT connection. */
    bin_poisoned=1; faults|=fault; rx_lost=1;
}
static void binary_pump(void)
{
    while(!bin_poisoned && !bin_left && bin_tail!=bin_head &&
          radio_tx_free()>=5) {
        uint8_t i,command[5],kind;
        for(i=0;i<5;++i) command[i]=bin_commands[bin_tail][i];
        kind=bin_disabled ? YAESU_UNKNOWN : yaesu_reply_kind(command);
        bin_owned=bin_owners[bin_tail]; bin_tail=(bin_tail+1u)&BIN_MASK;
        if(kind==YAESU_UNKNOWN) {
            /* A logger extension may have an unknown reply length. Let its
             * traffic through, but never inject another private request. */
            bin_disabled=1; observe_tag(0,USART_RX_INVALIDATE);
        } else {
            bin_kind=kind; bin_left=yaesu_reply_size(kind); bin_first=1; bin_age=0;
            if(kind==YAESU_NONE && yaesu_changes_frequency(command[4])) observe_tag(0,USART_RX_INVALIDATE);
        }
        for(i=0;i<5;++i) to_radio(command[i]);
    }
}
static void binary_enqueue(const uint8_t *command,uint8_t owned)
{
    uint8_t i,next=(bin_head+1u)&BIN_MASK;
    if(next==bin_tail) { binary_fault(4); return; }
    for(i=0;i<5;++i) bin_commands[bin_head][i]=command[i];
    bin_owners[bin_head]=owned; bin_head=next;
}
static void binary_pc_byte(uint8_t byte)
{
    uint8_t i,command[5];
    if(bin_poisoned) return;
    bin_pc[bin_count++]=byte;
    if(bin_count<5) return;
    for(i=0;i<5;++i) command[i]=bin_pc[i];
    bin_count=0; binary_enqueue(command,0); binary_pump();
}
static void binary_radio_byte(uint8_t byte)
{
    if(bin_poisoned) return;
    if(bin_disabled) { to_pc(byte); return; }
    if(!bin_left) {
        if(bin_used) binary_fault(8);
        else { bin_disabled=1; observe_tag(0,USART_RX_INVALIDATE); to_pc(byte); }
        return;
    }
    bin_age=0;
    observe_tag(byte,bin_first ? USART_RX_BINARY+bin_kind : 1); bin_first=0;
    if(!bin_owned) to_pc(byte);
    if(!--bin_left) binary_pump();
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
        bridge=enabled; cat_usb=0; radio_model=model; pc_open=0; pc_idle=radio_idle=0;
        rx_head=rx_tail=rx_lost=faults=0;
        own_reads=filtered_reads=control_read=0; control_epoch=0;
        usb_queries=usb_query_control=0;
        ai_state=pc_count=radio_count=radio_key=radio_hidden=ai_changed=0;
        civ_used=civ_blocked=civ_target=civ_previous=0;
        bin_head=bin_tail=bin_count=bin_kind=bin_owned=bin_first=0;
        bin_disabled=bin_poisoned=bin_used=0; bin_left=bin_age=0;
        poll_age=0;
        { uint8_t i; for(i=0;i<sizeof pc_reads;++i) pc_reads[i]=0; }
        tx1_head=tx1_tail=tx1_started=0; tx3_head=tx3_tail=tx3_started=0;
        UCSR1B&=~(1u<<UDRIE1); UCSR3B&=~(1u<<UDRIE3);
    }
}
void usart_set_cat_usb(uint8_t enabled) { cat_usb=bridge && enabled; }
void usart_1ms_tick(void)
{
    if(pc_idle<255) ++pc_idle;
    if(radio_idle<255) ++radio_idle;
    if(cat_usb && (ascii_cat() || civ_cat()) && radio_idle==101 && radio_count) {
        /* A PC disconnect may cut a response in half. There is no logger
         * forwarding in this mode, so abandon its prefix at the normal
         * decoder's inter-byte timeout and allow the next complete poll. */
        radio_count=radio_hidden=civ_previous=0; radio_key=0;
        observe_tag(0,USART_RX_INVALIDATE);
    }
    if(binary_cat() && bin_left && !bin_poisoned && ++bin_age==2000) binary_fault(8);
    /* A timeout is not permission to leak a late poll reply. ASCII must retain
     * ownership; CI-V retains its reserved address filter across retries. */
    if(own_reads && poll_age<2000 && ++poll_age==2000) {
        faults|=8;
        /* CI-V addresses isolate late replies even after a retry. */
        /* USB has no logger output to leak replies to. Retire a lost request
         * so polling can recover after the PC bridge reconnects. */
        if(civ_cat() || cat_usb) { own_reads=control_read=0; usb_queries=0; }
    }
}
uint8_t usart_begin_setup(void)
{
    uint8_t ready=0;
    OPENASC_ATOMIC {
        if(tx1_head==tx1_tail && tx3_head==tx3_tail &&
           (!tx1_started || (UCSR1A&(1u<<TXC1))) &&
           (!tx3_started || (UCSR3A&(1u<<TXC3))) &&
           (!bridge || !pc_open || pc_idle>=100)) {
            usart_set_cat_mode(0,0); ready=1;
        }
    }
    return ready;
}
uint8_t usart_receive(uint8_t *byte)
{
    uint8_t result=0;
    if(!byte) return 0;
    OPENASC_ATOMIC {
        if(rx_lost) { rx_tail=rx_head; rx_lost=0; result=2; }
        else if(rx_tail!=rx_head) { *byte=rx[rx_tail]; result=rx_tag[rx_tail]; rx_tail=(rx_tail+1u)&RX_MASK; }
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
            for(i=0;i<length;++i) to_usb(data[i]);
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
uint8_t usart_cat_monitoring(void) { return !cat_usb && ascii_cat() && ai_state==2; }
uint8_t usart3_poll(const uint8_t *data,uint8_t length)
{
    uint8_t ok=0,i,keys=0,key;
    if(!data || !length || length>TX_MASK) return 0;
    if(binary_cat()) {
        /* Exactly the two read-only requests used by this profile. */
        if(length!=10 || data[0] || data[1] || data[2] || data[3] || data[4]!=0xfa ||
           data[5] || data[6] || data[7] || data[8]!=3 || data[9]!=0x10) return 0;
        OPENASC_ATOMIC {
            if(bridge && !bin_disabled && !bin_poisoned && !bin_left && !bin_count && bin_head==bin_tail &&
               pc_idle>=100 && radio_idle>=100 && radio_tx_idle()) {
                bin_used=1; binary_enqueue(data,1); binary_enqueue(data+5,1);
                binary_pump(); pc_idle=0; ok=1;
            }
        }
        return ok;
    }
    if(ascii_cat()) {
        if(length%3) return 0;
        for(i=0;i<length;i+=3) {
            key=read_key(data[i],data[i+1]);
            if(!key || key>=32 || (keys&key) || data[i+2]!=';') return 0;
            keys|=key;
        }
    } else if(civ_cat()) {
        /* Only the two documented read-only frequency requests may be injected. */
        if(data[0]!=0xfe || length<6 || data[1]!=0xfe || !data[2] || data[2]>=0xe0 ||
           data[3]!=RADIO_CIV_CONTROLLER || data[length-1]!=0xfd) return 0;
        if(radio_model==RADIO_MODEL_ICOM ? (length!=6 || data[4]!=3) :
           (length!=7 || data[4]!=0x1c || data[5]!=3)) return 0;
    } else return 0; /* Unsupported models cannot inject arbitrary bytes. */
    OPENASC_ATOMIC {
        if(bridge && !pc_open && pc_idle>=100 && (cat_usb || radio_idle>=100) && radio_tx_idle() &&
           !own_reads && !usb_queries && !logger_waiting() && !radio_count) {
            if(civ_cat()) {
                if(!civ_blocked) {
                    civ_used=1; civ_target=data[2]; own_reads=1; poll_age=0;
                    for(i=0;i<length;++i) to_radio(data[i]);
                    pc_idle=0; ok=1;
                }
            } else if(keys && ai_state==2 && !cat_usb) ok=2; /* Logger enabled auto-info: monitor it. */
            else if(keys && !ai_state && !cat_usb) {
                /* Check auto-info without changing a logger's radio settings. */
                own_reads=32; filtered_reads|=32; poll_age=0; ai_changed=0;
                to_radio('A'); to_radio('I'); to_radio(';'); pc_idle=0;
            } else if(cat_usb && radio_model==RADIO_MODEL_FTDX101 && keys==25) {
                usb_queries=keys; usb_query_control=0; usb_query_next(); ok=1;
            } else {
                own_reads=keys; filtered_reads|=keys; poll_age=0;
                for(i=0;i<length;++i) to_radio(data[i]);
                pc_idle=0; ok=1;
            }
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
uint8_t usart_control_epoch(void) { return control_epoch; }
uint8_t usart3_control(uint8_t operation,uint8_t value)
{
    uint8_t data[16],n=0,i,ok=0,preamp;
    uint16_t key=0;
    if(radio_model!=RADIO_MODEL_FTDX101 && radio_model!=RADIO_MODEL_ELECRAFT_K3) return 0;
    if(operation==CAT_CONTROL_TX_CONTEXT) {
        const char *request=radio_model==RADIO_MODEL_FTDX101 ? "FT;IF;OI" : "IF;FA;FB";
        for(i=0;i<8;++i) data[n++]=request[i];
        key=radio_model==RADIO_MODEL_FTDX101 ? 25 : 7;
    } else if(operation==CAT_CONTROL_IC && radio_model==RADIO_MODEL_ELECRAFT_K3) {
        data[n++]='I'; data[n++]='C'; key=1024;
    } else if(operation==CAT_CONTROL_SET_POWER) {
        key=512;
        if(!value || (radio_model==RADIO_MODEL_FTDX101 ? value<5 || value>200 : value>110)) return 0;
        data[n++]='P'; data[n++]='C'; data[n++]='0'+value/100u;
        data[n++]='0'+value/10u%10u; data[n++]='0'+value%10u; data[n++]=';';
        data[n++]='P'; data[n++]='C';
    } else if(operation==CAT_CONTROL_FREQ) { data[n++]='F'; data[n++]='A'; key=2; }
    else if(operation==CAT_CONTROL_OPTIONS && radio_model==RADIO_MODEL_ELECRAFT_K3) {
        data[n++]='O'; data[n++]='M'; key=128;
    } else if(operation==CAT_CONTROL_RX_PATH && radio_model==RADIO_MODEL_ELECRAFT_K3) {
        data[n++]='A'; data[n++]='R'; key=256;
    } else if(operation==CAT_CONTROL_PREAMP || operation==CAT_CONTROL_SET_PREAMP) {
        if(value>2) return 0;
        key=64;
        if(operation==CAT_CONTROL_SET_PREAMP) {
            data[n++]='P'; data[n++]='A';
            if(radio_model==RADIO_MODEL_FTDX101) data[n++]='0';
            data[n++]='0'+value; data[n++]=';';
        }
        data[n++]='P'; data[n++]='A';
        if(radio_model==RADIO_MODEL_FTDX101) data[n++]='0';
    } else return 0;
    data[n++]=';';
    OPENASC_ATOMIC {
        preamp=cat_usb && radio_model==RADIO_MODEL_FTDX101 &&
            (operation==CAT_CONTROL_FREQ || operation==CAT_CONTROL_PREAMP || operation==CAT_CONTROL_SET_PREAMP);
        if(bridge && !pc_open && pc_idle>=(preamp ? USB_PREAMP_GAP_MS : 100u) &&
           (cat_usb || radio_idle>=100) && radio_tx_idle() && !own_reads &&
           (!usb_queries || (preamp && !usb_query_control)) && !logger_waiting() && !radio_count) {
            /* A user preamp action can replace the unsent part of a routine
             * USB poll. Never interrupt a sent query or a power context check.
             * All replies and command boundaries still drain before sending. */
            if(preamp) usb_queries=0;
            if(!ai_state && !cat_usb) {
                own_reads=32; filtered_reads|=32; poll_age=0; ai_changed=0;
                to_radio('A'); to_radio('I'); to_radio(';');
            } else if(cat_usb && radio_model==RADIO_MODEL_FTDX101 && operation==CAT_CONTROL_TX_CONTEXT) {
                usb_queries=(uint8_t)key; usb_query_control=1; usb_query_next(); ok=1;
            } else {
                own_reads=control_read=key; filtered_reads|=key; poll_age=0;
                for(i=0;i<n;++i) to_radio(data[i]);
                ok=1;
            }
            pc_idle=0;
        }
    }
    return ok;
}
ISR(USART1_RX_vect)
{
    uint8_t error=UCSR1A, byte=UDR1;
    if(bridge && cat_usb) { radio_input(error&((1u<<FE1)|(1u<<DOR1)|(1u<<UPE1)),byte); return; }
    if(error&((1u<<FE1)|(1u<<DOR1)|(1u<<UPE1))) {
        if(bridge && binary_cat()) { binary_fault(1); return; }
        if(!bridge) rx_lost=1;
        else { pc_open=1; pc_count=255; }
        faults|=1; return;
    }
    if(bridge) {
        pc_idle=0;
        if(binary_cat()) { binary_pc_byte(byte); return; }
        pc_open=ascii_cat() ? byte!=';' : (byte!=0xfd && byte!=0xfc);
        if(ascii_cat()) {
            if(byte==';') {
                uint16_t key=pc_count>=2 ? read_key(pc_prefix[0],pc_prefix[1]) : 0;
                uint8_t read=key && (key==64 && radio_model==RADIO_MODEL_FTDX101 ?
                    pc_count==3 && pc_prefix[2]=='0' : pc_count==2);
                if(read) {
                    uint8_t index=key_index(key);
                    if(pc_reads[index]<255) ++pc_reads[index]; else faults|=8;
                }
                if(!read) ++control_epoch; /* A logger action may change receiver context. */
                if(key==32 && pc_count==3 && pc_prefix[2]>='0' && pc_prefix[2]<='9') {
                    ai_state=pc_prefix[2]=='0' ? 1 : 2; ai_changed=1;
                }
                pc_count=0;
            } else {
                if(pc_count<3) pc_prefix[pc_count]=byte>='a' && byte<='z' ? byte-'a'+'A' : byte;
                if(pc_count<255) ++pc_count;
            }
        } else if(civ_cat()) {
            /* Reserve E1 before injecting anything. Monitor mode remains fully
             * transparent when a logger already uses that controller address. */
            if(byte==0xfd || byte==0xfc) pc_count=0;
            else if(byte==0xfe && pc_count && pc_prefix[(pc_count<4 ? pc_count : 4)-1]==0xfe) {
                pc_prefix[0]=pc_prefix[1]=0xfe; pc_count=2;
            } else {
                if(pc_count<4) pc_prefix[pc_count]=byte;
                if(pc_count<255) ++pc_count;
                if(pc_count==4 && pc_prefix[0]==0xfe && pc_prefix[1]==0xfe && byte==RADIO_CIV_CONTROLLER) {
                    civ_blocked=1; faults|=16;
                }
            }
        }
        to_radio(byte);
    } else observe(byte);
}
/* CI-V needs only its fixed header buffered in the IRQ. Long scope/data
 * messages then stream through without allocating a radio-frame buffer. */
static void civ_radio_byte(uint8_t byte)
{
    uint8_t previous=civ_previous,i;
    /* Until openASC has polled, preserve even wake-up preambles and bus noise
     * byte-for-byte. The header state is still needed for a quiet poll slot. */
    if(!civ_used) to_pc(byte);
    civ_previous=byte;
    if(byte==0xfe && previous==0xfe) {
        radio_prefix[0]=radio_prefix[1]=0xfe; radio_count=2; radio_hidden=0;
        return;
    }
    if(byte==0xfd || byte==0xfc) {
        if(civ_used && radio_count>=4 && !radio_hidden) to_pc(byte);
        if(byte==0xfd && radio_count>=5 && radio_prefix[2]==RADIO_CIV_CONTROLLER &&
           radio_prefix[3]==civ_target && radio_count<255) {
            if(radio_count==5 && radio_prefix[4]==0xfa) {
                own_reads=0; civ_blocked=1; faults|=8; /* Unsupported read: do not fall back to RX as TX. */
            } else if((radio_model==RADIO_MODEL_ICOM && radio_count==10 && radio_prefix[4]==3) ||
                      (radio_model==RADIO_MODEL_ICOM_TX && radio_count==11 && radio_prefix[4]==0x1c && radio_prefix[5]==3)) own_reads=0;
        }
        radio_count=radio_hidden=civ_previous=0;
        return;
    }
    if(!radio_count && byte!=0xfe) return; /* No unframed private tails after corruption. */
    if(radio_count==1 && byte!=0xfe) { radio_count=0; return; }
    if(radio_count<sizeof radio_prefix) radio_prefix[radio_count]=byte;
    if(radio_count<255) ++radio_count;
    if(radio_count==4) {
        radio_hidden=civ_used && (radio_prefix[2]==RADIO_CIV_CONTROLLER || radio_prefix[3]==RADIO_CIV_CONTROLLER);
        if(civ_used && !radio_hidden) for(i=0;i<4;++i) to_pc(radio_prefix[i]);
    } else if(civ_used && radio_count>4 && !radio_hidden) to_pc(byte);
}
ISR(USART3_RX_vect)
{
    uint8_t error=UCSR3A, byte=UDR3;
    if(cat_usb) return;
    radio_input(error&((1u<<FE3)|(1u<<DOR3)|(1u<<UPE3)),byte);
}
static void radio_input(uint8_t error,uint8_t byte)
{
    if(!bridge) return;
    if(error) {
        if(binary_cat()) { binary_fault(1); return; }
        rx_lost=1; faults|=1;
        if(ascii_cat()) { radio_count=2; radio_hidden=1; radio_key=0; }
        else if(civ_cat()) { radio_count=255; radio_hidden=1; civ_previous=0; }
        return;
    }
    if(binary_cat()) { radio_idle=0; binary_radio_byte(byte); return; }
    if(civ_cat()) {
        if(radio_idle>100 && radio_count && radio_count<4) {
            radio_count=255; radio_hidden=1; civ_previous=0; faults|=8;
        }
        radio_idle=0; observe(byte); civ_radio_byte(byte); return;
    }
    /* A single buffered header byte must not join an unrelated later frame.
     * An already hidden damaged reply stays hidden through its terminator. */
    if(radio_idle>100 && !radio_hidden) {
        if(radio_count && filtered_reads) {
            /* Ownership cannot be decided from one damaged header byte.
             * Discard through the terminator instead of leaking that byte. */
            radio_count=2; radio_hidden=1; radio_key=0; faults|=8;
        } else {
            if(radio_count==1) to_pc(radio_prefix[0]);
            radio_count=radio_key=0;
        }
    }
    radio_idle=0; observe(byte);
    if(!ascii_cat()) { to_pc(byte); return; }
    if(byte==';') {
        if(radio_count<2 || (radio_count==2 && radio_key==64)) {
            /* Error replies to our reads are private too. Missing response
             * bits remain owned; normal logger commands can still pass. */
            uint8_t hide=own_reads!=0;
            if(!hide) {
                if(radio_count) to_pc(radio_prefix[0]);
                if(radio_count==2) to_pc(radio_prefix[1]);
                to_pc(byte);
            } else faults|=8;
        } else {
            if(radio_key==32 && radio_count==3 && radio_prefix[2]>='0' && radio_prefix[2]<='9' &&
               (!(own_reads&32) || !ai_changed)) ai_state=radio_prefix[2]=='0' ? 1 : 2;
            if(!radio_hidden) {
                to_pc(byte);
                if(radio_key && pc_reads[key_index(radio_key)]) --pc_reads[key_index(radio_key)];
            }
            if(cat_usb && radio_model==RADIO_MODEL_FTDX101 && (own_reads&radio_key) &&
               (radio_key==8 || radio_key==1 || radio_key==16)) {
                /* An echo or truncated response must not advance the sequence.
                 * Full frequency/offset validation remains in the decoder. */
                if(radio_key==8 ? radio_count==3 && radio_prefix[2]>='0' && radio_prefix[2]<='1' : radio_count==27) {
                    own_reads&=~radio_key; control_read&=~radio_key; pc_idle=0;
                }
            } else {
                if(cat_usb && (own_reads&radio_key)) pc_idle=0;
                own_reads&=~radio_key; control_read&=~radio_key;
            }
        }
        radio_count=radio_key=radio_hidden=0;
    } else {
        if(radio_count<3) radio_prefix[radio_count]=byte;
        if(radio_count<255) ++radio_count;
        if(radio_count==2) {
            radio_key=read_key(radio_prefix[0],radio_prefix[1]);
            /* PA's third character distinguishes MAIN from SUB. Delay the
             * header until it is known; SUB replies always pass unchanged. */
            if(radio_key==64) return;
            radio_hidden=radio_key && ((own_reads&radio_key) ||
                ((filtered_reads&radio_key) && ai_state!=2 && !pc_reads[key_index(radio_key)]));
            if(ai_state==2 && (control_read&radio_key)) radio_hidden=0;
            if(!radio_hidden) { to_pc(radio_prefix[0]); to_pc(byte); }
        } else if(radio_count==3 && radio_key==64) {
            if(radio_model==RADIO_MODEL_FTDX101 ? byte!='0' : (byte<'0' || byte>'2')) radio_key=0;
            radio_hidden=radio_key && ((own_reads&radio_key) ||
                ((filtered_reads&radio_key) && ai_state!=2 && !pc_reads[key_index(radio_key)]));
            /* Auto-info has no request IDs. Keep its updates visible to the
             * logger, while the foreground observes the same current state. */
            if(ai_state==2 && (control_read&radio_key)) radio_hidden=0;
            if(!radio_hidden) { to_pc(radio_prefix[0]); to_pc(radio_prefix[1]); to_pc(byte); }
        } else if(radio_count>2 && !radio_hidden) to_pc(byte);
    }
}
ISR(USART1_UDRE_vect)
{
    if(tx1_tail!=tx1_head) { UDR1=tx1[tx1_tail]; tx1_tail=(tx1_tail+1u)&TX_MASK; }
    if(cat_usb && binary_cat()) binary_pump();
    if(tx1_tail==tx1_head) UCSR1B&=~(1u<<UDRIE1);
}
ISR(USART3_UDRE_vect)
{
    if(tx3_tail!=tx3_head) { UDR3=tx3[tx3_tail]; tx3_tail=(tx3_tail+1u)&TX_MASK; }
    if(!cat_usb && binary_cat()) binary_pump();
    if(tx3_tail==tx3_head) UCSR3B&=~(1u<<UDRIE3);
}
