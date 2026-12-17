/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Board startup and cooperative services. No application work runs in timer IRQs.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include "application.h"
#include "amplifier_presets.h"
#include "main.h"
#include "runtime.h"
#include "board.h"
#include "init.h"
#include "glcd.h"
#include "ks0108.h"
#include "led_control.h"
#include "eeprom.h"
#include "computer_interface.h"
#include "radio_interface.h"
#include "frequency_display.h"
#include "output_routes.h"
#include "menu.h"
#include "rotary_encoder.h"
#include "rotator_commands.h"
#include "event_handler.h"
#include "interrupt_handler.h"
#include "powermeter.h"
#include "errors.h"
#include "display_handler.h"
#include "remote_control.h"
#include "ethernet.h"
#include "shutdown.h"
#include "usart.h"
#include "../delay.h"
#include "../i2c.h"
#include "../event_queue.h"
#include "../internal_comm.h"
#include "../wmv_bus/bus.h"
#ifdef OPENASC_GATEWAY
#include "gateway_port.h"
#endif
#ifdef OPENASC_UPDATES
#include "../bootloader/handoff.h"
uint8_t main_boot_installed(void) { return boot_installed(FW_FRONT); }
void main_boot_handoff(const uint8_t *hello) { boot_handoff(hello); }
#endif
extern unsigned int main_flags;
static uint8_t online,bus_started;
static uint32_t online_at;
void main_set_device_online(unsigned char value) { online=value!=0; }
void forceHardReset(void) { restart_request(); }
unsigned char main_enter_setup_now(void)
{
    if(!usart_begin_setup()) return 0;
    computer_interface_activate_setup(); computer_interface_init(); init_usart_computer();
    status.function_status&=~(1u<<FUNC_STATUS_MENU_ACTIVE);
    menu_reset(); main_flags&=~((1u<<FLAG_POLL_RADIO)|(1u<<FLAG_POLL_BUTTONS));
    display_handler_disable_screensaver();
    display_handler_set_backlight(runtime_settings.lcd_backlight_value);
    display_handler_new_view(DISPLAY_HANDLER_VIEW_CONFIG_SPLASH);
    return 1;
}
void main_restart_now(void) {
  cli(); // disable interrupts 
#ifdef OPENASC_UPDATES
  computer_interface_prepare_reset();
#endif
  wdt_enable(WDTO_15MS); // enable watchdog 
  while(1); // wait for watchdog to reset processor 
}

