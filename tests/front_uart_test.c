#include <avr/io.h>
#include "front_panel/usart.h"
#include "front_panel/radio_interface.h"
#include "front_panel/cat_stream.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint8_t UCSR0A,UCSR0B,UCSR0C,UBRR0H,UBRR0L;
uint8_t UCSR1A,UCSR1B,UCSR1C,UDR1,UBRR1H,UBRR1L;
uint8_t UCSR3A,UCSR3B,UCSR3C,UDR3,UBRR3H,UBRR3L;
void USART1_RX_vect(void); void USART3_RX_vect(void);
void USART1_UDRE_vect(void); void USART3_UDRE_vect(void);
static void pc(uint8_t b) { UCSR1A=0; UDR1=b; USART1_RX_vect(); }
static void radio(uint8_t b) { UCSR3A=0; UDR3=b; USART3_RX_vect(); }
static void quiet(void) { unsigned i; for(i=0;i<100;++i) usart_1ms_tick(); }
static char pc_wire[4096], radio_wire[4096];
static unsigned pc_size,radio_size;
static cat_stream binary_decoder;
static uint32_t binary_now;
static uint16_t binary_frequency;
static void consume_binary(void)
{
    uint8_t b,r;
    while((r=usart_receive(&b))) {
        if(r==2 || r==USART_RX_INVALIDATE) cat_stream_init(&binary_decoder,binary_decoder.model,0);
        else {
            if(r>USART_RX_BINARY) cat_stream_binary_start(&binary_decoder,r-USART_RX_BINARY);
            cat_stream_byte(&binary_decoder,b,binary_now++,&binary_frequency);
        }
    }
}
static void drain(void)
{
    while(UCSR1B&(1u<<UDRIE1)) { USART1_UDRE_vect(); assert(pc_size+1<sizeof pc_wire); pc_wire[pc_size++]=(char)UDR1; }
    while(UCSR3B&(1u<<UDRIE3)) { USART3_UDRE_vect(); assert(radio_size+1<sizeof radio_wire); radio_wire[radio_size++]=(char)UDR3; }
    pc_wire[pc_size]=radio_wire[radio_size]=0;
    UCSR1A=1u<<TXC1; UCSR3A=1u<<TXC3;
}
static void clear_wires(void) { pc_size=radio_size=0; pc_wire[0]=radio_wire[0]=0; }
static void from_pc(const char *s) { while(*s) { pc((uint8_t)*s++); drain(); } }
static void from_radio(const char *s)
{
    uint8_t byte;
    while(*s) { radio((uint8_t)*s++); drain(); while(usart_receive(&byte)) {} }
}
static void start(uint8_t model)
{ usart_set_cat_mode(1,model); usart1_init(95,1); usart3_init(95,1); clear_wires(); cat_stream_init(&binary_decoder,model,0); }
static void usb_context_reply(void)
{
    uint8_t b;
    from_pc("AI1;FT0;"); quiet(); usart3_poll_continue(1,0); drain();
    assert(!strcmp(pc_wire,"IF;") && !radio_size); clear_wires();
    from_pc("IF001003600000+000000200000;"); quiet(); usart3_poll_continue(1,0); drain();
    assert(!strcmp(pc_wire,"OI;") && !radio_size); clear_wires();
    from_pc("OI001014200000+000000200000;");
    while(usart_receive(&b)) {}
}
static void private_poll_tests(void)
{
    const uint8_t *request=(const uint8_t*)"FT;IF;OI;";
    const char *info="IF001014200000+000000200000;";
    unsigned i,model;
    for(model=RADIO_MODEL_FT2000;model<=RADIO_MODEL_TS590;++model) {
        start((uint8_t)model);
        from_pc("FA;FB;IF;FT;");
        from_radio("FA00014175000;FB00007100000;IFsample;FT1;");
        assert(!strcmp(radio_wire,"FA;FB;IF;FT;") && !strcmp(pc_wire,"FA00014175000;FB00007100000;IFsample;FT1;"));
    }
    start(RADIO_MODEL_FTDX101);
    from_pc("F"); quiet(); assert(!usart3_poll(request,9)); /* Partial logger command. */
    from_pc("T;"); quiet(); assert(!usart3_poll(request,9)); /* Unanswered logger query, even after silence. */
    from_radio("FT0;"); clear_wires(); quiet();
    assert(!usart3_poll(request,9)); drain(); assert(!strcmp(radio_wire,"AI;"));
    from_radio("AI0;"); assert(!pc_size); clear_wires(); quiet();
    assert(usart3_poll(request,9)==1);
    /* A logger command arriving before our TX queue drains follows the whole
     * request. Its identical IF reply must still be delivered exactly once. */
    pc('I'); pc('F'); pc(';'); drain(); from_pc("ID;");
    assert(!strcmp(radio_wire,"FT;IF;OI;IF;ID;"));
    from_radio("FT1;"); from_radio(info); assert(!pc_size);
    from_radio("ID0681;"); assert(!strcmp(pc_wire,"ID0681;"));
    from_radio("OI001007100000+000000200000;");
    from_radio(info); assert(!strcmp(pc_wire,"ID0681;IF001014200000+000000200000;"));
    clear_wires();
    from_radio(info); assert(!pc_size); /* A duplicate private reply is not unsolicited logger traffic. */
    from_pc("if;"); from_radio(info); assert(!strcmp(pc_wire,info)); /* Lowercase logger query. */
    clear_wires(); quiet(); assert(usart3_poll((const uint8_t*)"IF;",3)==1); drain();
    for(i=0;i<2001;++i) usart_1ms_tick();
    assert(usart_take_faults()==8 && !usart3_poll(request,9));
    from_pc("IF;ID;"); from_radio("ID0681;"); from_radio(info);
    assert(!strcmp(pc_wire,"ID0681;")); /* Late own reply stays private after timeout. */
    from_radio(info); assert(!strcmp(pc_wire,"ID0681;IF001014200000+000000200000;"));
    clear_wires(); quiet(); assert(usart3_poll((const uint8_t*)"IF;",3)==1); drain();
    from_radio("IF001014"); quiet(); quiet(); from_radio("200000+000000200000;");
    assert(!pc_size); /* A long inter-byte gap cannot expose the tail of our reply. */
    quiet(); assert(usart3_poll((const uint8_t*)"IF;",3)==1); drain();
    UCSR3A=1u<<FE3; UDR3='I'; USART3_RX_vect(); from_radio("Fbroken;");
    assert(!pc_size && (usart_take_faults()&1));
    from_radio(info); assert(!pc_size); /* Damaged reply did not consume ownership. */
    quiet(); assert(usart3_poll((const uint8_t*)"IF;",3)==1); drain();
    from_radio("I"); quiet(); quiet(); from_radio("F001014200000+000000200000;");
    assert(!pc_size && (usart_take_faults()&8)); /* Not even a damaged one-byte header may leak. */
    from_radio(info); assert(!pc_size);
    start(RADIO_MODEL_TS590); quiet();
    assert(!usart3_poll((const uint8_t*)"IF;FA;FB;FT;",12)); drain(); from_radio("AI0;");
    clear_wires(); quiet(); assert(usart3_poll((const uint8_t*)"IF;FA;FB;FT;",12)==1); drain();
    from_pc("FA;"); from_radio("IF00014175000     +000000 0002000001 ;FA00014175000;FB00007100000;FT1;");
    assert(!pc_size && !strcmp(radio_wire,"IF;FA;FB;FT;FA;"));
    from_radio("FA00014175000;"); assert(!strcmp(pc_wire,"FA00014175000;"));
    start(RADIO_MODEL_ELECRAFT_K3); quiet();
    assert(!usart3_poll((const uint8_t*)"IF;FA;FB;",9)); drain(); from_radio("AI2;");
    assert(!pc_size); clear_wires(); quiet();
    assert(usart_cat_monitoring() && usart3_poll((const uint8_t*)"IF;FA;FB;",9)==2); drain(); assert(!radio_size);
    from_radio("FA00014175000;"); assert(!strcmp(pc_wire,"FA00014175000;")); /* Logger-selected auto-info preserved. */
    from_pc("AI0;"); assert(!usart_cat_monitoring()); clear_wires(); quiet();
    assert(usart3_poll((const uint8_t*)"IF;FA;FB;",9)==1); drain(); assert(!strcmp(radio_wire,"IF;FA;FB;"));
    from_pc("IF;"); /* Even an ambiguous error must not leak our failed poll to this logger. */
    from_radio("?;"); assert(!pc_size && (usart_take_faults()&8));
    assert(!usart3_poll((const uint8_t*)"FA00014175000;",14)); /* Never inject SET commands. */
    start(RADIO_MODEL_FT2000); quiet(); assert(!usart3_poll(request,9)); drain(); from_radio("AI0;");
    clear_wires(); quiet(); assert(usart3_poll(request,9)); drain(); from_pc("IF;OI;FT;");
    from_radio("FT1;IF00114200000+000000200000;OI00107100000+000000200000;");
    assert(!pc_size);
    from_radio("IF00114200000+000000200000;OI00107100000+000000200000;FT1;");
    assert(!strcmp(pc_wire,"IF00114200000+000000200000;OI00107100000+000000200000;FT1;"));
}
static void pc_bytes(const uint8_t *p,unsigned n)
{ while(n--) { pc(*p++); drain(); } }
static void radio_bytes(const uint8_t *p,unsigned n)
{
    uint8_t observed;
    while(n--) {
        radio(*p++); drain(); assert(usart_receive(&observed)==1 && observed==p[-1]);
        assert(!usart_receive(&observed));
    }
}
static void civ_poll_tests(void)
{
    const uint8_t poll[]={0xfe,0xfe,0x94,0xe1,0x1c,3,0xfd};
    uint8_t logger[]={0xfe,0xfe,0x94,0xe0,0x1c,3,0xfd};
    uint8_t answer[]={0xfe,0xfe,0xe1,0x94,0x1c,3,0x99,0x59,0x17,0x14,0,0xfd};
    uint8_t other[sizeof answer], byte;
    const uint8_t ng[]={0xfe,0xfe,0xe1,0x94,0xfa,0xfd};
    unsigned i,k;
    start(RADIO_MODEL_ICOM_TX);
    pc_bytes(logger,3); quiet(); assert(!usart3_poll(poll,sizeof poll));
    pc_bytes(logger+3,sizeof logger-3); quiet(); assert(usart3_poll(poll,sizeof poll)); drain();
    assert(radio_size==sizeof logger+sizeof poll && !memcmp(radio_wire,logger,sizeof logger) && !memcmp(radio_wire+sizeof logger,poll,sizeof poll));
    clear_wires();
    radio_bytes(poll,sizeof poll); assert(!pc_size); /* Private echo. */
    pc_bytes(logger,sizeof logger); /* Same read, different controller, may arrive mid-poll. */
    memcpy(other,answer,sizeof other); other[2]=0xe0;
    radio_bytes(other,sizeof other); assert(pc_size==sizeof other && !memcmp(pc_wire,other,sizeof other));
    clear_wires(); radio_bytes(answer,sizeof answer); assert(!pc_size);
    radio_bytes(answer,sizeof answer); assert(!pc_size); /* Late duplicate stays private. */
    radio_bytes(logger,sizeof logger); assert(pc_size==sizeof logger && !memcmp(pc_wire,logger,sizeof logger)); /* Logger echo preserved. */
    clear_wires(); other[2]=0;
    radio_bytes(other,sizeof other); assert(pc_size==sizeof other && !memcmp(pc_wire,other,sizeof other)); /* Broadcast preserved. */
    clear_wires(); quiet(); assert(usart3_poll(poll,sizeof poll)); drain();
    for(i=0;i<2001;++i) usart_1ms_tick();
    assert(usart_take_faults()==8 && usart3_poll(poll,sizeof poll)); drain(); /* Addressed late replies permit retry. */
    radio_bytes(answer,sizeof answer); assert(!pc_size);
    for(k=1;k<sizeof answer-1;++k) {
        start(RADIO_MODEL_ICOM_TX); quiet(); assert(usart3_poll(poll,sizeof poll)); drain(); clear_wires();
        radio_bytes(answer,k); quiet(); quiet(); radio_bytes(answer+k,sizeof answer-k); assert(!pc_size);
        radio_bytes(answer,sizeof answer); assert(!pc_size); /* Resync after every possible partial header/body. */
    }
    for(k=0;k<sizeof answer;++k) {
        start(RADIO_MODEL_ICOM_TX); quiet(); assert(usart3_poll(poll,sizeof poll)); drain(); clear_wires();
        radio_bytes(answer,k);
        UCSR3A=1u<<FE3; UDR3=answer[k]; USART3_RX_vect(); assert(usart_receive(&byte)==2);
        radio_bytes(answer+k+1,sizeof answer-k-1); assert(!pc_size);
        radio_bytes(answer,sizeof answer); assert(!pc_size);
    }
    start(RADIO_MODEL_ICOM_TX); quiet(); assert(usart3_poll(poll,sizeof poll)); drain(); clear_wires();
    radio_bytes(answer,3); radio_bytes((uint8_t[]){0xfc},1);
    radio_bytes(answer,sizeof answer); assert(!pc_size); /* CI-V collision and fresh preamble. */
    quiet(); assert(usart3_poll(poll,sizeof poll)); drain();
    radio_bytes(ng,sizeof ng); assert(!pc_size && (usart_take_faults()&8)); quiet(); assert(!usart3_poll(poll,sizeof poll));
    other[2]=0xe0; radio_bytes(other,sizeof other); assert(pc_size==sizeof other); /* NAK does not block the logger. */
    start(RADIO_MODEL_ICOM_TX); logger[3]=0xe1;
    pc_bytes(logger,sizeof logger); quiet(); assert(!usart3_poll(poll,sizeof poll) && usart_take_faults()==16);
    radio_bytes(answer,sizeof answer); assert(pc_size==sizeof answer); /* Existing E1 user: monitoring only, no hidden replies. */
    start(RADIO_MODEL_ICOM_TX); quiet();
    assert(!usart3_poll((uint8_t[]){0xfe,0xfe,0x94,0xe1,5,0xfd},6));
    assert(!usart3_poll((uint8_t[]){0xfe,0xfe,0,0xe1,0x1c,3,0xfd},7)); /* No SET or broadcast read injection. */
    assert(!usart3_poll(logger,sizeof logger-1));
    for(i=1;i<=7;++i) assert(!usart3_poll((uint8_t[]){0xfe,0xfe,0x94,0xe1,0x1c,0,0xfd},i)); /* Never key the radio. */
    start(RADIO_MODEL_ICOM); quiet();
    assert(usart3_poll((uint8_t[]){0xfe,0xfe,0x94,0xe1,3,0xfd},6)); drain();
    radio_bytes((uint8_t[]){0xfe,0xfe,0xe1,0x94,3,0,0,7,0,0,0xfd},11); assert(!pc_size);
    radio_bytes((uint8_t[]){0xfe,0xfe,0xe0,0x94,3,0,0,7,0,0,0xfd},11); assert(pc_size==11);
}
static void binary_bytes(const uint8_t *p,unsigned n)
{ while(n--) { radio(*p++); drain(); consume_binary(); } }
static void binary_poll_tests(void)
{
    const uint8_t poll[]={0,0,0,0,0xfa,0,0,0,3,0x10};
    uint8_t flags[]={1,0x20,0,3,0x93,0}, records[32]={0}, reply[37], command[5]={0}, b;
    unsigned model,i,k;
    memcpy(records+1,(uint8_t[]){1,0x5b,0xe6,0x80},4); /* 14.250 MHz */
    memcpy(records+17,(uint8_t[]){0,0xad,0x58,0},4); /* 7.100 MHz */
    records[21]=0xf3; records[22]=0x80; records[25]=1;
    memcpy(reply,flags,5); memcpy(reply+5,records,32);
    for(model=RADIO_MODEL_FT1000MP;model<=RADIO_MODEL_FT1000MKV;++model) {
        start((uint8_t)model); quiet();
        assert(!usart3_poll(poll,5) && !usart3_poll((const uint8_t*)"FT;IF;OI;",9));
        assert(usart3_poll(poll,10)); drain(); assert(radio_size==5 && !memcmp(radio_wire,poll,5));
        pc_bytes(poll,10); assert(radio_size==5); /* Logger's identical reads wait behind our complete replies. */
        binary_bytes(flags,5); assert(!pc_size && radio_size==10 && !memcmp(radio_wire,poll,10));
        binary_bytes(records,31); assert(!pc_size && radio_size==10);
        binary_bytes(records+31,1); assert(!pc_size && radio_size==15);
        assert(cat_stream_tx_frequency(&binary_decoder,&binary_frequency) && binary_frequency==7098);
        binary_bytes(flags,5); binary_bytes(records,32);
        assert(pc_size==37 && !memcmp(pc_wire,reply,37));
        assert(radio_size==20 && !memcmp(radio_wire+10,poll,10) && !usart_take_faults());
        pc_bytes((uint8_t[]){0,0,0,1,0x0f},5); consume_binary(); /* Logger PTT must not clear known TX frequency. */
        assert(cat_stream_tx_frequency(&binary_decoder,&binary_frequency) && binary_frequency==7098);
        pc_bytes((uint8_t[]){0,0,0,0,0x0f},5); consume_binary();
        assert(cat_stream_tx_frequency(&binary_decoder,&binary_frequency) && binary_frequency==7098);
        pc_bytes((uint8_t[]){0,0,0,0,1},5); consume_binary(); /* Split change invalidates until readback. */
        assert(!cat_stream_tx_frequency(&binary_decoder,&binary_frequency));
        clear_wires(); quiet(); assert(usart3_poll(poll,10)); drain();
        for(i=0;i<37;++i) {
            for(k=0;k<1280;++k) usart_1ms_tick(); /* Long configured pacing, without changing the radio setting. */
            binary_bytes(reply+i,1);
        }
        assert(!pc_size && !usart_take_faults());
        /* A partial logger command, however quiet, is never spliced by a poll. */
        clear_wires(); pc_bytes(poll,4); quiet(); assert(!usart3_poll(poll,10) && !radio_size);
        pc_bytes(poll+4,1); assert(radio_size==5); quiet(); assert(!usart3_poll(poll,10));
        binary_bytes(flags,5); assert(pc_size==5 && !memcmp(pc_wire,flags,5));
        /* Monitor mode: full logger dump streams unchanged; no 1863-byte allocation. */
        start((uint8_t)model); command[3]=0; command[4]=0x10; pc_bytes(command,5);
        for(i=0;i<1863;++i) {
            uint8_t value=i<6 ? flags[i] : i>=23 && i<55 ? records[i-23] : (uint8_t)i;
            binary_bytes(&value,1); quiet(); quiet(); if(i<1862) assert(!usart3_poll(poll,10));
            assert((uint8_t)pc_wire[i]==value);
        }
        assert(pc_size==1863 && radio_size==5 && !usart_take_faults());
        assert(cat_stream_tx_frequency(&binary_decoder,&binary_frequency) && binary_frequency==7098);
        /* Every documented short response has a tracked length. */
        for(i=1;i<=4;++i) {
            command[3]=(uint8_t)i; pc_bytes(command,5);
            for(k=0;k<(i==1 ? 1u : i==3 ? 32u : 16u);++k) { b=(uint8_t)k; binary_bytes(&b,1); }
        }
        command[3]=1; command[4]=0xfa; pc_bytes(command,5); binary_bytes(flags,6);
        command[3]=0; command[4]=0xf7; pc_bytes(command,5); binary_bytes(flags,5);
        assert(!usart_take_faults());
    }
    /* A lost private byte must not allow queued logger replies to fill its slot. */
    for(i=0;i<37;++i) {
        start(RADIO_MODEL_FT1000MP); quiet(); assert(usart3_poll(poll,10)); drain();
        pc_bytes(poll,10); binary_bytes(reply,i);
        UCSR3A=1u<<DOR3; UDR3=reply[i]; USART3_RX_vect(); consume_binary();
        binary_bytes(reply+i+1,36-i); pc_bytes(poll,10);
        assert(!pc_size && radio_size==(i<5 ? 5u : 10u) && (usart_take_faults()&1));
        assert(!cat_stream_tx_frequency(&binary_decoder,&binary_frequency));
    }
    for(i=0;i<37;++i) {
        start(RADIO_MODEL_FT1000MKV); quiet(); assert(usart3_poll(poll,10)); drain();
        binary_bytes(reply,i); pc_bytes(poll,10);
        for(k=0;k<2000;++k) usart_1ms_tick();
        consume_binary(); assert(usart_take_faults()==8);
        binary_bytes(reply+i,37-i); assert(!pc_size && !usart3_poll(poll,10));
        assert(!cat_stream_tx_frequency(&binary_decoder,&binary_frequency));
    }
    start(RADIO_MODEL_FT1000MP); quiet(); assert(usart3_poll(poll,10)); drain();
    for(i=0;i<16;++i) pc_bytes(poll,5); /* Command queue overflow never emits a partial command. */
    binary_bytes(reply,37); assert(!pc_size && radio_size==5 && (usart_take_faults()&4));
    start(RADIO_MODEL_FT1000MP); pc_bytes(poll,3);
    UCSR1A=1u<<FE1; UDR1=0; USART1_RX_vect(); pc_bytes(poll,10);
    assert(!radio_size && (usart_take_faults()&1));
    /* Unknown extensions remain transparent after pending private reads finish,
     * but permanently disable injection/decoding until reinitialisation. */
    start(RADIO_MODEL_FT1000MP); quiet(); assert(usart3_poll(poll,10)); drain();
    memcpy(command,(uint8_t[]){0xfd,0xfc,';',0,0xee},5); pc_bytes(command,5);
    binary_bytes(reply,37); assert(!pc_size && radio_size==15 && !memcmp(radio_wire+10,command,5));
    binary_bytes(reply,37); assert(pc_size==37 && !memcmp(pc_wire,reply,37));
    quiet(); assert(!usart3_poll(poll,10) && !cat_stream_tx_frequency(&binary_decoder,&binary_frequency));
    /* Losing foreground observations does not affect the logger's transport. */
    start(RADIO_MODEL_FT1000MP); pc_bytes(poll+5,5);
    for(i=0;i<5;++i) { /* Five VFO replies overflow the 127-byte observation ring. */
        for(k=0;k<32;++k) { radio(records[k]); drain(); }
        if(i<4) pc_bytes(poll+5,5);
    }
    assert(pc_size==160 && usart_receive(&b)==2 && usart_take_faults()==1);
    pc_bytes(poll,10); binary_bytes(reply,37);
    assert(cat_stream_tx_frequency(&binary_decoder,&binary_frequency) && binary_frequency==7098);
}
static void usb_source_tests(void)
{
    uint8_t b;
    unsigned i;
    const uint8_t *request=(const uint8_t*)"FT;IF;OI;";
    start(RADIO_MODEL_FTDX101); usart_set_cat_usb(1); quiet();
    assert(usart3_poll(request,9)==1); assert(!usart_begin_setup()); drain();
    assert(!strcmp(pc_wire,"FT;") && !radio_size); clear_wires();
    from_radio("FA003600000;"); assert(!pc_size && !radio_size && !usart_receive(&b));
    usb_context_reply();
    assert(!pc_size && !radio_size && !usart_cat_monitoring());
    while(usart_receive(&b)) {}
    quiet(); assert(usart3_poll(request,9)==1); drain(); clear_wires();
    // Missing PC/router: poll ownership expires; a later connection can recover.
    from_pc("IF001003");
    for(i=0;i<2001;++i) usart_1ms_tick();
    assert(usart_take_faults()==8 && usart3_poll(request,9)==1); drain(); clear_wires();
    usb_context_reply();
    while(usart_receive(&b)) {}
    quiet(); assert(usart3_control(CAT_CONTROL_SET_PREAMP,2)); drain();
    assert(!strcmp(pc_wire,"PA02;PA0;") && !radio_size); clear_wires();
    from_pc("PA02;"); assert(!pc_size && !radio_size);
    UCSR1A=1u<<TXC1; UCSR3A=1u<<TXC3; assert(usart_begin_setup());
    pc(0xfe); assert(usart_receive(&b)==1 && b==0xfe);
    assert(usart1_write((const uint8_t*)"OK",2)); drain(); assert(!strcmp(pc_wire,"OK"));
    // CI-V responses on USB go to the observer without echoing onto either UART.
    {
        const uint8_t poll[]={0xfe,0xfe,0x94,0xe1,0x1c,3,0xfd};
        const uint8_t reply[]={0xfe,0xfe,0xe1,0x94,0x1c,3,0,0,0x36,0,0,0xfd};
        start(RADIO_MODEL_ICOM_TX); usart_set_cat_usb(1); quiet();
        assert(usart3_poll(poll,sizeof poll)==1); drain(); assert(pc_size==sizeof poll && !memcmp(pc_wire,poll,sizeof poll));
        clear_wires(); pc_bytes(reply,sizeof reply); assert(!pc_size && !radio_size);
        for(i=0;i<sizeof reply;++i) assert(usart_receive(&b)==1 && b==reply[i]);
    }
    // MP/MKV's second complete command also leaves through USB after reply 1.
    {
        const uint8_t poll[]={0,0,0,0,0xfa,0,0,0,3,0x10};
        start(RADIO_MODEL_FT1000MP); usart_set_cat_usb(1); quiet();
        assert(usart3_poll(poll,sizeof poll)); drain(); assert(pc_size==5 && !radio_size); clear_wires();
        for(i=0;i<5;++i) { pc(0); drain(); }
        assert(pc_size==5 && !memcmp(pc_wire,poll+5,5) && !radio_size);
    }
}
static void usb_query_timing_tests(void)
{
    const uint8_t *request=(const uint8_t*)"FT;IF;OI;";
    unsigned i; uint8_t b;
    start(RADIO_MODEL_FTDX101); usart_set_cat_usb(1); quiet();
    assert(usart3_poll(request,9)); drain(); assert(!strcmp(pc_wire,"FT;")); clear_wires();
    from_pc("OI001014200000+000000200000;FT;");
    quiet(); usart3_poll_continue(1,0); drain(); assert(!pc_size); /* Wrong key and echo are not FT status. */
    from_pc("FT0;");
    for(i=0;i<99;++i) {
        usart_1ms_tick();
        if(i%20==0) from_pc("VS0;"); /* Auto-info must not starve the next query. */
        usart3_poll_continue(1,0); drain(); assert(!pc_size);
    }
    usart_1ms_tick(); usart3_poll_continue(0,1); drain(); assert(!pc_size);
    assert(!usart3_poll(request,9) && !usart3_control(CAT_CONTROL_SET_POWER,50));
    usart3_poll_continue(1,1); drain(); assert(!strcmp(pc_wire,"IF;")); clear_wires(); /* Poll-in-TX option. */
    while(usart_receive(&b)) {}
    from_pc("IF001003600000+000000200000;"); quiet(); usart3_poll_continue(1,0); drain();
    assert(!strcmp(pc_wire,"OI;")); clear_wires();
    from_pc("OI001014200000+000000200000;"); quiet(); usart3_poll_continue(1,0); drain(); assert(!pc_size);
    assert(!usart_take_faults());

    start(RADIO_MODEL_FTDX101); usart_set_cat_usb(1); quiet();
    assert(usart3_control(CAT_CONTROL_TX_CONTEXT,0)); drain(); clear_wires(); from_pc("FT0;"); quiet();
    usart3_poll_continue(1,1); drain(); assert(!pc_size); /* Control context always pauses in TX. */
    usart3_poll_continue(1,0); drain(); assert(!strcmp(pc_wire,"IF;")); clear_wires();
    for(i=0;i<2000;++i) usart_1ms_tick();
    assert(usart_take_faults()==8); usart3_poll_continue(1,0); drain(); assert(!pc_size); /* Cancel remainder. */
    from_pc("IF001003600000+000000200000;"); quiet(); usart3_poll_continue(1,0); drain(); assert(!pc_size);
    assert(usart3_poll(request,9)); drain(); assert(!strcmp(pc_wire,"FT;")); clear_wires();
    from_pc("FT0;"); assert(usart_begin_setup()); quiet(); usart3_poll_continue(1,0); drain(); assert(!pc_size);
}
static void usb_preamp_timing_tests(void)
{
    const uint8_t *request=(const uint8_t*)"FT;IF;OI;";
    unsigned i;
    start(RADIO_MODEL_FTDX101); usart_set_cat_usb(1); quiet();
    assert(usart3_poll(request,9)); drain(); assert(!strcmp(pc_wire,"FT;")); clear_wires();
    quiet(); assert(!usart3_control(CAT_CONTROL_FREQ,0)); /* Wait for the sent FT query. */
    from_pc("FT0;");
    for(i=0;i<24;++i) usart_1ms_tick();
    assert(!usart3_control(CAT_CONTROL_FREQ,0));
    usart_1ms_tick(); from_pc("VS");
    assert(!usart3_control(CAT_CONTROL_FREQ,0)); /* Do not enter a partial reply. */
    from_pc("0;"); assert(usart3_control(CAT_CONTROL_FREQ,0));
    drain(); assert(!strcmp(pc_wire,"FA;")); clear_wires(); /* Skip unsent IF/OI. */
    from_pc("FA003503330;");
    for(i=0;i<24;++i) usart_1ms_tick();
    assert(!usart3_control(CAT_CONTROL_PREAMP,0));
    usart_1ms_tick(); assert(usart3_control(CAT_CONTROL_PREAMP,0));
    drain(); assert(!strcmp(pc_wire,"PA0;")); clear_wires(); from_pc("PA01;");
    for(i=0;i<24;++i) usart_1ms_tick();
    assert(!usart3_control(CAT_CONTROL_SET_PREAMP,2));
    usart_1ms_tick(); assert(usart3_control(CAT_CONTROL_SET_PREAMP,2));
    drain(); assert(!strcmp(pc_wire,"PA02;PA0;")); clear_wires(); from_pc("PA02;");
    quiet(); usart3_poll_continue(1,0); drain(); assert(!pc_size); /* No abandoned tail. */
    assert(usart3_poll(request,9)); drain(); assert(!strcmp(pc_wire,"FT;")); /* Next poll starts clean. */
    assert(!usart_take_faults());

    start(RADIO_MODEL_FTDX101); usart_set_cat_usb(1); quiet();
    assert(usart3_control(CAT_CONTROL_TX_CONTEXT,0)); drain(); clear_wires(); from_pc("FT0;");
    quiet(); assert(!usart3_control(CAT_CONTROL_FREQ,0)); /* Power context cannot be preempted. */
    usart3_poll_continue(1,0); drain(); assert(!strcmp(pc_wire,"IF;"));

    start(RADIO_MODEL_FTDX101); quiet();
    assert(!usart3_control(CAT_CONTROL_FREQ,0)); drain(); clear_wires(); from_radio("AI0;"); quiet();
    assert(usart3_control(CAT_CONTROL_FREQ,0)); drain(); clear_wires(); from_radio("FA003503330;");
    for(i=0;i<99;++i) usart_1ms_tick();
    assert(!usart3_control(CAT_CONTROL_PREAMP,0)); /* Inline logger quiet period is unchanged. */
    usart_1ms_tick(); assert(usart3_control(CAT_CONTROL_PREAMP,0));
    drain(); assert(!strcmp(radio_wire,"PA0;"));
}
int main(void)
{
    uint8_t b, frame[64]; unsigned i;
    for(i=0;i<64;++i) frame[i]=(uint8_t)i;
    usart_set_cat_mode(0,0); usart1_init(7,1);
    assert(UBRR1L==7 && !(UCSR1C&(1u<<USBS1)) && usart1_tx_idle());
    for(i=0;i<127;++i) pc((uint8_t)i);
    for(i=0;i<127;++i) { assert(usart_receive(&b)==1); assert(b==i); }
    assert(!usart_receive(&b));
    for(i=0;i<128;++i) pc((uint8_t)i);
    assert(usart_receive(&b)==2 && !usart_receive(&b) && usart_take_faults()==1);
    pc(42); assert(usart_receive(&b)==1 && b==42);
    pc(50); UCSR1A=(1u<<DOR1); UDR1=51; USART1_RX_vect();
    assert(usart_receive(&b)==2 && !usart_receive(&b));
    assert(usart1_write(frame,63) && !usart1_write(frame,1));
    UCSR1A=0; assert(!usart1_tx_idle());
    for(i=0;i<63;++i) { assert(UCSR1B&(1u<<UDRIE1)); USART1_UDRE_vect(); assert(UDR1==i); }
    assert(!(UCSR1B&(1u<<UDRIE1)) && usart1_tx_free()==63 && !usart1_tx_idle());
    UCSR1A=(1u<<TXC1); assert(usart1_tx_idle());
    assert(usart1_write(frame,1)); USART1_UDRE_vect(); assert(UDR1==0); /* Ring wrap. */
    usart_set_cat_mode(1,0); usart1_init(767,2); usart3_init(767,2);
    assert(UBRR1H==2 && UBRR1L==255 && (UCSR1C&(1u<<USBS1)) && UBRR3L==255);
    private_poll_tests();
    civ_poll_tests();
    binary_poll_tests();
    usb_source_tests();
    usb_query_timing_tests();
    usb_preamp_timing_tests();
    start(RADIO_MODEL_FTDX101); usart_set_cat_usb(1); quiet();
    assert(usart3_control(CAT_CONTROL_SET_POWER,50)); drain(); assert(!strcmp(pc_wire,"PC050;PC;"));
    clear_wires(); from_pc("PC050;"); quiet(); assert(!pc_size && !radio_size);
    assert(usart3_control(CAT_CONTROL_TX_CONTEXT,0)); drain(); assert(!strcmp(pc_wire,"FT;"));
    clear_wires(); usb_context_reply();
    start(RADIO_MODEL_ELECRAFT_K3); usart_set_cat_usb(1); quiet();
    assert(usart3_control(CAT_CONTROL_SET_POWER,5)); drain(); assert(!strcmp(pc_wire,"PC005;PC;"));
    clear_wires(); from_pc("PC0500;"); quiet();
    assert(usart3_control(CAT_CONTROL_SET_POWER,100)); drain(); assert(!strcmp(pc_wire,"PC100;PC;"));
    clear_wires(); from_pc("PC1001;"); quiet();
    assert(usart3_control(CAT_CONTROL_IC,0)); drain(); assert(!strcmp(pc_wire,"IC;"));
    start(RADIO_MODEL_FTDX101); quiet();
    assert(!usart3_control(CAT_CONTROL_SET_POWER,50)); drain(); assert(!strcmp(radio_wire,"AI;"));
    from_radio("AI0;"); clear_wires(); quiet();
    from_pc("PC;"); quiet(); assert(!usart3_control(CAT_CONTROL_SET_POWER,50));
    from_radio("PC100;"); assert(!strcmp(pc_wire,"PC100;")); clear_wires(); quiet();
    assert(usart3_control(CAT_CONTROL_SET_POWER,50)); drain(); from_pc("PC;");
    from_radio("PC050;PC050;"); assert(!strcmp(pc_wire,"PC050;")); /* One logger reply stays public. */
    usart_set_cat_mode(1,RADIO_MODEL_ICOM);
    for(i=0;i<256;++i) { radio((uint8_t)i); USART1_UDRE_vect(); assert(UDR1==i); assert(usart_receive(&b)==1 && b==i); }
    radio(0xff); UCSR3A=(1u<<FE3); UDR3=0x11; USART3_RX_vect(); assert(usart_receive(&b)==2);
    usart_set_cat_mode(1,RADIO_MODEL_FT1000); quiet(); pc(0xfe); pc(0xfe); pc(0x94); quiet();
    assert(!usart3_poll(frame,6)); pc(0xfd);
    while(UCSR3B&(1u<<UDRIE3)) USART3_UDRE_vect();
    quiet(); UCSR3A=(1u<<TXC3); assert(!usart3_poll(frame,6)); /* FT-1000D remains unsupported. */
    usart_set_cat_mode(1,1);
    for(i=0;i<64;++i) pc((uint8_t)i);
    assert(usart_take_faults()==4); /* Full ring is never overwritten. */
    for(i=0;i<63;++i) { USART3_UDRE_vect(); assert(UDR3==i); }
    usart_set_cat_mode(1,RADIO_MODEL_FT2000); usart1_init(7,1); usart3_init(7,1);
    pc('F'); pc('A'); pc(';'); assert(!usart_begin_setup());
    drain(); UCSR3A=0; assert(!usart_begin_setup());
    UCSR3A=1u<<TXC3; UCSR1A=1u<<TXC1; assert(usart_begin_setup());
    assert(!usart_receive(&b)); pc(0xfe); assert(usart_receive(&b)==1 && b==0xfe);
    assert(!(UCSR3B&(1u<<UDRIE3)));
    radio('F'); assert(!(UCSR1B&(1u<<UDRIE1)) && !usart_receive(&b));
    usart_set_cat_mode(1,RADIO_MODEL_FT2000); pc('F'); drain();
    UCSR1A=1u<<TXC1; UCSR3A=1u<<TXC3; assert(!usart_begin_setup());
    quiet(); assert(usart_begin_setup());
    puts("Front UART: interrupt-only bridge/TX, ring wrap/full, receive loss, whole polls, command boundaries, setup handover and physical completion passed");
    return 0;
}
