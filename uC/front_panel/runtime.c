/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <string.h>
#include <avr/wdt.h>
#include "main.h"
#include "board.h"
#include "usart.h"
#include "init.h"
#include "glcd.h"
#include "ks0108.h"
#include "led_control.h"
#include "../delay.h"
#include "../i2c.h"
#include "../global.h"
#include "../event_queue.h"
#include "interrupt_handler.h"
#include "eeprom.h"
#include "ds1307.h"
#include "computer_interface.h"
#include "antenna_ctrl.h"
#include "eeprom_m24.h"
#include "radio_interface.h"
#include "menu.h"
#include "rotary_encoder.h"
#include "event_handler.h"
#include "powermeter.h"
#include "errors.h"
#include "display_handler.h"
#include "remote_control.h"
#include "ethernet.h"
#include "../remote_commands.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_ping.h"
#include "../wmv_bus/bus_commands.h"
#include "../internal_comm.h"
#include "../internal_comm_commands.h"
#include "runtime.h"
#include "../atomic.h"
extern unsigned int main_flags;
front_runtime_state runtime;
static volatile uint16_t pending_ticks;
static void advance_one_tick(void)
{
    event_queue_advance(1);


	if (runtime.counter_poll_rotary_encoder >= INTERVAL_POLL_ROTARY_ENCODER) {
		main_flags |= (1<<FLAG_POLL_PULSE_SENSOR);
		
		runtime.counter_poll_rotary_encoder = 0;
	}

	if (runtime.counter_poll_buttons == INTERVAL_POLL_BUTTONS) {
		main_flags |= (1<<FLAG_POLL_BUTTONS);
	
		runtime.counter_poll_buttons = 0;
	}
	
	if (runtime.counter_poll_ext_devices == INTERVAL_POLL_EXT_DEVICES) {
		main_flags |= (1<<FLAG_POLL_EXT_DEVICES);
		runtime.counter_poll_ext_devices = 0;
	}
	
	if (status.function_status & (1u << FUNC_STATUS_MENU_ACTIVE))
        runtime.counter_screensaver_timeout = 0;
	else if (!display_handler_screensaver_mode()) {
		if (runtime.counter_screensaver_timeout >= DISPLAY_SCREENSAVER_TIMEOUT) {
			display_handler_enable_screensaver();

			display_handler_set_backlight(DISPLAY_SCREENSAVER_DEF_CONTRAST);
			
			runtime.counter_screensaver_timeout = 0;
		}
	}
	
	runtime.counter_last_pulse_event++;
	runtime.counter_poll_rotary_encoder++;
	runtime.counter_poll_buttons++;
	runtime.counter_poll_ext_devices++;	
  runtime.counter_critical_cmd_check++;
  runtime.counter_powermeter_update_bargraph++;  
  runtime.counter_powermeter_update_text++;
	
	if ((runtime.counter_ms % 1000) == 0)
		runtime.counter_screensaver_timeout++;
	
	runtime.counter_ping_interval++;
	runtime.counter_ms++;
    if ((runtime.counter_ms % DISPLAY_HANDLER_TICK_INTERVAL) == 0) runtime.display_due = 1;



	
	//This will blink the NEW BAND LED, if the new band is not the same as the old one
	if ((runtime.counter_ms % 250) == 0) {
		main_flags |= (1<<FLAG_BLINK_BAND_LED);
	}
	
	//Update every 500 ms
	if ((runtime.counter_ms % 500) == 0) {

    if (status.function_status & (1<<FUNC_STATUS_SELECT_ANT_ROTATE)) {
			if (main_flags & (1<<FLAG_LAST_ANTENNA_BLINK)) {
				main_flags &= ~(1<<FLAG_LAST_ANTENNA_BLINK);
				
				for (unsigned char i=0;i<4;i++)
					if (antenna_ctrl_get_rotatable() & (1<<i))
						led_set_tx_ant(i+1,LED_STATE_ON);
			}
			else {
				for (unsigned char i=0;i<4;i++)
					if (antenna_ctrl_get_rotatable() & (1<<i))
						led_set_tx_ant(i+1,LED_STATE_OFF);
				
				main_flags |= (1<<FLAG_LAST_ANTENNA_BLINK);
			}
		}
	}
	
	if (runtime.counter_last_pulse_event > PULSE_SENSOR_RX_ANT_CHANGE_LIMIT) {
		if (main_flags & (1<<FLAG_CHANGE_RX_ANT))
			main_flags |= (1<<FLAG_PROCESS_RX_ANT_CHANGE);
	}
	
	if (runtime.counter_last_pulse_event > PULSE_SENSOR_SUBMENU_CHANGE_LIMIT) {
		if (main_flags & (1<<FLAG_CHANGE_SUBMENU))
			main_flags |= (1<<FLAG_PROCESS_SUBMENU_CHANGE);
	}
	
	if (runtime_settings.band_change_mode == BAND_CHANGE_MODE_AUTO) {
    if (!radio_get_ptt_status()) {
      if (runtime.counter_poll_radio >= (radio_interface_get_poll_interval() ? radio_interface_get_poll_interval() * 10u : 1000u)) {
        main_flags |= (1<<FLAG_POLL_RADIO);
        
        runtime.counter_poll_radio = 0;
      }
			
      runtime.counter_poll_radio++;
    }
	}
	

	
  if ((runtime.counter_ms % 100) == 0)
    bus_ping_tick();

}
void front_runtime_poll(void)
{
    uint16_t elapsed;
    OPENASC_ATOMIC { elapsed=pending_ticks; pending_ticks=0; }
    if (computer_interface_is_active()) {
        event_queue_advance(elapsed);
        runtime.counter_ms += elapsed;
        return;
    }
    while (elapsed--) advance_one_tick();
}
ISR(TIMER0_COMPA_vect)
{
    if (pending_ticks != UINT16_MAX) ++pending_ticks;
    internal_comm_1ms_timer();
    usart_1ms_tick();
}
