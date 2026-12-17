/* SPDX-License-Identifier: GPL-3.0-or-later
 * Accumulate elapsed time once. Slow peripherals never cause an unbounded
 * millisecond-by-millisecond catch-up loop or wrap an overdue work counter.
 */
#include <avr/interrupt.h>
#include <avr/io.h>
#include "runtime.h"
#include "main.h"
#include "usart.h"
#include "antenna_ctrl.h"
#include "radio_interface.h"
#include "computer_interface.h"
#include "display_handler.h"
#include "led_control.h"
#include "../atomic.h"
#include "../event_queue.h"
#include "../internal_comm.h"
#include "../wmv_bus/bus_ping.h"
#include "../millisecond_clock.h"
extern unsigned int main_flags;
front_runtime_state runtime;
static volatile uint16_t pending_ticks;
static uint16_t display_phase,blink_phase,rotate_phase,ping_phase,second_phase;
static uint16_t saturated_add(uint16_t value,uint16_t delta)
{ return delta>UINT16_MAX-value ? UINT16_MAX : value+delta; }
static uint16_t periods(uint16_t *phase,uint16_t elapsed,uint16_t interval)
{
    uint32_t total=(uint32_t)*phase+elapsed;
    /* Most foreground polls cross zero or one boundary. Avoid AVR's software
     * divide on those paths, retaining bounded catch-up after a long delay. */
    if(total<interval) { *phase=(uint16_t)total; return 0; }
    total-=interval;
    if(total<interval) { *phase=(uint16_t)total; return 1; }
    *phase=total%interval;
    return 1u+total/interval;
}
void front_runtime_advance(uint16_t elapsed)
{
    uint16_t phase,seconds,rotations;
    if(!elapsed) return;
    event_queue_advance(elapsed);
    runtime.counter_ms+=elapsed;
    phase=runtime.counter_poll_ext_devices;
    if(periods(&phase,elapsed,INTERVAL_POLL_EXT_DEVICES)) main_flags|=1u<<FLAG_POLL_EXT_DEVICES;
    runtime.counter_poll_ext_devices=(uint8_t)phase;
    /* A live setup session must keep the existing bus master/presence alive. */
    runtime.counter_ping_interval=saturated_add(runtime.counter_ping_interval,elapsed);
    bus_ping_advance(periods(&ping_phase,elapsed,100));
    if(computer_interface_is_active()) return;
    phase=runtime.counter_poll_buttons;
    if(periods(&phase,elapsed,INTERVAL_POLL_BUTTONS)) main_flags|=1u<<FLAG_POLL_BUTTONS;
    runtime.counter_poll_buttons=(uint8_t)phase;
    runtime.counter_last_pulse_event=saturated_add(runtime.counter_last_pulse_event,elapsed);
    runtime.counter_powermeter_update_bargraph=saturated_add(runtime.counter_powermeter_update_bargraph,elapsed);
    runtime.counter_powermeter_update_text=saturated_add(runtime.counter_powermeter_update_text,elapsed);
    phase=saturated_add(runtime.counter_critical_cmd_check,elapsed);
    runtime.counter_critical_cmd_check=phase>255 ? 255 : (uint8_t)phase;
    if(periods(&display_phase,elapsed,DISPLAY_HANDLER_TICK_INTERVAL)) runtime.display_due=1;
    if(periods(&blink_phase,elapsed,250)) main_flags|=1u<<FLAG_BLINK_BAND_LED;
    rotations=periods(&rotate_phase,elapsed,500);
    if(rotations && status.knob_function==KNOB_FUNCTION_SET_HEADING &&
       (status.function_status&(1u<<FUNC_STATUS_SELECT_ANT_ROTATE))) {
        uint8_t i;
        if(rotations&1u) main_flags^=1u<<FLAG_LAST_ANTENNA_BLINK;
        for(i=0;i<4;++i) if(antenna_ctrl_get_rotatable()&(1u<<i))
            led_set_tx_ant(i+1u,(main_flags&(1u<<FLAG_LAST_ANTENNA_BLINK)) ? LED_STATE_OFF : LED_STATE_ON);
    }
    seconds=periods(&second_phase,elapsed,1000);
    if(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)) runtime.counter_screensaver_timeout=0;
    else if(!display_handler_screensaver_mode()) {
        runtime.counter_screensaver_timeout=saturated_add(runtime.counter_screensaver_timeout,seconds);
        if(runtime.counter_screensaver_timeout>=DISPLAY_SCREENSAVER_TIMEOUT) {
            display_handler_enable_screensaver();
            display_handler_set_backlight(DISPLAY_SCREENSAVER_DEF_CONTRAST);
            runtime.counter_screensaver_timeout=0;
        }
    }
    if(runtime.counter_last_pulse_event>PULSE_SENSOR_RX_ANT_CHANGE_LIMIT && (main_flags&(1u<<FLAG_CHANGE_RX_ANT)))
        main_flags|=1u<<FLAG_PROCESS_RX_ANT_CHANGE;
    if(runtime.counter_last_pulse_event>PULSE_SENSOR_SUBMENU_CHANGE_LIMIT && (main_flags&(1u<<FLAG_CHANGE_SUBMENU)))
        main_flags|=1u<<FLAG_PROCESS_SUBMENU_CHANGE;
    /* Manual changes band ownership, not radio-off detection. Keep the existing
     * BCD/CAT polling interval and TX policy while a manual override is active. */
    if((runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO ||
        radio_interface_get_interface()==RADIO_INTERFACE_BCD ||
        radio_interface_get_interface()==RADIO_INTERFACE_CAT_POLL) && radio_poll_allowed()) {
        uint16_t interval=(uint16_t)radio_interface_get_poll_interval()*10u;
        if(!interval) interval=1000;
        if(periods(&runtime.counter_poll_radio,elapsed,interval)) main_flags|=1u<<FLAG_POLL_RADIO;
    }
}
void front_runtime_poll(void)
{
    uint16_t elapsed;
    OPENASC_ATOMIC { elapsed=pending_ticks; pending_ticks=0; }
    front_runtime_advance(elapsed);
}
ISR(TIMER0_COMPA_vect)
{
    /* 14.7456 MHz / 64 = 230.4 ticks/ms: 230,230,231,230,231.
     * Only the application clock changes. WMV timer2 timing is unchanged. */
    static uint8_t fraction=MILLISECOND_CLOCK_INITIAL_FRACTION;
    OCR0A=millisecond_clock_next(&fraction);
    if(pending_ticks!=UINT16_MAX) ++pending_ticks;
    internal_comm_1ms_timer();
    usart_1ms_tick();
}
