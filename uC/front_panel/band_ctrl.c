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
#include "frequency_display.h"
#include "cat_power.h"
#include "amplifier_presets.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"
extern unsigned int main_flags;
struct_band_limits band_limits[BAND_MAX];
static struct_band current_band;
static uint8_t radio_was_offline;
static uint8_t segment_tune_mask;
static uint8_t override_band,override_segment;
unsigned char band_ctrl_segment_overridden(void)
{ return override_band && override_band==status.selected_band; }
void band_ctrl_clear_segment_override(void)
{ override_band=override_segment=0; }
unsigned char band_ctrl_segment_tune_enabled(void)
{
    return status.selected_band && status.current_band_portion && status.current_band_portion<=band_ctrl_segment_count() &&
        (segment_tune_mask&(1u<<(status.current_band_portion-1u)))!=0;
}
struct_band *band_ctrl_get_band_ptr(void) { return &current_band; }
unsigned int band_ctrl_get_lock_conf(void) { return current_band.band_lock_conf; }
unsigned char band_ctrl_check_address_in_use(unsigned char address) { return output_route_uses(ROUTE_BAND,address); }
void band_ctrl_deactivate_all(void) { output_route_clear(ROUTE_BAND); }
void band_ctrl_change_band_portion(unsigned char portion)
{
    if(radio_get_ptt_status()) return;
    if(!status.selected_band || !portion || portion>band_ctrl_segment_count()) band_ctrl_deactivate_all();
    else {
        const struct_band_segment *segment=&current_band.segments[portion-1u];
        output_route_set(ROUTE_BAND,segment->outputs,segment->length);
    }
    /* A valid/undefined CAT portion can change even when both routes are empty
     * or identical. Do not rely on a queued relay command to refresh inhibit. */
    main_update_ptt_status();
    main_update_status_field(); /* Segment label can change at an unchanged CAT frequency. */
}
void band_ctrl_select_segment(unsigned char portion,unsigned char override_cat)
{
    if(!status.selected_band || !portion || portion>band_ctrl_segment_count() || radio_get_ptt_status()) return;
    if(override_cat || band_ctrl_segment_overridden()) {
        override_band=status.selected_band;
        override_segment=portion;
    } else if(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO &&
            radio_freq_to_band(radio_get_cat_frequency())==status.selected_band) return;
    if(portion!=status.current_band_portion) {
        status.new_band_portion=status.current_band_portion=portion;
        band_ctrl_change_band_portion(portion); display_handler_repaint();
    }
    amplifier_presets_segment_selected();
    frequency_display_segment();
}
void band_ctrl_step_segment(unsigned char next)
{
    uint8_t count=band_ctrl_segment_count(),portion=status.current_band_portion;
    if(!portion || portion>count) portion=1;
    else if(next) { if(portion<count) ++portion; }
    else if(portion>1) --portion;
    band_ctrl_select_segment(portion,0);
}
void band_ctrl_load_band(unsigned char band)
{
    segment_tune_mask=eeprom_get_segment_tune(band);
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
    if(!main_band_change_ok(band)) {
        /* A rejected manual choice is not an explicit None/off selection. */
        if(band) main_release_band();
        main_report_band_conflict(band);
        return;
    }
    /* Clear the old ownership before loading the new configuration. The route
     * worker releases changed groups before it activates any replacement. */
    main_flags&=~((1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE)|
                  (1u<<FLAG_CHANGE_SUBMENU)|(1u<<FLAG_PROCESS_SUBMENU_CHANGE));
    status.selected_ant=0; status.selected_rx_antenna=0;
    antenna_ctrl_disable_txrx_mode(); antenna_ctrl_deactivate_all_rx_band();
    antenna_ctrl_deactivate_all(); antenna_ctrl_change_rx_ant(0);
    band_ctrl_deactivate_all(); sub_menu_deactivate_all();
    status.selected_band=status.new_band=band;
    frequency_display_clear();
    cat_power_band_changed(band);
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
        /* Reacquiring the same band after missing radio data must restore the
         * keyed route before CAT can select a different relay or preset. */
        if(band!=override_band || override_segment>band_ctrl_segment_count())
            band_ctrl_clear_segment_override();
        status.current_band_portion=status.new_band_portion=BAND_LOW;
        if(band_ctrl_segment_overridden())
            status.current_band_portion=status.new_band_portion=override_segment;
        else if(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO &&
           (radio_interface_get_interface()==RADIO_INTERFACE_CAT_POLL || radio_interface_get_interface()==RADIO_INTERFACE_CAT_MON))
            status.current_band_portion=status.new_band_portion=radio_get_band_portion();
        else if(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO && radio_interface_get_interface()==RADIO_INTERFACE_BCD &&
                radio_freq_to_band(radio_get_cat_frequency())==band)
            status.current_band_portion=status.new_band_portion=band_ctrl_frequency_segment(band,radio_get_cat_frequency());
        band_ctrl_change_band_portion(status.current_band_portion);
        antenna_ctrl_send_rx_ant_band_data_to_bus(band);
        antenna_ctrl_select_default_ant(); sub_menu_activate_all();
    }
    set_knob_function(KNOB_FUNCTION_AUTO);
    if(band<=BAND_LEGACY_COUNT && main_get_amp_ctrl_enabled() && main_get_amp_addr() &&
       (main_get_amp_func_flags()&(1u<<AMP_AUTO_BAND_CTRL_ENABLED)) && (status.amp_flags&(1u<<AMP_STATUS_MAINS))) {
        uint8_t data[3]={0,0,0}; data[0]=main_get_amp_sub_addr(); data[1]=band;
        bus_add_tx_message(bus_get_address(),main_get_amp_addr(),WMV_ACK_REQUEST,BUS_CMD_AMPLIFIER_BAND_CHANGE,3,data);
    }
    display_handler_new_view(DISPLAY_HANDLER_VIEW_ANTENNAS); display_handler_repaint();
    main_update_critical_list(); main_update_ptt_status();
}
void band_ctrl_load_band_limits(void)
{
    uint8_t i,j;
    /* Startup only. Reuse the idle band buffer to keep a full record off the stack. */
    if(status.selected_band) return;
    for(i=0;i<BAND_MAX;++i) {
        eeprom_get_band_data(i+1u,&current_band);
        band_limits[i].low=band_limits[i].high=0;
        if(!current_band.segment_count || current_band.segment_count>BAND_SEGMENT_MAX) continue;
        for(j=0;j<current_band.segment_count;++j) {
            const struct_band_segment *seg=current_band.segments+j;
            if(!seg->low || seg->low>seg->high) { band_limits[i].low=band_limits[i].high=0; break; }
            if(!band_limits[i].low || seg->low<band_limits[i].low) band_limits[i].low=seg->low;
            if(seg->high>band_limits[i].high) band_limits[i].high=seg->high;
        }
    }
    memset(&current_band,0,sizeof current_band);
}
void band_ctrl_reset_radio_tracking(void)
{
    /* A deliberate manual selection may be made with the radio already off.
     * Only a later transition to offline should cancel that selection. */
    radio_was_offline=radio_is_offline();
}
void band_ctrl_sync_radio(void)
{
    uint8_t band,portion,interface,offline;
    if(radio_get_ptt_status()) return;
    offline=radio_is_offline();
    if(runtime_settings.band_change_mode!=BAND_CHANGE_MODE_AUTO) {
        /* Keep the off edge pending through TX and any rejected release. */
        if(offline && !radio_was_offline && status.selected_band) {
            if(!main_release_band()) return;
            main_set_band_change_mode(main_get_default_band_change_mode());
        }
        radio_was_offline=offline;
        return;
    }
    radio_was_offline=offline;
    band=radio_get_current_band();
    if(band>BAND_MAX) band=BAND_UNDEFINED;
    if(!band) {
        main_report_band_conflict(BAND_UNDEFINED);
        /* Release ownership and outputs even for a single missing sample.
         * Only a different band or an explicit None cancels the selection. */
        if(status.selected_band) main_release_band();
        return;
    }
    if(band!=status.selected_band) {
        if(main_band_change_ok(band)) main_set_new_band(band);
        else {
            if(status.selected_band) main_release_band();
            main_report_band_conflict(band);
        }
    }
    interface=radio_interface_get_interface();
    if(status.selected_band!=band || band_ctrl_segment_overridden()) return;
    if(interface==RADIO_INTERFACE_BCD) {
        unsigned int frequency=radio_get_cat_frequency();
        if(!frequency || radio_freq_to_band(frequency)!=band) return;
        portion=band_ctrl_frequency_segment(band,frequency);
    } else {
        if(interface!=RADIO_INTERFACE_CAT_POLL && interface!=RADIO_INTERFACE_CAT_MON) return;
        portion=radio_get_band_portion();
    }
    if(portion!=status.current_band_portion) {
        status.new_band_portion=status.current_band_portion=portion;
        band_ctrl_change_band_portion(portion);
        display_handler_repaint();
    }
}
unsigned char band_ctrl_segment_count(void)
{ return current_band.segment_count<=BAND_SEGMENT_MAX ? current_band.segment_count : 0; }
unsigned char band_ctrl_frequency_segment(unsigned char band,unsigned int frequency)
{
    uint8_t i,count=band_ctrl_segment_count();
    if(!band || band!=status.selected_band) return BAND_UNDEFINED;
    /* Earlier segments have priority in overlapping legacy INI ranges.
     * At a shared boundary the next segment takes over; the final upper limit
     * remains inclusive, exactly as with the old low/high pair. */
    for(i=0;i<count;++i) {
        const struct_band_segment *s=current_band.segments+i;
        if(frequency>=s->low && (frequency<s->high || (i+1u==count && frequency==s->high))) return i+1u;
    }
    return BAND_UNDEFINED;
}
unsigned int band_ctrl_low_limit(unsigned char band)
{ return band && band<=BAND_MAX ? band_limits[band-1u].low : 0; }
unsigned int band_ctrl_high_limit(unsigned char band)
{ return band && band<=BAND_MAX ? band_limits[band-1u].high : 0; }
