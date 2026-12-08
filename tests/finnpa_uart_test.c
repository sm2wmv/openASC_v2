#include "amplifiers/finnpa/ctrl_board/usart.h"
#include <avr/io.h>
#include <assert.h>
#include <stdio.h>
uint8_t UCSR0A,UCSR0B,UCSR0C,UDR0,UBRR0H,UBRR0L;
uint8_t UCSR1A,UCSR1B,UCSR1C,UDR1,UBRR1H,UBRR1L;
uint8_t UCSR3A,UCSR3B,UCSR3C,UDR3,UBRR3H,UBRR3L;
int main(void)
{
    usart0_init(7); assert(UBRR0L==7 && !UBRR0H && !(UCSR0B&(1u<<RXCIE0)) && UCSR0C==6);
    usart1_init(15,1); assert(UCSR1C==6 && !(UCSR1B&(1u<<RXCIE1)));
    usart3_init(31,2); assert(UCSR3C==14 && !(UCSR3B&(1u<<RXCIE3)));
    UCSR0A=UCSR1A=UCSR3A=(1u<<RXC0)|(1u<<UDRE0);
    UDR0=12; UDR1=231; UDR3=217;
    assert(usart1_receive_loopback()==231 && UDR1==231 && UDR0==12);
    assert(usart3_receive_loopback()==217 && UDR3==217 && UDR0==12);
    assert(usart0_receive_loopback()==12 && poll_usart0_receive());
    puts("FinnPA UARTs: no unhandled RX interrupts, original formats and per-port loopback passed"); return 0;
}
