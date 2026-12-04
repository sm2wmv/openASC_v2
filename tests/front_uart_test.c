#include <avr/io.h>
#include "front_panel/usart.h"
#include "front_panel/radio_interface.h"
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
{ usart_set_cat_mode(1,model); usart1_init(95,1); usart3_init(95,1); clear_wires(); }
static void private_poll_tests(void)
{
    const uint8_t *request=(const uint8_t*)"FT;IF;OI;";
    const char *info="IF001014200000+000000200000;";
    unsigned i,model;
    for(model=RADIO_MODEL_FTDX101;model<=RADIO_MODEL_TS590;++model) {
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
    assert(usart3_poll((const uint8_t*)"IF;FA;FB;",9)==2); drain(); assert(!radio_size);
    from_radio("FA00014175000;"); assert(!strcmp(pc_wire,"FA00014175000;")); /* Logger-selected auto-info preserved. */
    from_pc("AI0;"); clear_wires(); quiet();
    assert(usart3_poll((const uint8_t*)"IF;FA;FB;",9)==1); drain(); assert(!strcmp(radio_wire,"IF;FA;FB;"));
    from_pc("IF;"); /* Even an ambiguous error must not leak our failed poll to this logger. */
    from_radio("?;"); assert(!pc_size && (usart_take_faults()&8));
    assert(!usart3_poll((const uint8_t*)"FA00014175000;",14)); /* Never inject SET commands. */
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
    usart_set_cat_mode(1,RADIO_MODEL_ICOM);
    for(i=0;i<256;++i) { radio((uint8_t)i); USART1_UDRE_vect(); assert(UDR1==i); assert(usart_receive(&b)==1 && b==i); }
    radio(0xff); UCSR3A=(1u<<FE3); UDR3=0x11; USART3_RX_vect(); assert(usart_receive(&b)==2);
    usart_set_cat_mode(1,RADIO_MODEL_FT1000); quiet(); pc(0xfe); pc(0xfe); pc(0x94); quiet();
    assert(!usart3_poll(frame,6)); pc(0xfd);
    while(UCSR3B&(1u<<UDRIE3)) USART3_UDRE_vect();
    quiet(); UCSR3A=(1u<<TXC3); assert(usart3_poll(frame,6));
    usart_set_cat_mode(1,1);
    for(i=0;i<64;++i) pc((uint8_t)i);
    assert(usart_take_faults()==4); /* Full ring is never overwritten. */
    for(i=0;i<63;++i) { USART3_UDRE_vect(); assert(UDR3==i); }
    puts("Front UART: interrupt-only bridge/TX, ring wrap/full, receive loss, whole polls, command boundaries and physical completion passed");
    return 0;
}
