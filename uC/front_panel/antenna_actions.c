/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * One selection path for all four TX and RX antenna buttons.
 */
#include "event_handler.h"
#include "antenna_ctrl.h"
#include "radio_interface.h"
#include "sub_menu.h"
#include "led_control.h"
#include "display_handler.h"
static uint8_t last_button[2], button_mask[2];
void event_reset_antenna_buttons(void)
{
    last_button[0]=last_button[1]=button_mask[0]=button_mask[1]=0;
}
static uint8_t usable(uint8_t index)
{
    return status.selected_band && status.selected_band<=BAND_MAX && index<4 &&
        !(runtime_settings.antenna_disabled[status.selected_band-1u]&(1u<<index)) &&
        (antenna_ctrl_get_flags(index)&(1u<<ANTENNA_EXIST_FLAG));
}
void event_set_antenna_disabled(unsigned char disabled)
{
    uint8_t tx,rx,old=status.selected_ant,i;
    if(!status.selected_band || status.selected_band>BAND_MAX || radio_get_ptt_status()) return;
    disabled&=15u;
    tx=(old&15u)&(uint8_t)~disabled;
    rx=(old>>4)&(uint8_t)~disabled;
    /* Removing an unavailable antenna must never select a different antenna.
     * If the remaining combination is not wired, release that whole row. */
    if(tx && !antenna_ctrl_comb_allowed(tx)) tx=0;
    if(rx && !antenna_ctrl_comb_allowed(rx)) rx=0;
    status.selected_ant=tx|(rx<<4);
    if(status.selected_ant!=old) {
        if(status.txrx_mode) {
            antenna_ctrl_send_tx_ant_comb_to_bus();
            antenna_ctrl_send_rx_ant_comb_to_bus();
        } else antenna_ctrl_send_ant_data_to_bus();
        set_tx_ant_leds();
        for(i=0;i<4;++i) led_set_rx_ant(i+1u,(rx&(1u<<i)) ? LED_STATE_ON : LED_STATE_OFF);
        event_reset_antenna_buttons();
        send_ping();
    }
    runtime_settings.antenna_disabled[status.selected_band-1u]=disabled;
    main_update_ptt_status(); display_handler_repaint();
}
static void antenna_button(uint8_t index,uint8_t receive,uint8_t local_ui)
{
    uint8_t old,mask,bit=1u<<index,i;
    clear_screensaver_timer();
    if(!status.selected_band || status.selected_band>BAND_MAX) return;
    if(local_ui && !receive && (status.function_status&(1u<<FUNC_STATUS_SUBMENU)) && status.knob_function==KNOB_FUNCTION_SET_SUBMENU) {
        if(sub_menu_get_combination_count(index)) {
            status.sub_menu_antenna_index=index; display_handler_new_view(DISPLAY_HANDLER_VIEW_SUBMENU);
        }
        return;
    }
    if(radio_get_ptt_status() || !usable(index)) return;
    if(local_ui && !receive && status.knob_function==KNOB_FUNCTION_SET_HEADING &&
       (status.function_status&(1u<<FUNC_STATUS_SELECT_ANT_ROTATE))) {
        if(!antenna_ctrl_get_rotator_addr(index)) return;
        status.antenna_to_rotate=index+1u; antenna_ctrl_set_antenna_to_rotate(index);
        status.function_status&=~(1u<<FUNC_STATUS_SELECT_ANT_ROTATE);
        status.new_beamheading=antenna_ctrl_get_direction(index);
        display_handler_new_view(DISPLAY_HANDLER_VIEW_SET_ROTATOR_DIR); set_tx_ant_leds(); return;
    }
    if(receive && !status.txrx_mode) return;
    old=receive ? status.selected_ant>>4 : status.selected_ant&15u;
    if(main_get_sk3w_buttons()) {
        /* Defaults and non-button selection changes establish a new history.
         * Each row tracks its last accepted press, including a press that
         * changes the order but leaves the same pair selected. */
        if(button_mask[receive]!=old) last_button[receive]=old&(uint8_t)(0u-old);
        mask=(bit|last_button[receive])&(uint8_t)~runtime_settings.antenna_disabled[status.selected_band-1u];
        if(!antenna_ctrl_comb_allowed(mask)) mask=bit;
        if(!antenna_ctrl_comb_allowed(mask)) return;
        last_button[receive]=bit; button_mask[receive]=mask;
    } else {
      event_reset_antenna_buttons();
      mask=(old^bit)&(uint8_t)~runtime_settings.antenna_disabled[status.selected_band-1u];
      if(!antenna_ctrl_comb_allowed(mask)) {
        mask=(old&bit) ? 0 : bit;
        if(!antenna_ctrl_comb_allowed(mask)) {
            /* Legacy fallback to antenna 1, but only when configured and allowed. */
            if(receive || (old&bit) || !usable(0) || !antenna_ctrl_comb_allowed(1)) return;
            mask=1;
        }
      }
    }
    if(mask==old) return;
    if(receive) {
        status.selected_ant=(status.selected_ant&15u)|(mask<<4);
        antenna_ctrl_send_rx_ant_comb_to_bus();
        for(i=0;i<4;++i) led_set_rx_ant(i+1u,(mask&(1u<<i)) ? LED_STATE_ON : LED_STATE_OFF);
    } else {
        status.selected_ant=(status.selected_ant&0xf0u)|mask;
        if(status.txrx_mode) antenna_ctrl_send_tx_ant_comb_to_bus(); else antenna_ctrl_send_ant_data_to_bus();
        set_tx_ant_leds();
    }
    display_handler_repaint(); send_ping(); main_update_ptt_status();
}
void event_remote_antenna_button(unsigned char index,unsigned char receive)
{ if(index<4 && receive<2) antenna_button(index,receive,0); }
void event_tx_button1_pressed(void) { antenna_button(0,0,1); }
void event_tx_button2_pressed(void) { antenna_button(1,0,1); }
void event_tx_button3_pressed(void) { antenna_button(2,0,1); }
void event_tx_button4_pressed(void) { antenna_button(3,0,1); }
void event_rx_button1_pressed(void) { antenna_button(0,1,1); }
void event_rx_button2_pressed(void) { antenna_button(1,1,1); }
void event_rx_button3_pressed(void) { antenna_button(2,1,1); }
void event_rx_button4_pressed(void) { antenna_button(3,1,1); }
void event_txrx_mode_pressed(void)
{
    uint8_t i;
    clear_screensaver_timer();
    /* All physical, keypad and Ethernet controls share this entry point.
     * Permit leaving an already active mode, even if its policy is disabled. */
    if(!main_get_txrx_enabled() && !status.txrx_mode) return;
    if(radio_get_ptt_status() || !main_get_ptt_interlock_input() || !status.selected_band || status.selected_band>BAND_MAX) return;
    status.txrx_mode=!status.txrx_mode;
    if(status.txrx_mode) {
        status.function_status|=1u<<FUNC_STATUS_TXRX_MODE;
        status.selected_ant=(status.selected_ant&15u)|((status.selected_ant&15u)<<4);
        last_button[1]=last_button[0]; button_mask[1]=status.selected_ant>>4;
        if(!(last_button[1]&button_mask[1])) last_button[1]=button_mask[1]&(uint8_t)(0u-button_mask[1]);
        antenna_ctrl_enable_txrx_mode();
    } else {
        status.function_status&=~(1u<<FUNC_STATUS_TXRX_MODE);
        status.selected_ant&=15u; antenna_ctrl_disable_txrx_mode();
        last_button[1]=button_mask[1]=0;
    }
    led_set_txrx(status.txrx_mode ? LED_STATE_ON : LED_STATE_OFF);
    for(i=0;i<4;++i) led_set_rx_ant(i+1u,(status.selected_ant&(1u<<(i+4u))) ? LED_STATE_ON : LED_STATE_OFF);
    display_handler_repaint(); send_ping(); main_update_ptt_status();
}
void event_set_rx_antenna(unsigned char selection)
{
    if(selection && !antenna_ctrl_rx_exists(selection)) return;
    status.selected_rx_antenna=selection;
    if(selection) { status.last_rx_antenna=selection; status.function_status|=1u<<FUNC_STATUS_RXANT; }
    else {
        status.function_status&=~(1u<<FUNC_STATUS_RXANT);
        if(status.knob_function==KNOB_FUNCTION_RX_ANT) set_knob_function(KNOB_FUNCTION_AUTO);
    }
    led_set_rxant(selection ? LED_STATE_ON : LED_STATE_OFF);
    antenna_ctrl_change_rx_ant(selection); display_handler_repaint();
}
void event_rxant_button_pressed(void)
{
    uint8_t selection;
    clear_screensaver_timer();
    /* A keypad/remote selection enables RX without taking knob focus. The
     * button still toggles it off on the first press, from any editor. */
    if(status.function_status&(1u<<FUNC_STATUS_RXANT)) {
        event_set_rx_antenna(0); return;
    }
    selection=antenna_ctrl_rx_exists(status.last_rx_antenna) ? status.last_rx_antenna : antenna_ctrl_next_rx(0,1);
    event_set_rx_antenna(selection);
    set_knob_function(selection ? KNOB_FUNCTION_RX_ANT : KNOB_FUNCTION_AUTO);
}
