#include <avr/io.h>
#include "front_panel/usart.h"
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
    assert(!usart3_poll((uint8_t*)"IF;",3)); quiet();
    pc('F'); USART3_UDRE_vect(); assert(UDR3=='F'); UCSR3A=(1u<<TXC3);
    quiet(); assert(!usart3_poll((uint8_t*)"IF;",3)); /* Never insert into a partial PC command. */
    pc('A'); pc(';'); USART3_UDRE_vect(); assert(UDR3=='A'); USART3_UDRE_vect(); assert(UDR3==';');
    quiet(); UCSR3A=0; assert(!usart3_poll((uint8_t*)"IF;",3));
    UCSR3A=(1u<<TXC3); assert(usart3_poll((uint8_t*)"IF;",3));
    pc('I'); pc('D'); pc(';'); /* PC input during our request must follow the entire request. */
    for(i=0;i<6;++i) { USART3_UDRE_vect(); assert(UDR3==(uint8_t)"IF;ID;"[i]); }
    for(i=0;i<256;++i) { radio((uint8_t)i); USART1_UDRE_vect(); assert(UDR1==i); assert(usart_receive(&b)==1 && b==i); }
    radio(0xff); UCSR3A=(1u<<FE3); UDR3=0x11; USART3_RX_vect(); assert(usart_receive(&b)==2);
    usart_set_cat_mode(1,1); quiet(); pc(0xfe); pc(0xfe); pc(0x94); quiet();
    assert(!usart3_poll(frame,6)); pc(0xfd);
    while(UCSR3B&(1u<<UDRIE3)) USART3_UDRE_vect();
    quiet(); UCSR3A=(1u<<TXC3); assert(usart3_poll(frame,6));
    usart_set_cat_mode(1,0);
    for(i=0;i<64;++i) pc((uint8_t)i);
    assert(usart_take_faults()==4); /* Full ring is never overwritten. */
    for(i=0;i<63;++i) { USART3_UDRE_vect(); assert(UDR3==i); }
    puts("Front UART: interrupt-only bridge/TX, ring wrap/full, receive loss, whole polls, command boundaries and physical completion passed");
    return 0;
}
