/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV.
 */
#include <string.h>
#include "band_ctrl.h"
#include "antenna_ctrl.h"
#include "output_routes.h"
#include "eeprom.h"
#include "radio_interface.h"
#include "sub_menu.h"
#include "led_control.h"
#include "display_handler.h"
#include "powermeter.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
extern unsigned int main_flags;
struct_band_limits band_limits[BAND_MAX];
static struct_band current_band;
struct_band *band_ctrl_get_band_ptr(void) { return &current_band; }
unsigned int band_ctrl_get_lock_conf(void) { return current_band.band_lock_conf; }
unsigned char band_ctrl_check_address_in_use(unsigned char address) { return output_route_uses(ROUTE_BAND,address); }
void band_ctrl_deactivate_all(void) { output_route_clear(ROUTE_BAND); }
void band_ctrl_change_band_portion(unsigned char portion)
{
    if(radio_get_ptt_status() || portion>BAND_HIGH) return;
    if(!status.selected_band || portion==BAND_UNDEFINED) band_ctrl_deactivate_all();
    else if(portion==BAND_HIGH) output_route_set(ROUTE_BAND,current_band.band_high_output_str,current_band.band_high_output_str_length);
    else output_route_set(ROUTE_BAND,current_band.band_low_output_str,current_band.band_low_output_str_length);
    /* A valid/undefined CAT portion can change even when both routes are empty
     * or identical. Do not rely on a queued relay command to refresh inhibit. */
    main_update_ptt_status();
}
void band_ctrl_load_band(unsigned char band)
{
    if(band && band<=BAND_MAX) eeprom_get_band_data(band,&current_band);
    else memset(&current_band,0,sizeof current_band);
    powermeter_set_full_scale(eeprom_get_meter_scale(band));
    antenna_ctrl_ant_read_eeprom(band); sub_menu_load(band);
}
void band_ctrl_change_band(unsigned char band)
{
    uint8_t i;
    if(band>BAND_MAX || radio_get_ptt_status()) return;
    main_set_inhibit_state(INHIBIT_NOT_OK_TO_SEND); led_set_ptt(LED_STATE_PTT_INHIBIT);
    if(!main_band_change_ok(band)) { if(band) main_set_new_band(BAND_UNDEFINED); return; }
    if(!band) main_set_band_change_mode(main_get_default_band_change_mode());
    /* Clear the old ownership before loading the new configuration. The route
     * worker releases changed groups before it activates any replacement. */
    main_flags&=~((1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE)|
                  (1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE));
    status.selected_ant=0; status.selected_rx_antenna=0;
    antenna_ctrl_disable_txrx_mode(); antenna_ctrl_deactivate_all_rx_band();
    antenna_ctrl_deactivate_all(); antenna_ctrl_change_rx_ant(0);
    band_ctrl_deactivate_all(); sub_menu_deactivate_all();
    status.selected_band=status.new_band=band;
    powermeter_reset_values();
    status.txrx_mode=0;
    status.function_status&=~((1u<<FUNC_STATUS_TXRX_MODE)|(1u<<FUNC_STATUS_SUBMENU)|
        (1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_SELECT_ANT_ROTATE)|(1u<<FUNC_STATUS_RXANT));
    status.antenna_to_rotate=0;
    led_set_txrx(LED_STATE_OFF); led_set_band_none(); led_set_band(band);
    for(i=1;i<=4;++i) { led_set_tx_ant(i,LED_STATE_OFF); led_set_rx_ant(i,LED_STATE_OFF); }
    led_set_rotate(LED_STATE_OFF); led_set_submenu(LED_STATE_OFF); led_set_rxant(LED_STATE_OFF);
    band_ctrl_load_band(band);
    if(band) {
        band_ctrl_change_band_portion(status.current_band_portion);
        antenna_ctrl_send_rx_ant_band_data_to_bus(band);
        antenna_ctrl_select_default_ant(); sub_menu_activate_all();
    }
    set_knob_function(KNOB_FUNCTION_AUTO);
    if(main_get_amp_ctrl_enabled() && main_get_amp_addr() &&
       (main_get_amp_func_flags()&(1u<<AMP_AUTO_BAND_CTRL_ENABLED)) && (status.amp_flags&(1u<<AMP_STATUS_MAINS))) {
        uint8_t data[3]={0,0,0}; data[0]=main_get_amp_sub_addr(); data[1]=band;
        bus_add_tx_message(bus_get_address(),main_get_amp_addr(),WMV_ACK_REQUEST,BUS_CMD_AMPLIFIER_BAND_CHANGE,3,data);
    }
    display_handler_new_view(DISPLAY_HANDLER_VIEW_ANTENNAS); display_handler_repaint();
    main_update_critical_list(); main_update_ptt_status();
}
void band_ctrl_load_band_limits(void)
{
    struct_band temp;
    uint8_t i;
    for(i=0;i<BAND_MAX;++i) {
        eeprom_get_band_data(i+1u,&temp);
        band_limits[i].low_portion_low_limit=temp.low_portion_low_limit;
        band_limits[i].low_portion_high_limit=temp.low_portion_high_limit;
        band_limits[i].high_portion_low_limit=temp.high_portion_low_limit;
        band_limits[i].high_portion_high_limit=temp.high_portion_high_limit;
    }
}
void band_ctrl_sync_radio(void)
{
    uint8_t band,portion,interface;
    if(radio_get_ptt_status()) return;
    if(runtime_settings.band_change_mode!=BAND_CHANGE_MODE_AUTO) {
        /* Manual holds the chosen band, but a confirmed radio-off indication
         * still releases ownership through the ordinary guarded route path. */
        if(radio_is_offline() && status.selected_band) main_set_new_band(BAND_UNDEFINED);
        return;
    }
    band=radio_get_current_band();
    if(band>BAND_MAX) band=BAND_UNDEFINED;
    if(band!=status.selected_band) {
        if(main_band_change_ok(band)) main_set_new_band(band);
        else if(status.selected_band) main_set_new_band(BAND_UNDEFINED);
    }
    interface=radio_interface_get_interface();
    if(!band || status.selected_band!=band ||
       (interface!=RADIO_INTERFACE_CAT_POLL && interface!=RADIO_INTERFACE_CAT_MON)) return;
    portion=radio_get_band_portion();
    if(portion!=status.current_band_portion) {
        status.new_band_portion=status.current_band_portion=portion;
        band_ctrl_change_band_portion(portion);
        display_handler_repaint();
    }
}
unsigned char *band_ctrl_get_high_output_str(void) { return current_band.band_high_output_str; }
unsigned char *band_ctrl_get_low_output_str(void) { return current_band.band_low_output_str; }
unsigned char band_ctrl_get_portion(void)
{
    if(runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL || radio_interface_get_interface()==RADIO_INTERFACE_BCD)
        return status.current_band_portion<=BAND_HIGH ? status.current_band_portion : BAND_UNDEFINED;
    return radio_get_band_portion();
}
unsigned int band_ctrl_get_low_portion_low(unsigned char band) { return band && band<=BAND_MAX ? band_limits[band-1u].low_portion_low_limit : 0; }
unsigned int band_ctrl_get_low_portion_high(unsigned char band) { return band && band<=BAND_MAX ? band_limits[band-1u].low_portion_high_limit : 0; }
unsigned int band_ctrl_get_high_portion_low(unsigned char band) { return band && band<=BAND_MAX ? band_limits[band-1u].high_portion_low_limit : 0; }
unsigned int band_ctrl_get_high_portion_high(unsigned char band) { return band && band<=BAND_MAX ? band_limits[band-1u].high_portion_high_limit : 0; }
