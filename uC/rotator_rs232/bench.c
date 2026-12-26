/* SPDX-License-Identifier: GPL-3.0-or-later
 * Bare RS-232 adapter only. Disconnect the rotator controller before flashing.
 * HOLD acknowledges this passive node only. It cannot stop or monitor a motor.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include "init.h"
#include "../delay.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
#include "../wmv_bus/bus_ping.h"
#include "../wmv_bus/maintenance.h"
#include "../wmv_bus/passive_hold.h"

#if !defined(OPENASC_RS232_BENCH) || !defined(OPENASC_PASSIVE_HOLD) || !defined(DEVICE_TYPE_ROTATOR_UNIT_RS232)
#error This entry point is only for the passive RS-232 bench image
#endif
#if !defined(CLOCK_FREQ_LOW) || F_CPU != 7372800UL || BUS_BASE_ADDR != 10
#error The RS-232 bench adapter requires the 7.3728 MHz crystal and DIP base 10
#endif

int main(void)
{
    BUS_MESSAGE message;
    uint8_t i;
    cli();
    UCSR0B=0; /* Controller UART stays off. WMV uses USART1. */
    delay_ms(250);
    init_ports();
    delay_ms(250);
    bus_set_address(BUS_BASE_ADDR+((uint8_t)~(PINE>>2)&0x0f));
    for(i=0;i<bus_get_address();++i) delay_ms(DEFAULT_STARTUP_DELAY);
    bus_init();
    bus_set_is_master(0,DEF_NR_DEVICES);
    passive_hold_init();
    bus_maintenance_init();
    init_timer_2();
    init_timer_0();
    wdt_enable(WDTO_1S);
    sei();
    for(;;) {
        bus_maintenance_poll(DEVICE_ID_ROTATOR_UNIT);
        if(bus_check_rx_status(&message)) {
            if(message.cmd==BUS_CMD_PING) {
                if(message.length)
                    bus_ping_new_stamp(message.from_addr,message.data[0],message.length-1,message.data+1);
            } else {
                passive_hold_receive(&message);
            }
        }
        wdt_reset();
    }
}

ISR(TIMER0_COMP_vect) { bus_maintenance_tick(); }
