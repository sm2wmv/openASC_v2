/*! \file 4cx1500b/ctrl_board/main.c
 *  \brief Main file of the 4cx1500b amp control board
 *  \ingroup ctrl_board_group
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2011-02-05
 *  \code #include "4cx1500b/ctrl_board/main.c" \endcode
 */
//    Copyright (C) 2011  Mikael Larsmark, SM2WMV
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include "main.h"
#include "init.h"
#include "a2d.h"
#include "../../../atomic.h"
#include "../../../wmv_bus/maintenance.h"
#include "../../../wmv_bus/passive_hold.h"
static volatile uint8_t motor_due;
int main(void)
{
    cli(); MCUSR=0; wdt_disable();
    init_ports(); a2dInit(); init_usart_computer(); controller_init();
    bus_set_address(BUS_ADDR); bus_init(); bus_set_is_master(BUS_ADDR==1,DEF_NR_DEVICES);
    passive_hold_init(); /* Restore the controller interlock before enabling the UART ISR. */
    bus_maintenance_init(); init_timer_0(); init_timer_1(); init_timer_2(); sei();
    for(;;) {
        uint8_t step; BUS_MESSAGE message;
        uint16_t elapsed=bus_maintenance_poll(DEVICE_ID_AMP_CTRL_BOARD);
        OPENASC_ATOMIC { step=motor_due; motor_due=0; }
        controller_poll(elapsed,step);
        if(bus_check_rx_status(&message)) bus_parse_message(&message);
    }
}
ISR(TIMER0_COMPA_vect) { bus_maintenance_tick(); }
ISR(TIMER1_COMPA_vect) { motor_due=1; }
