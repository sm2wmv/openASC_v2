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
    for(model=RADIO_MODEL_FTDX101;model<=RADIO_MODEL_MAX;++model) {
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
    usart_set_cat_mode(1,1);
    for(i=0;i<256;++i) { radio((uint8_t)i); USART1_UDRE_vect(); assert(UDR1==i); assert(usart_receive(&b)==1 && b==i); }
    radio(0xff); UCSR3A=(1u<<FE3); UDR3=0x11; USART3_RX_vect(); assert(usart_receive(&b)==2);
    usart_set_cat_mode(1,1); quiet(); pc(0xfe); pc(0xfe); pc(0x94); quiet();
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
