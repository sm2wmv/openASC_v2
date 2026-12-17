/* SPDX-License-Identifier: GPL-3.0-or-later
 * Compile the original WMV implementation and unchanged driver command/PTT
 * function bodies. The runner extracts them from the pinned original commit.
 * GPIO registers and UART delivery are simulated, not AVR instruction timing.
 */
#include <assert.h>
#include <string.h>
#include "legacy_driver_adapter.h"
#define BUS_TX_QUEUE_SIZE 12
#define BUS_RX_QUEUE_SIZE 8
#define ISR_BUS_USART_RECV legacy_receive
#define ISR_BUS_USART_DATA legacy_empty
#define ISR_BUS_USART_TRANS legacy_complete
#define ISR_BUS_TIMER_COMPARE legacy_driver_tick
#define UDR_DATA UDR2
/* Keep the old receiver separate from the new sender's application facade. */
#define bus_get_address legacy_bus_get_address
#define bus_allowed_to_send legacy_bus_allowed_to_send
#define bus_add_tx_message legacy_bus_add_tx_message
#define bus_check_critical_cmd_state legacy_bus_critical_pending
#include "wmv_bus/bus.c"
#include "driver_unit_v2/main.h"
driver_status_struct driver_status;
#include "driver_unit_v2/handlers.inc"
uint8_t UCSR2A,UCSR2B,UCSR2C,UDR2,UBRR2H,UBRR2L,TCNT2,TIFR2;
uint8_t PORTA,PORTB,PORTC,PORTD,PORTG;
static uint8_t wire[24],wire_length;
void bus_ping_init(void) {}
void bus_ping_new_stamp(unsigned char from,unsigned char type,unsigned char n,unsigned char *data)
{ (void)from; (void)type; (void)n; (void)data; }
void bus_usart_init(unsigned int baud) { assert(baud==15); }
unsigned char bus_usart_transmit(unsigned char value)
{ assert(wire_length<sizeof wire); wire[wire_length++]=value; return 0; }
void legacy_driver_init(void)
{
    memset(&driver_status,0,sizeof driver_status);
    PORTA=PORTB=PORTC=PORTD=PORTG=wire_length=0;
    bus_set_address(3); bus_init();
    queue_drop_all_bus_tx(); queue_drop_all_bus_rx();
    counter_130us=counter_sync_timeout=counter_master_last_sync=timer_bus_timeout=0;
}
void legacy_driver_feed(const uint8_t *frame,uint8_t length)
{
    uint8_t i;
    for(i=0;i<length;++i) { UDR2=frame[i]; legacy_receive(); }
}
uint8_t legacy_driver_service(uint8_t *frame)
{
    BUS_MESSAGE m;
    uint8_t n;
    while(bus_check_rx_status(&m)) bus_parse_message(&m);
    bus_check_tx_status();
    n=wire_length;
    if(n) { memcpy(frame,wire,n); wire_length=0; legacy_complete(); }
    return n;
}
uint32_t legacy_driver_outputs(void)
{
    /* Check physical GPIO, not the legacy state mask: the host's wider int
     * cannot reproduce the old AVR shift bug for outputs above 16. */
    return (PORTB>>4) | ((uint32_t)((PORTG>>3)&3u)<<4) |
           ((uint32_t)(PORTD>>4)<<6) | ((uint32_t)PORTC<<10) |
           ((uint32_t)((PORTG>>2)&1u)<<18) | ((uint32_t)(PORTA>>7)<<19);
}
void legacy_driver_ptt(uint8_t input,uint8_t active)
{ assert(input<7); update_txrx_state(input,active); }
uint8_t legacy_driver_combo_owner(uint8_t transmit,uint8_t output)
{
    assert(output>=1 && output<=20);
    return transmit ? driver_status.driver_output_owner_tx_comb[output-1u] :
                      driver_status.driver_output_owner_rx_comb[output-1u];
}
uint8_t legacy_driver_mode(uint8_t input)
{ assert(input<7); return driver_status.txrx_mode_enabled[input]; }
