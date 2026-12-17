/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV.
 * Driver board startup and foreground services. ISR work is bounded.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "main.h"
#include "init.h"
#ifdef OPENASC_GENERAL_IO
#include "bootloader/general_io_app.h"
#endif
#include "../atomic.h"
#include "../delay.h"
#include "../millisecond_clock.h"
#include "../wmv_bus/bus_ping.h"
#include "../wmv_bus/bus_commands.h"
static volatile uint16_t pending_ticks;
int main(void)
{
    BUS_MESSAGE pending;
    uint8_t device_id;
    uint16_t ping_ms=0,presence_ms=0;
    cli(); init_ports(); driver_control_init(); delay_ms(250);
    ptt_polarity=(PINE&(1u<<6))!=0;
    driver_poll_ptt(PINA);
    device_id=(PINF&(1u<<7)) ? DEVICE_ID_DRIVER_POS : DEVICE_ID_DRIVER_NEG;
    bus_set_address(BUS_BASE_ADDR+((uint8_t)~(PINE>>2)&15u));
    bus_init(); bus_set_is_master(bus_get_address()==1,DEF_NR_DEVICES);
#ifdef OPENASC_GENERAL_IO
    gi_app_poll(0);
#endif
    init_timer_2(); init_timer_0(); sei();
    for(;;) {
        uint16_t elapsed;
        OPENASC_ATOMIC { elapsed=pending_ticks; pending_ticks=0; }
        if(elapsed) {
            uint32_t total=(uint32_t)presence_ms+elapsed;
            bus_ping_advance(total/100u); presence_ms=total%100u;
            ping_ms=elapsed>UINT16_MAX-ping_ms ? UINT16_MAX : ping_ms+elapsed;
        }
        /* Sample all PTT pins once, before applying any bus output request.
         * A critical ACK waits for readiness. WMV2 expires a blocked
         * attempt before the next retry, including the final attempt. */
        driver_poll_ptt(PINA);
#ifdef OPENASC_GENERAL_IO
        driver_hold_tick(elapsed);
#endif
        if(bus_peek_rx_message(&pending) && driver_message_ready(&pending) && bus_consume_rx_message(&pending)) {
#ifdef OPENASC_GENERAL_IO
            if(!gi_app_poll(&pending))
#endif
            bus_parse_message(&pending);
        }
        bus_check_tx_status();
        if(ping_ms>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL && bus_allowed_to_send() && bus_tx_available() &&
           bus_add_tx_message(bus_get_address(),BUS_BROADCAST_ADDR,0,BUS_CMD_PING,1,&device_id)==WMV_OK)
            ping_ms=0;
    }
}
ISR(TIMER0_COMP_vect)
{
    static uint8_t fraction=MILLISECOND_CLOCK_INITIAL_FRACTION;
    OCR0=millisecond_clock_next(&fraction);
    if(pending_ticks!=UINT16_MAX) ++pending_ticks;
}
