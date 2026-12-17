#include "motherboard/keyboard.h"
#include "internal_comm_commands.h"
#include <avr/io.h>
#include <assert.h>
#include <stdio.h>

uint8_t PORTA, DDRA, PINA, PORTE, DDRE, EICRB, EIFR, EIMSK;
static unsigned sent;
static uint8_t last_key, accept=1;
void INT6_vect(void);
unsigned char internal_comm_add_tx_message(unsigned char command,unsigned char length,char *data)
{
    assert(command==INT_COMM_PS2_KEYPRESSED && length==1);
    if(!accept) return 0;
    last_key=(uint8_t)data[0]; ++sent; return 1;
}
static void edge(uint8_t high)
{ PINA=high ? 8 : 0; INT6_vect(); }
static void frame(uint8_t value,uint16_t corrupt)
{
    uint8_t i,parity=1;
    edge(corrupt&1u);
    for(i=0;i<8;++i) { uint8_t bit=(value>>i)&1u; parity^=bit; edge(bit^((corrupt>>(i+1u))&1u)); }
    edge(parity^((corrupt>>9)&1u)); edge(1u^((corrupt>>10)&1u));
}
static void byte(uint8_t value,uint8_t bad_parity) { frame(value,bad_parity ? 1u<<9 : 0); }
static void start(void)
{
    unsigned i;
    keyboard_init(); keyboard_poll(0); assert(DDRE&(1u<<6));
    keyboard_poll(1); assert(!(DDRE&(1u<<6)) && (DDRA&8));
    for(i=0;i<11;++i) edge(0); /* Keyboard clocks out the F4 enable command. */
    keyboard_poll(2); byte(0xfa,0); keyboard_poll(3);
}
static void release(uint8_t key,uint32_t now)
{ byte(0xf0,0); keyboard_poll(now); byte(key,0); keyboard_poll(now+1); keyboard_poll(now+2); }
int main(void)
{
    unsigned before,i;
    start(); release(0x75,300); assert(sent==1 && last_key==0x75);
    before=sent;
    byte(0xf0,0); keyboard_poll(600);
    byte(0x75,1); keyboard_poll(601); /* Lost release code, followed by a make. */
    byte(0x6b,0); keyboard_poll(602); keyboard_poll(603);
    assert(sent==before);
    release(0x6b,900); assert(sent==before+1 && last_key==0x6b);
    before=sent;
    byte(0xf0,0); keyboard_poll(1200); edge(0); edge(1); edge(0); keyboard_poll(1201);
    keyboard_poll(1213); byte(0x74,0); keyboard_poll(1214); keyboard_poll(1215);
    assert(sent==before); /* A partial-frame timeout also invalidates its prefix. */
    for(i=0;i<15;++i) byte(0xfa,0);
    byte(0xf0,0); byte(0x75,0); /* Full FIFO loses the key after a break prefix. */
    for(i=0;i<18;++i) keyboard_poll(1500+i);
    byte(0x74,0); keyboard_poll(1520); keyboard_poll(1521); assert(sent==before);
    accept=0; release(0x74,1800); assert(sent==before);
    accept=1; keyboard_poll(1803); keyboard_poll(1804); assert(sent==before+1 && last_key==0x74);
    before=sent;
    for(i=0;i<11;++i) {
        uint32_t now=2100u+400u*i;
        byte(0xf0,0); keyboard_poll(now); frame(0x75,1u<<i); keyboard_poll(now+1u);
        byte(0x6b,0); keyboard_poll(now+2u); keyboard_poll(now+3u);
        assert(sent==before); /* Every single-bit frame error invalidates the release prefix. */
    }
    start(); before=sent; /* Reinitialization clears pending prefixes and timers. */
    byte(0xf0,0); keyboard_poll(60000); assert(!(DDRE&(1u<<6)));
    byte(0x75,0); keyboard_poll(60001); keyboard_poll(60002);
    assert(sent==before+1 && last_key==0x75); /* Periodic enable must not split a release sequence. */
    keyboard_poll(60003); keyboard_poll(60004);
    for(i=0;i<11;++i) edge(0);
    keyboard_poll(60005); byte(0xfa,0); keyboard_poll(60006);
    before=sent; byte(0xf0,0); keyboard_poll(61000);
    keyboard_poll(61251); byte(0x74,0); keyboard_poll(61252); keyboard_poll(61253);
    assert(sent==before); /* An abandoned prefix must expire even without a damaged frame. */
    puts("PS/2 adapter: release keys, damaged frames, timeout/overflow recovery, queue backpressure and idle enable passed");
    return 0;
}
