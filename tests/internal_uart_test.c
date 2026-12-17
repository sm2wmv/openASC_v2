#include "internal_comm.h"
#include <avr/io.h>
#include <assert.h>
#include <stdio.h>
uint8_t UCSR0A,UCSR0B,UDR0;
static unsigned received;
void USART0_RX_vect(void);
void USART0_UDRE_vect(void);
void USART0_TX_vect(void);
static void on_receive(struct_comm_interface_msg m)
{ assert(m.cmd==0xc4 && !m.length); ++received; }
static void feed(uint8_t command)
{
    uint8_t bytes[]={0xfe,0xfe,command,command,0,0xfd},i;
    for(i=0;i<sizeof bytes;++i) { UCSR0A=0; UDR0=bytes[i]; USART0_RX_vect(); }
}
static void load_frame(void)
{
    unsigned n=0;
    while(UCSR0B&(1u<<5)) { USART0_UDRE_vect(); assert(++n<=6); }
    assert(n==6 && (UCSR0B&(1u<<6)) && !internal_comm_tx_idle());
}
int main(void)
{
    unsigned i;
    internal_comm_init(on_receive,0); UCSR0B=(1u<<7)|(1u<<4)|(1u<<3);
    assert(internal_comm_tx_idle());
    assert(internal_comm_add_tx_message(0x21,0,0) && !internal_comm_tx_idle());
    assert(internal_comm_poll_tx_queue()); load_frame();
    feed(0xfa); assert(!internal_comm_tx_idle()); /* ACK does not replace physical TX completion. */
    USART0_TX_vect(); assert(internal_comm_tx_idle() && !internal_comm_check_critical_cmd_state());
    feed(0xc4); assert(!internal_comm_tx_idle());
    internal_comm_poll_rx_queue(); assert(received==1 && !internal_comm_tx_idle());
    assert(internal_comm_poll_tx_queue()); load_frame(); USART0_TX_vect(); assert(internal_comm_tx_idle());
    assert(internal_comm_add_tx_message(0x21,0,0)); assert(internal_comm_poll_tx_queue());
    for(i=0;i<100;++i) internal_comm_1ms_timer();
    internal_comm_poll_tx_queue();
    assert(internal_comm_tx_idle() && internal_comm_check_critical_cmd_state());
    puts("Internal UART: restart drain waits for queued commands, ACK replies and final TX completion; idle never hides failed relay delivery");
    return 0;
}