static void prepare_settings(void)
{
    if(!(PIND&(1u<<5))) { PORTC|=1u<<7; computer_interface_activate_setup(); }
#ifdef OPENASC_GATEWAY
    /* Rejoin an interrupted station hold even if Sub was held at power-up.
     * Invalid settings below still force offline setup, with writes blocked. */
    if(gateway_record_pending()) computer_interface_deactivate_setup();
#endif
    if(eeprom_read_startup_byte()!=0x06) {
        eeprom_create_table(); eeprom_read_table();
        runtime_settings.lcd_backlight_value=20;
        runtime_settings.amplifier_ptt_output=runtime_settings.radio_ptt_output=1;
        runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL;
        eeprom_save_runtime_settings(&runtime_settings);
        /* Only a complete Configurator upload sets the persistent ready byte. */
        computer_interface_activate_setup();
    }
    status.current_band_portion=status.new_band_portion=BAND_LOW;
    status.rotator_step_resolution=5;
    status.last_critical_cmd_state=99; status.curr_critical_cmd_state=1;
    status.amp_op_status=AMP_OP_STATUS_OFF;
    status.alarm_output=1; PORTB|=1u<<ALARM_OUTPUT_BIT;
    application_load_settings();
    computer_interface_init(); init_backlight();
    display_handler_set_backlight(runtime_settings.lcd_backlight_value);
    main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND);
}
static void poll_inputs(void)
{
    event_poll_inputs();
    if(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)) return;
    if(main_flags&(1u<<FLAG_BLINK_BAND_LED)) {
        main_flags&=~(1u<<FLAG_BLINK_BAND_LED);
        if(status.new_band!=status.selected_band) {
            main_flags^=1u<<FLAG_LAST_BAND_BLINK; led_set_band_none();
            led_set_band((main_flags&(1u<<FLAG_LAST_BAND_BLINK)) ? status.selected_band : status.new_band);
        } else if(!(main_flags&(1u<<FLAG_LAST_BAND_BLINK))) {
            main_flags|=1u<<FLAG_LAST_BAND_BLINK; led_set_band_none(); led_set_band(status.selected_band);
        }
    }
    if(main_flags&(1u<<FLAG_PROCESS_RX_ANT_CHANGE)) {
        antenna_ctrl_change_rx_ant(status.selected_rx_antenna);
        main_flags&=~((1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE));
    }
    if(!radio_get_ptt_status()) {
        if(main_flags&(1u<<FLAG_PROCESS_SUBMENU_CHANGE)) {
            sub_menu_activate_all();
            main_flags&=~((1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE));
        }
    }
}
static void poll_normal(void)
{
    BUS_MESSAGE message;
    output_routes_poll();
    if(!eeprom_is_healthy()) error_handler_set(ERROR_TYPE_STORAGE,1,0);
    if(bus_check_rx_status(&message)) event_bus_parse_message(message);
    bus_check_tx_status(); event_check_pings();
    radio_process_tasks(); /* Drain CAT observation during startup too. */
    frequency_display_poll();
    if(!online && !(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)) &&
       (int32_t)(event_queue_time()-online_at)>=0) {
        rotary_encoder_init(); online=1;
    }
    if(online) {
#ifdef OPENASC_UPDATES
        if(!radio_get_cat_enabled()) computer_interface_poll_upgrade();
#endif
        application_check_protection();
        if(main_flags&(1u<<FLAG_POLL_RADIO)) {
            main_flags&=~(1u<<FLAG_POLL_RADIO); band_ctrl_sync_radio(); radio_poll_status();
        }
        poll_inputs();
        amplifier_presets_poll();
        if(ethernet_is_active() && remote_control_status_changed()) remote_control_send_status();
    }
    if((online || setup_requested()) && bus_allowed_to_send() &&
       runtime.counter_ping_interval>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL) {
        send_ping(); runtime.counter_ping_interval=0;
    }
    if(runtime.display_due) { runtime.display_due=0; display_handler_tick(); }
    if(powermeter_get_text_update_rate() && runtime.counter_powermeter_update_text>=powermeter_get_text_update_rate()) {
        runtime.counter_powermeter_update_text=0; display_handler_powermeter_text_tick();
    }
    if(powermeter_get_bargraph_update_rate() && runtime.counter_powermeter_update_bargraph>=powermeter_get_bargraph_update_rate()) {
        runtime.counter_powermeter_update_bargraph=0; display_handler_powermeter_bargraph_tick();
    }
    if(runtime.counter_critical_cmd_check>=10) {
        runtime.counter_critical_cmd_check=0; main_update_critical_list();
    }
    /* Local controls, display and relay/PTT state always precede remote work. */
    ethernet_process(); glcd_mirror_poll();
}
int main(void)
{
    struct_setting *settings;
    cli(); MCUSR=0; wdt_disable(); event_queue_init();
#ifdef OPENASC_UPDATES
    if(BOOT_MAIL[0]==BOOT_SETUP) computer_interface_activate_setup();
    BOOT_MAIL[0]=0;
#endif
    delay_ms(250); init_ports(); delay_ms(250);
    glcd_init(); glcd_clear(); i2c_init(); prepare_settings();
    internal_comm_init(event_internal_comm_parse_message,0); init_usart();
    settings=main_get_settings_ptr();
    if(computer_interface_is_active()) {
        init_usart_computer(); display_handler_new_view(DISPLAY_HANDLER_VIEW_CONFIG_SPLASH);
    } else {
        radio_interface_init(); band_ctrl_load_band_limits();
#ifdef OPENASC_UPDATES
        if(!radio_get_cat_enabled()) init_usart_computer();
#endif
        bus_set_address(settings->network_address); bus_init();
        bus_set_is_master(settings->network_device_is_master,settings->network_device_count);
#ifdef OPENASC_GATEWAY
        gateway_init();
#endif
        powermeter_init(settings->powermeter_update_rate_text,settings->powermeter_update_rate_bargraph);
        {
            unsigned char text_hold,marker_hold,bar_samples;
            eeprom_get_meter_settings(&text_hold,&marker_hold,&bar_samples);
            powermeter_set_peak_hold(text_hold,marker_hold);
            powermeter_set_bar_samples(bar_samples);
        }
        display_handler_new_view(DISPLAY_HANDLER_VIEW_OPENASC_LOGO);
        led_set_all(LED_STATE_ON); delay_ms(250); led_set_all(LED_STATE_OFF);
        ethernet_init(); menu_init(); set_knob_function(KNOB_FUNCTION_AUTO);
        main_update_status_field();
        /* Allow discovery before choosing a band; no blocking address delay. */
        online_at=event_queue_time()+3000u+19u*settings->network_address;
        output_routes_startup(online_at);
        init_timer_2();
        bus_started=1;
    }
    event_check_ptt_inputs();
    led_set_ptt(LED_STATE_PTT_INHIBIT);
    display_handler_repaint(); display_handler_tick();
    init_timer_0(); wdt_enable(WDTO_8S); sei();
    for(;;) {
        EVENT_MESSAGE event;
        wdt_reset(); front_runtime_poll();
        /* PTT releases must remain observable during startup and restart. */
        if(main_flags&(1u<<FLAG_POLL_EXT_DEVICES)) { main_flags&=~(1u<<FLAG_POLL_EXT_DEVICES); event_poll_ext_device(); }
        sequencer_poll();
#ifdef OPENASC_UPDATES
        if((online || computer_interface_is_active()) &&
           !(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)))
            computer_interface_poll_dtr((PINJ>>EXT_USB1_DTR_BIT)&1u);
#endif
        if(bus_started) {
            rotator_commands_poll();
            event_poll_aux_releases();
        }
        shutdown_poll();
        internal_comm_poll_rx_queue(); internal_comm_poll_tx_queue();
#ifdef OPENASC_GATEWAY
        if(bus_started) gateway_tick();
        if(computer_interface_is_active() || gateway_locked()) {
#else
        if(computer_interface_is_active()) {
#endif
            if(bus_started) {
                BUS_MESSAGE message;
                if(bus_check_rx_status(&message)) event_bus_parse_message(message);
                bus_check_tx_status(); event_check_pings();
                if(bus_allowed_to_send() && runtime.counter_ping_interval>=BUS_DEVICE_STATUS_MESSAGE_INTERVAL) {
                    send_ping(); runtime.counter_ping_interval=0;
                }
#ifdef OPENASC_GATEWAY
                if(!gateway_locked())
#endif
                { ethernet_process(); glcd_mirror_poll(); }
            }
            if(!(status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) {
                computer_interface_send_data(); computer_interface_parse_data();
            }
            display_handler_tick();
        } else poll_normal();
        if(event_queue_take_overflow()) error_handler_set(ERROR_TYPE_EVENT_QUEUE_FULL,1,0);
        if(event_queue_pop_due(&event)) {
#ifdef OPENASC_GATEWAY
            if(gateway_locked()) continue;
#endif
            event.func();
        }
    }
}
