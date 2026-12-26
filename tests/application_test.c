unsigned char band_ctrl_segment_count(void) { return 2; }
static unsigned char segment_tune_enabled;
unsigned char band_ctrl_segment_tune_enabled(void) { return segment_tune_enabled; }
static unsigned char segment_override;
unsigned char band_ctrl_segment_overridden(void) { return segment_override; }
void band_ctrl_clear_segment_override(void) { segment_override=0; }
unsigned int radio_get_cat_frequency(void) { return 0; }
unsigned char radio_freq_to_band(unsigned int f) { (void)f; return 0; }
unsigned char band_ctrl_frequency_segment(unsigned char b,unsigned int f) { (void)b; (void)f; return 0; }
#include "front_panel/application.h"
#include "front_panel/amplifier_presets.h"
#include "front_panel/main.h"
#include "front_panel/runtime.h"
#include "front_panel/sequencer.h"
#include "front_panel/errors.h"
#include "front_panel/led_control.h"
#include "front_panel/display_handler.h"
#include "front_panel/band_ctrl.h"
#include "front_panel/eeprom.h"
#include "front_panel/board.h"
#include "front_panel/event_handler.h"
#include "front_panel/ethernet.h"
#include "front_panel/powermeter.h"
#include "front_panel/menu.h"
#include "internal_comm.h"
#include "event_queue.h"
#include "wmv_bus/bus_ping.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
front_runtime_state runtime;
extern unsigned int main_flags;
uint8_t PORTB;
static uint32_t now;
static uint8_t healthy=1,flags=1,allowed=1,route_busy,wire_busy,ptt_outputs,idle_inhibit;
static uint8_t bus_ready,tx_busy;
static uint16_t vswr,reflected,lock_mask;
static enum enum_led_ptt_state ptt_led;
static struct_ptt config;
static uint8_t setup,radio_model,radio_interface=RADIO_INTERFACE_MANUAL;
static struct_setting saved_settings;
static struct_runtime_settings saved_runtime;
static unsigned int headings[4];
static unsigned char rotator_flags[4];
static unsigned redraws,band_changes;
static unsigned radio_tracking_resets;
void band_ctrl_reset_radio_tracking(void) { ++radio_tracking_resets; }
static uint8_t menu_position,tx_leds;
static unsigned cleared_band_warnings;
static unsigned int visible_view=DISPLAY_HANDLER_VIEW_ANTENNAS;
static uint8_t test_driver;
unsigned char antenna_ctrl_check_address_in_use(unsigned char address) { return test_driver && address==test_driver; }
#ifdef WMV_UPDATE_PROTOTYPE
static uint8_t held_driver;
uint8_t panel_held_driver(void) { return held_driver; }
uint8_t panel_target_held(uint8_t address) { return address && address==held_driver; }
#endif
unsigned char band_ctrl_check_address_in_use(unsigned char address) { (void)address; return 0; }
void event_handler_process_ps2(unsigned char code) { (void)code; }
static unsigned char decoded_bcd_band;
void radio_set_current_band(unsigned char band) { decoded_bcd_band=band; }
unsigned char antenna_ctrl_get_rotator_addr(unsigned char index) { return index+4; }
unsigned char antenna_ctrl_get_rotator_sub_addr(unsigned char index) { (void)index; return 0; }
unsigned int antenna_ctrl_get_direction(unsigned char index) { return headings[index]; }
void antenna_ctrl_set_direction(unsigned int heading,unsigned char index) { headings[index]=heading; }
unsigned char antenna_ctrl_get_rotator_flags(unsigned char index) { return rotator_flags[index]; }
void antenna_ctrl_set_rotator_flags(unsigned char index,unsigned char value) { rotator_flags[index]=value; }
void led_set_rotation_active(enum enum_led_state state) { (void)state; }
unsigned char ethernet_is_active(void) { return 0; }
void remote_control_forward_terminal(unsigned char a,unsigned char n,unsigned char *d) { (void)a;(void)n;(void)d; }
void ethernet_send_data(unsigned char s,unsigned char c,unsigned char n,unsigned char *d) { (void)s;(void)c;(void)n;(void)d; }
static unsigned meter_peak;
void powermeter_update_report(const MeterReport *r) { reflected=r->reflected; vswr=r->vswr; meter_peak=r->peak; }
unsigned char internal_comm_add_tx_message(unsigned char c,unsigned char n,char *d) { (void)c;(void)n;(void)d; return 1; }
unsigned char ih_poll_ext_devices(void) { return 255; }
unsigned int eeprom_get_band_lock_conf(unsigned char band) { assert(band>=1 && band<=BAND_MAX); return lock_mask; }
void shutdown_request(void) {}
void led_set_tx_ant(unsigned char index,enum enum_led_state state)
{ assert(index>=1 && index<=4); if(state==LED_STATE_ON) tx_leds|=1u<<(index-1u); else tx_leds&=~(1u<<(index-1u)); }
unsigned char sub_menu_get_combination_count(unsigned char index) { (void)index; return 0; }
unsigned char antenna_ctrl_get_rx_antenna_count(void) { return 0; }
void eeprom_save_runtime_settings(struct_runtime_settings *data) { saved_runtime=*data; }
static char status_text[25];
void display_handler_set_status_field_text_P(unsigned char length,const char *text)
{
    assert(length<sizeof status_text);
    memcpy(status_text,text,length); status_text[length]=0;
}
void display_handler_set_status_field_text(unsigned char length,char *text)
{ display_handler_set_status_field_text_P(length,text); }
unsigned char antenna_ctrl_get_antenna_to_rotate(void) { return 255; }
char *antenna_ctrl_get_antenna_text(unsigned char index) { (void)index; return ""; }
uint8_t bus_allowed_to_send(void) { return bus_ready; }
uint8_t bus_tx_idle(void) { return !tx_busy; }
#ifdef WMV_TRANSACTIONS
static uint8_t mode_unsent;
uint8_t bus_tx_request_unsent(uint8_t address,uint8_t sequence)
{ assert(address==8 && sequence && !(sequence&1)); return mode_unsent; }
#endif
static uint8_t ping_slots, ping_rx;
static unsigned ping_count;
static bus_result ping_result=WMV_OK;
uint8_t bus_tx_available(void) { return ping_slots; }
void main_update_mainbox_list(unsigned char address) { (void)address; }
static unsigned tune_commands;
bus_result bus_add_tx_message(uint8_t f,uint8_t t,uint8_t flags,uint8_t c,uint8_t n,const uint8_t *d)
{
    if(c==BUS_CMD_PING) {
        assert(bus_ready && ping_slots && f==1 && t==BUS_BROADCAST_ADDR && !flags && n==5);
        assert(d[0]==DEVICE_ID_MAINBOX && d[1]==main_get_ptt_interlock_input());
        assert(d[2]==status.selected_band && d[3]==status.selected_ant);
        if(ping_result!=WMV_OK) return ping_result;
        ping_rx=d[4]; ++ping_count;
    } else if(c==BUS_CMD_AMPLIFIER_TUNE) {
        assert(f==1 && t==8 && flags==WMV_ACK_REQUEST && n==4);
        assert(d[1]==BAND_20M && d[2]==1 && d[3]==1);
        ++tune_commands;
    }
    return WMV_OK;
}
void band_ctrl_change_band(unsigned char band) { assert(band<=BAND_MAX); ++band_changes; status.selected_band=band; }
void eeprom_read_table(void) {}
void radio_interface_load_eeprom(void) {}
void antenna_ctrl_rx_ant_read_eeprom(void) {}
void eeprom_get_runtime_settings(struct_runtime_settings *data) { *data=saved_runtime; }
void eeprom_get_settings_structure(struct_setting *data) { *data=saved_settings; }
static unsigned char saved_txrx_enabled=1;
static unsigned char saved_sk3w_buttons, saved_allow_followers;
unsigned char eeprom_get_allow_band_followers(void) { return saved_allow_followers; }
unsigned char eeprom_get_sk3w_buttons(void) { return saved_sk3w_buttons; }
unsigned char eeprom_get_txrx_enabled(void) { return saved_txrx_enabled; }
void computer_interface_activate_setup(void) { setup=1; }
unsigned char computer_interface_is_active(void) { return setup; }
unsigned char radio_interface_get_interface(void) { return radio_interface; }
unsigned char radio_interface_get_model(void) { return radio_model; }
unsigned char radio_get_cat_enabled(void) { return 0; }
unsigned char radio_interface_get_baudrate(void) { return 0; }
unsigned char radio_interface_get_stopbits(void) { return 1; }
uint32_t event_queue_time(void) { return now; }
uint8_t output_routes_busy(void) { return route_busy; }
uint8_t output_routes_critical_busy(void) { return route_busy; }
void output_routes_discovered(uint8_t address) { assert(address && address<255); }
unsigned char internal_comm_check_critical_cmd_state(void) { return wire_busy; }
uint8_t bus_check_critical_cmd_state(void) { return 0; }
unsigned char eeprom_is_healthy(void) { return healthy; }
void eeprom_get_ptt_data(struct_ptt *p) { *p=config; }
unsigned char antenna_ctrl_comb_allowed(unsigned char mask) { assert(mask<16); return allowed; }
unsigned char antenna_ctrl_get_flags(unsigned char index) { assert(index<4); return flags; }
unsigned char radio_get_ptt_status(void) { return ptt_outputs; }
#define RADIO_OUTPUT(name,bit,on) void name(void) { if(on) ptt_outputs|=bit; else ptt_outputs&=~bit; main_update_ptt_status(); }
RADIO_OUTPUT(radio_tx_active,4,1) RADIO_OUTPUT(radio_tx_deactive,4,0)
RADIO_OUTPUT(radio_ptt_active,1,1) RADIO_OUTPUT(radio_ptt_deactive,1,0)
RADIO_OUTPUT(radio_amp_ptt_active,2,1) RADIO_OUTPUT(radio_amp_ptt_deactive,2,0)
void radio_inhibit_low(void) { idle_inhibit=0; }
void radio_inhibit_high(void) { idle_inhibit=1; }
unsigned int band_ctrl_get_lock_conf(void) { return lock_mask; }
unsigned int powermeter_get_vswr(void) { return vswr; }
unsigned int powermeter_get_ref_power(void) { return reflected; }
uint8_t bus_get_address(void) { return 1; }
void led_set_ptt(enum enum_led_ptt_state state) { ptt_led=state; }
void led_set_error(enum enum_led_state state) { (void)state; }
void led_set_menu(enum enum_led_state state) { (void)state; }
unsigned char display_handler_screensaver_mode(void) { return 0; }
void display_handler_disable_screensaver(void) {}
void display_handler_set_backlight(unsigned char level) { (void)level; }
void display_handler_repaint(void) { ++redraws; }
unsigned int display_handler_get_view(void) { return visible_view; }
void display_handler_new_view(unsigned int view) { assert(view==DISPLAY_HANDLER_VIEW_MENU); }
void menu_reset(void) { menu_position=0; }
void menu_set_pos(unsigned char pos) { menu_position=pos; }
unsigned char menu_curr_pos(void) { return menu_position; }
void menu_open_errors(void) { menu_position=MENU_POS_SHOW_ERRORS; status.function_status|=1u<<FUNC_STATUS_MENU_ACTIVE; }
void menu_band_conflict_cleared(void) { assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE)); ++cleared_band_warnings; }
static void check(uint8_t expected) { main_update_ptt_status(); assert(main_get_inhibit_state()==expected); }

static uint8_t power_guard;
uint8_t cat_power_inhibited(void) { return power_guard; }
uint8_t cat_power_status(void) { return power_guard ? 3 : 0; }
uint8_t frequency_display_text(char *p,uint8_t n,uint8_t permanent) { (void)p; (void)n; (void)permanent; return 0; }

static void check_ping_timing(void)
{
    bus_ready=ping_slots=1;
    status.selected_rx_antenna=12;
    runtime.counter_ping_interval=BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1;
    application_poll_ping(); assert(!ping_count);
    ptt_outputs=4;
    application_poll_ping(); assert(ping_count==1 && ping_rx==(128|12) && !runtime.counter_ping_interval);
    ptt_outputs=7; application_poll_ping();
    ptt_outputs=5; application_poll_ping(); assert(ping_count==1);
    ptt_outputs=0; application_poll_ping(); assert(ping_count==2 && ping_rx==12);

    /* A short pulse entirely behind queued traffic must not replay later. */
    tx_busy=1; ptt_outputs=4; application_poll_ping();
    ptt_outputs=0; tx_busy=0; application_poll_ping(); assert(ping_count==2);
    bus_ready=0; ptt_outputs=4; application_poll_ping();
    bus_ready=1; ping_result=WMV_FULL; application_poll_ping(); assert(ping_count==2);
    ping_result=WMV_OK; application_poll_ping(); assert(ping_count==3 && ping_rx==(128|12));

    /* A due heartbeat carries the latest state even on a busy queue. */
    tx_busy=1; ping_slots=0; ptt_outputs=0;
    runtime.counter_ping_interval=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    application_poll_ping(); assert(ping_count==3 && runtime.counter_ping_interval);
    ping_slots=1; application_poll_ping(); assert(ping_count==4 && ping_rx==12);
    tx_busy=0; application_poll_ping(); assert(ping_count==4 && !runtime.counter_ping_interval);
    runtime.counter_ping_interval=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    application_poll_ping(); assert(ping_count==5 && ping_rx==12);
    ptt_outputs=4; send_ping(); application_poll_ping();
    assert(ping_count==6 && ping_rx==(128|12));
    ptt_outputs=0; application_poll_ping(); assert(ping_count==7 && ping_rx==12);
    status.selected_rx_antenna=bus_ready=ping_slots=0;
}

int main(void)
{
    struct_setting *settings=main_get_settings_ptr();
    BUS_MESSAGE message={0};
    uint8_t i,ping_data[4]={1,5,0,0};
    bus_ping_init();
    {
        struct_comm_interface_msg bcd={0};
        bcd.cmd=INT_COMM_GET_BAND_BCD_STATUS; bcd.length=1;
        for(i=0;i<16;++i) {
            bcd.data[0]=i; event_internal_comm_parse_message(bcd);
            assert(decoded_bcd_band==(i<=9 ? i : i==10 ? BAND_6M : BAND_UNDEFINED));
        }
    }
    status.selected_band=5; status.new_band=3; status.current_band_portion=BAND_HIGH;
    status.selected_ant=0x22;
    check_ping_timing();
    main_set_new_band(5);
    assert(!band_changes && status.new_band==5 && status.current_band_portion==BAND_HIGH && status.selected_ant==0x22);
    main_set_new_band(6); assert(band_changes==1 && status.selected_band==6 && status.current_band_portion==BAND_LOW);
    ptt_outputs=1; main_set_new_band(7); assert(band_changes==1 && status.selected_band==6); ptt_outputs=0;
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    assert(main_set_new_band(0) && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
    radio_interface=RADIO_INTERFACE_BCD; runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL;
    segment_override=1;
    assert(main_release_band() && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
    assert(segment_override);
    assert(main_set_new_band(0) && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO); /* Already None also restores the default. */
    assert(!segment_override);
    assert(main_flags&(1u<<FLAG_POLL_RADIO));
    radio_interface=RADIO_INTERFACE_MANUAL; runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    ptt_outputs=4; assert(!main_set_new_band(0) && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    ptt_outputs=0;
    {
        unsigned before=radio_tracking_resets;
        main_set_band_change_mode(BAND_CHANGE_MODE_MANUAL);
        main_set_band_change_mode(BAND_CHANGE_MODE_MANUAL);
        assert(radio_tracking_resets==before+2); /* Re-selection refreshes the baseline too. */
        main_set_band_change_mode(255); assert(radio_tracking_resets==before+2);
    }
    status.selected_band=5; status.current_band_portion=BAND_LOW; status.selected_ant=1;
    status.function_status=(1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_SELECT_ANT_ROTATE);
    status.knob_function=KNOB_FUNCTION_SET_HEADING; status.antenna_to_rotate=0; tx_leds=15;
    set_knob_function(KNOB_FUNCTION_RX_ANT); assert(tx_leds==1);
    set_knob_function(KNOB_FUNCTION_AUTO); assert(status.knob_function==KNOB_FUNCTION_SET_HEADING);
    status.function_status=0; set_knob_function(KNOB_FUNCTION_AUTO);
    check(INHIBIT_OK_TO_SEND); assert(ptt_led==LED_STATE_PTT_OK && !(PORTB&(1u<<ALARM_OUTPUT_BIT)));
    status.selected_band=255; check(INHIBIT_NOT_OK_TO_SEND); status.selected_band=5;
    status.current_band_portion=0; check(INHIBIT_NOT_OK_TO_SEND); status.current_band_portion=BAND_LOW;
    runtime_settings.antenna_disabled[4]=1; check(INHIBIT_NOT_OK_TO_SEND); runtime_settings.antenna_disabled[4]=0;
    allowed=0; check(INHIBIT_NOT_OK_TO_SEND); allowed=1; flags=0; check(INHIBIT_NOT_OK_TO_SEND); flags=1;
    settings->amp_ctrl_enabled=1; settings->amp_addr=8;
    message.from_addr=8; message.cmd=BUS_CMD_AMPLIFIER_GET_STATUS; message.length=5;
    message.data[1]=(1u<<AMP_STATUS_MAINS)|(1u<<AMP_STATUS_OPR_STBY);
    message.data[2]=AMP_OP_STATUS_READY; message.data[3]=5;
    event_bus_parse_message(message); assert(!status.amp_antenna_known); check(INHIBIT_OK_TO_SEND);
    {
        uint32_t previous=now;
        BUS_MESSAGE unrelated=message;
        now=UINT32_MAX-2000u;
        event_bus_parse_message(message);
        now+=4u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL-1u;
        event_check_pings(); check(INHIBIT_OK_TO_SEND); assert(event_amplifier_status_fresh());
        unrelated.from_addr=9; event_bus_parse_message(unrelated);
        ++now; assert(!event_amplifier_status_fresh());
        event_check_pings(); check(INHIBIT_NOT_OK_TO_SEND);
        assert(status.amp_op_status==AMP_OP_STATUS_ERROR);
        event_bus_parse_message(message); check(INHIBIT_OK_TO_SEND);
        unrelated=message; unrelated.data[1]=1u<<AMP_STATUS_MAINS;
        event_bus_parse_message(unrelated);
        now+=4u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL; event_check_pings(); check(INHIBIT_OK_TO_SEND);
        now=previous;
    }
    message.data[3]=2; event_bus_parse_message(message); check(INHIBIT_NOT_OK_TO_SEND);
    message.data[1]=1u<<AMP_STATUS_MAINS; event_bus_parse_message(message); check(INHIBIT_OK_TO_SEND); /* Standby. */
    message.data[1]=0; event_bus_parse_message(message); check(INHIBIT_OK_TO_SEND); /* Off. */
    message.data[1]=(1u<<AMP_STATUS_MAINS)|(1u<<AMP_STATUS_OPR_STBY);
    event_bus_parse_message(message); check(INHIBIT_NOT_OK_TO_SEND);
    message.data[3]=5; event_bus_parse_message(message); check(INHIBIT_OK_TO_SEND);
    { unsigned before=redraws; event_bus_parse_message(message); assert(redraws==before); }
    message.length=6; message.data[5]=2;
    event_bus_parse_message(message); assert(status.amp_antenna_known); check(INHIBIT_NOT_OK_TO_SEND);
    message.length=4; event_bus_parse_message(message); assert(status.amp_antenna_comb==2);
    message.length=6; message.data[5]=1; event_bus_parse_message(message);
    check(INHIBIT_OK_TO_SEND);
    /* A1 identifies the shared amplifier preset, even when A2+A3 are routed.
     * The physical relays still use their own combination and lockouts. */
    status.selected_ant=6; amplifier_presets_reset();
    check(INHIBIT_OK_TO_SEND);
    runtime_settings.antenna_disabled[4]=2; check(INHIBIT_NOT_OK_TO_SEND);
    runtime_settings.antenna_disabled[4]=0; check(INHIBIT_OK_TO_SEND);
    message.data[5]=6; event_bus_parse_message(message); check(INHIBIT_NOT_OK_TO_SEND);
    settings->amp_func_conf=1u<<AMP_ANTENNA_PRESETS_ENABLED;
    amplifier_presets_reset(); check(INHIBIT_OK_TO_SEND);
    message.data[5]=1; event_bus_parse_message(message); check(INHIBIT_NOT_OK_TO_SEND);
    settings->amp_func_conf=0;
    amplifier_presets_reset(); check(INHIBIT_OK_TO_SEND);
    /* A segment key must lock PTT immediately, even when the previous band
     * and antenna still match and antenna presets are disabled. */
    amplifier_presets_manual_recall(2);
    assert(main_get_inhibit_state()==INHIBIT_NOT_OK_TO_SEND);
    message.data[4]=2; event_bus_parse_message(message); check(INHIBIT_NOT_OK_TO_SEND);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    message.data[4]=1; event_bus_parse_message(message); check(INHIBIT_NOT_OK_TO_SEND);
    message.data[4]=2; event_bus_parse_message(message); check(INHIBIT_OK_TO_SEND);
    /* A real status frame reporting TUNING accepts a new target, but only
     * READY for the replacement may release the transmit inhibit. */
    bus_ready=segment_tune_enabled=segment_override=1;
    settings->amp_band_seg_count=3; status.current_band_portion=2;
    settings->status_field_index=STATUS_FIELD_AMP_STATUS;
    message.data[2]=AMP_OP_STATUS_TUNING; event_bus_parse_message(message);
    assert(!strcmp(status_text,"S2* Amp: Tuning"));
    amplifier_presets_segment_selected(); amplifier_presets_poll();
    assert(tune_commands==1); check(INHIBIT_NOT_OK_TO_SEND);
    settings->status_field_index=STATUS_FIELD_AMP_BAND_SEGMENT_STATUS;
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
    message.data[2]=AMP_OP_STATUS_READY; event_bus_parse_message(message);
    assert(!strcmp(status_text,"S2* Amp S3")); check(INHIBIT_NOT_OK_TO_SEND);
    status.selected_ant=8; amplifier_presets_poll();
    assert(tune_commands==1 && status.selected_ant==8);
    message.data[2]=AMP_OP_STATUS_TUNING; message.data[4]=1;
    event_bus_parse_message(message); amplifier_presets_poll();
    assert(tune_commands==1); check(INHIBIT_NOT_OK_TO_SEND);
    message.data[2]=AMP_OP_STATUS_READY; event_bus_parse_message(message);
    assert(!strcmp(status_text,"S2* Amp S2")); check(INHIBIT_OK_TO_SEND);
    status.selected_ant=1;
    bus_ready=segment_tune_enabled=segment_override=0;
    main_update_status_field(); assert(!strcmp(status_text,"S2"));
    settings->status_field_index=STATUS_FIELD_NONE; status.current_band_portion=1;
    /* With old five-byte amplifier status, opt-in recall must inhibit from
     * the instant of a selection change, before the foreground sends it. */
    status.amp_antenna_known=0;
    settings->amp_func_conf=1u<<AMP_ANTENNA_PRESETS_ENABLED;
    amplifier_presets_reset(); status.selected_ant=2;
    check(INHIBIT_NOT_OK_TO_SEND);
    settings->amp_func_conf=0; check(INHIBIT_OK_TO_SEND);
    amplifier_presets_poll(); status.selected_ant=1; settings->amp_ctrl_enabled=0;
    {
        unsigned before=redraws;
        visible_view=DISPLAY_HANDLER_VIEW_MENU; menu_position=MENU_POS_BACKLIGHT_LEVEL;
        ++message.data[4]; event_bus_parse_message(message); assert(redraws==before);
        menu_position=MENU_POS_AMP_STATUS; ++message.data[4]; event_bus_parse_message(message); assert(redraws==before+1);
        visible_view=DISPLAY_HANDLER_VIEW_POWERMETER; ++message.data[4]; event_bus_parse_message(message); assert(redraws==before+1);
        message.cmd=BUS_CMD_ROTATOR_STATUS_UPDATE; message.length=7; message.from_addr=4;
        memset(message.data,0,sizeof message.data); message.data[3]=90;
        event_bus_parse_message(message); assert(headings[0]==90 && redraws==before+1);
        visible_view=DISPLAY_HANDLER_VIEW_MENU; ++message.data[3]; event_bus_parse_message(message); assert(redraws==before+1);
        visible_view=DISPLAY_HANDLER_VIEW_ANTENNAS; ++message.data[3]; event_bus_parse_message(message); assert(redraws==before+2);
        /* A broadcast from another operator reaches this band by physical
         * address and subaddress. A second target can change in mid-turn. */
        message.data[0]=DEVICE_ID_ROTATOR_UNIT;
        message.data[4]=1; message.data[5]=14; message.data[6]=1u<<FLAG_ROTATOR_ROTATION_CW;
        event_bus_parse_message(message);
        assert(event_rotator_target(0)==270 && event_rotator_target(1)==UINT16_MAX);
        message.data[1]=1; message.data[5]=15; event_bus_parse_message(message);
        assert(event_rotator_target(0)==270);
        message.data[1]=0; message.length=6; event_bus_parse_message(message);
        assert(event_rotator_target(0)==270);
        message.length=7; event_bus_parse_message(message); assert(event_rotator_target(0)==271);
        message.from_addr=5; message.data[4]=message.data[5]=0; message.data[6]=1u<<FLAG_ROTATOR_ROTATION_CCW;
        event_bus_parse_message(message); assert(event_rotator_target(1)==0 && event_rotator_target(0)==271);
        message.data[5]=message.data[3]; event_bus_parse_message(message); /* Manual turn. */
        assert(event_rotator_target(1)==UINT16_MAX);
        message.data[4]=1; message.data[5]=105; event_bus_parse_message(message);
        assert(event_rotator_target(1)==UINT16_MAX); /* Invalid bearing, 361. */
        message.data[5]=104; event_bus_parse_message(message); assert(event_rotator_target(1)==0);
        message.data[6]|=1u<<FLAG_ROTATOR_ROTATION_CW; event_bus_parse_message(message);
        assert(event_rotator_target(1)==UINT16_MAX); /* Conflicting directions. */
        message.data[6]=1u<<FLAG_ROTATOR_NO_ROTATION; event_bus_parse_message(message);
        assert(event_rotator_target(1)==UINT16_MAX && event_rotator_target(4)==UINT16_MAX);
        event_reset_rotators(); assert(event_rotator_target(0)==UINT16_MAX);
        message.from_addr=4; message.data[6]=1u<<FLAG_ROTATOR_ROTATION_CW;
        event_bus_parse_message(message); assert(event_rotator_target(0)==0);
        memset(message.data,0,sizeof message.data);
    }
    message.cmd=BUS_CMD_ROTATOR_ERROR; message.length=3; message.from_addr=4; message.data[1]=1;
    event_bus_parse_message(message); assert(event_rotator_target(0)==UINT16_MAX);
    message.from_addr=5; event_bus_parse_message(message);
    message.data[1]=0; event_bus_parse_message(message); assert(error_handler_get_state(ERROR_TYPE_ROTATOR_ERROR));
    {
        unsigned before=redraws;
        message.from_addr=4; event_bus_parse_message(message); assert(!error_handler_get_state(ERROR_TYPE_ROTATOR_ERROR));
        assert(redraws==before+1); /* Background clear refreshes the open Errors menu. */
        event_bus_parse_message(message); assert(redraws==before+1);
    }
    message.data[1]=1; event_bus_parse_message(message); event_reset_rotators();
    assert(!error_handler_get_state(ERROR_TYPE_ROTATOR_ERROR));
    now=UINT32_MAX-100u; route_busy=1; main_update_critical_list(); check(INHIBIT_NOT_OK_TO_SEND);
    route_busy=0; wire_busy=1; main_update_critical_list(); assert(status.curr_critical_cmd_state);
    wire_busy=0; main_update_critical_list(); now+=199; main_update_critical_list(); assert(status.curr_critical_cmd_state);
    ++now; main_update_critical_list(); check(INHIBIT_OK_TO_SEND);
    main_flags=(1u<<FLAG_CHANGE_RX_ANT)|(1u<<FLAG_PROCESS_RX_ANT_CHANGE);
    main_update_critical_list(); check(INHIBIT_OK_TO_SEND);
    main_flags=1u<<FLAG_CHANGE_SUBMENU; main_update_critical_list(); check(INHIBIT_NOT_OK_TO_SEND);
    main_flags=0; main_update_critical_list(); now+=200; main_update_critical_list(); check(INHIBIT_OK_TO_SEND);
    power_guard=1; check(INHIBIT_NOT_OK_TO_SEND);
    healthy=0; power_guard=0; check(INHIBIT_NOT_OK_TO_SEND);
    healthy=1; check(INHIBIT_OK_TO_SEND); /* Removing power's lock never removes another guard. */
    config.ptt_input=1u<<PTT_INPUT_FOOTSWITCH; config.footswitch=(struct_ptt_sequencer){0,20,0,10,0,5,1,7};
    sequencer_load_eeprom(); assert(idle_inhibit==1);
    bus_ready=ping_slots=1; ping_count=0;
    sequencer_footsw_pressed(); assert(ptt_outputs==7);
    application_poll_ping(); assert(ping_count==1 && (ping_rx&128));
    settings->powermeter_ref_power_limit[4]=100;
    {
        BUS_MESSAGE reading={0};
        unsigned char previous=runtime_settings.powermeter_address;
        runtime_settings.powermeter_address=12;
        reading.cmd=BUS_CMD_POWERMETER_STATUS; reading.from_addr=12;
        reading.data[2]=100; reading.data[4]=8; reading.data[6]=125;
        reading.data[7]=5; reading.data[8]=170;
        reading.length=7; event_bus_parse_message(reading); assert(meter_peak==100);
        reading.length=9; event_bus_parse_message(reading);
        assert(meter_peak==1450 && reflected==8 && vswr==125);
        application_check_protection(); assert(!error_handler_get_state(ERROR_TYPE_HIGH_REF_POWER));
        reading.data[4]=100; reading.length=8; event_bus_parse_message(reading);
        assert(reflected==8); /* Incomplete peak word. */
        reading.length=9; event_bus_parse_message(reading);
        runtime_settings.powermeter_address=previous;
    }
    application_check_protection(); assert(error_handler_get_state(ERROR_TYPE_HIGH_REF_POWER) && ptt_outputs==7);
    now+=50; sequencer_poll(); now+=50; sequencer_poll(); assert(ptt_outputs==5);
    application_poll_ping(); assert(ping_count==1); /* Radio release tail still active. */
    now+=100; sequencer_poll(); assert(!ptt_outputs);
    application_poll_ping(); assert(ping_count==2 && !(ping_rx&128));
    bus_ready=ping_slots=0;
    error_handler_clear_all(); sequencer_poll(); assert(!ptt_outputs); /* Held input stays suppressed. */
    reflected=0; sequencer_footsw_released(); sequencer_footsw_pressed(); assert(ptt_outputs==7);
    bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,ping_data); lock_mask=1u<<4;
    application_check_protection(); assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    now+=50; sequencer_poll(); now+=50; sequencer_poll(); now+=100; sequencer_poll(); assert(!ptt_outputs);
    lock_mask=0; application_check_protection();
    assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    sequencer_poll(); assert(!ptt_outputs); /* Clearing a live conflict must not re-key held PTT. */
    error_handler_clear_all(); healthy=0; check(INHIBIT_NOT_OK_TO_SEND); healthy=1;
    status.function_status|=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS; check(INHIBIT_NOT_OK_TO_SEND);
    assert(!ext_key_get_assignment(255) && !main_get_powermeter_address(255));
    bus_ping_init(); lock_mask=1u<<4;
    for(i=2;i<=8;++i) { ping_data[1]=i==8 ? 5 : 1; bus_ping_new_stamp(200+i,DEVICE_ID_MAINBOX,4,ping_data); }
    assert(!main_band_change_ok(5) && status.selected_band==5);
    application_check_protection(); assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    message=(BUS_MESSAGE){208,1,0,0,BUS_CMD_PING,1,{DEVICE_ID_MAINBOX}};
    event_bus_parse_message(message); assert(!main_band_change_ok(5)); /* Truncated ping must not clear ownership. */
    message.length=5; message.data[2]=255;
    event_bus_parse_message(message); assert(!main_band_change_ok(5)); /* Nor may an invalid band value. */
    ping_data[1]=255; bus_ping_new_stamp(208,DEVICE_ID_MAINBOX,4,ping_data); assert(main_band_change_ok(5));
    healthy=0; assert(!main_band_change_ok(5)); healthy=1;
    ping_data[1]=5; bus_ping_new_stamp(208,DEVICE_ID_MAINBOX,4,ping_data); assert(!main_band_change_ok(5));
    bus_ping_init(); lock_mask=0; error_handler_clear_all();
    status.function_status&=~(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS); check(INHIBIT_OK_TO_SEND);
    /* A rejected band has no active route from which to find its lock mask. */
    assert(main_set_new_band(0)); lock_mask=1u<<(BAND_60M-1u); ping_data[1]=BAND_60M;
    bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,ping_data);
    assert(!main_band_change_ok(BAND_60M)); main_report_band_conflict(BAND_60M);
    assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    application_check_protection(); assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    error_handler_set(ERROR_TYPE_HIGH_VSWR,1,0);
    assert(error_handler_clear_latched()==1 && error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    ping_data[1]=BAND_40M; bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,ping_data);
    application_check_protection(); assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    ping_data[1]=BAND_60M; bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,ping_data);
    main_report_band_conflict(BAND_60M); assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    main_report_band_conflict(BAND_UNDEFINED); assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    main_report_band_conflict(BAND_60M); assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    assert(main_set_new_band(0) && !error_handler_get_state(ERROR_TYPE_BAND_IN_USE)); /* Explicit None cancels it. */
    main_report_band_conflict(BAND_60M); error_handler_set(ERROR_TYPE_HIGH_VSWR,1,0);
    lock_mask=0; assert(main_set_new_band(BAND_40M));
    assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE) && error_handler_get_state(ERROR_TYPE_HIGH_VSWR));
    error_handler_clear_all(); assert(main_set_new_band(0)); lock_mask=1u<<(BAND_60M-1u);
    main_report_band_conflict(BAND_60M); assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    bus_ping_advance(BUS_PING_TIMEOUT_LIMIT+1u); application_check_protection();
    assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
    /* Report the conflicting band and peer, even for a cross-band path lock. */
    bus_ping_init(); lock_mask=(1u<<(BAND_17M-1u))|(1u<<(BAND_20M-1u)); ping_data[1]=BAND_17M;
    bus_ping_new_stamp(254,DEVICE_ID_MAINBOX,4,ping_data); main_report_band_conflict(BAND_80M);
    assert(error_handler_get_blocking_band()==BAND_17M && error_handler_get_band_address()==254);
    {
        unsigned before=redraws,cleared=cleared_band_warnings;
        application_check_protection(); assert(redraws==before); /* Unchanged pings do not redraw. */
        ping_data[1]=BAND_20M; bus_ping_new_stamp(254,DEVICE_ID_MAINBOX,4,ping_data);
        application_check_protection(); assert(error_handler_get_blocking_band()==BAND_20M && redraws>before);
        bus_ping_clear_device(254); bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,ping_data);
        application_check_protection(); assert(error_handler_get_band_address()==2);
        lock_mask=0; assert(main_set_new_band(BAND_40M));
        assert(!error_handler_get_blocking_band() && !error_handler_get_band_address() && cleared_band_warnings==cleared+1);
    }
    lock_mask=0; bus_ping_init(); main_set_new_band(5); status.selected_ant=1; check(INHIBIT_OK_TO_SEND);
    for(i=1;i<=DEF_NR_DEVICES;++i) bus_ping_new_stamp(i,DEVICE_ID_DRIVER_POS,4,ping_data);
    bus_ping_new_stamp(254,DEVICE_ID_MAINBOX,4,ping_data); check(INHIBIT_NOT_OK_TO_SEND);
    event_check_pings(); assert(error_handler_get_state(ERROR_TYPE_BUS_RX_QUEUE_FULL));
    error_handler_clear_all(); check(INHIBIT_NOT_OK_TO_SEND); /* Acknowledge cannot hide incomplete discovery. */
    bus_ping_init(); error_handler_clear_all(); check(INHIBIT_OK_TO_SEND);
#ifdef WMV_UPDATE_PROTOTYPE
    held_driver=12; test_driver=12; check(INHIBIT_NOT_OK_TO_SEND);
    bus_ping_new_stamp(12,DEVICE_ID_DRIVER_POS,0,NULL);
    bus_ping_advance(BUS_PING_TIMEOUT_LIMIT+1u); event_check_pings();
    assert(!error_handler_get_state(ERROR_TYPE_ANT_PING_TIMEOUT));
    check(INHIBIT_NOT_OK_TO_SEND);
    test_driver=13;
    bus_ping_new_stamp(13,DEVICE_ID_DRIVER_NEG,0,NULL);
    bus_ping_advance(BUS_PING_TIMEOUT_LIMIT+1u); event_check_pings();
    assert(error_handler_get_state(ERROR_TYPE_ANT_PING_TIMEOUT));
    held_driver=0; check(INHIBIT_NOT_OK_TO_SEND);
    test_driver=0; bus_ping_init(); error_handler_clear_all(); check(INHIBIT_OK_TO_SEND);
#endif
    /* An explicit amplifier inhibit must stop an active sequence and suppress
     * the held footswitch, even when it did not arrive as an error packet. */
    sequencer_footsw_released(); settings->amp_ctrl_enabled=1;
    status.amp_flags=(1u<<AMP_STATUS_MAINS)|(1u<<AMP_STATUS_OPR_STBY);
    status.amp_band=5; status.amp_op_status=AMP_OP_STATUS_READY; status.amp_antenna_known=0;
    sequencer_footsw_pressed(); assert(ptt_outputs==7);
    status.amp_op_status=AMP_OP_STATUS_TUNING; main_update_ptt_status(); sequencer_poll();
    now+=50; sequencer_poll(); now+=50; sequencer_poll(); now+=100; sequencer_poll();
    assert(!ptt_outputs);
    status.amp_op_status=AMP_OP_STATUS_READY; main_update_ptt_status(); sequencer_poll();
    assert(!ptt_outputs); sequencer_footsw_released();
    {
        BUS_MESSAGE report={8,1,0,0,BUS_CMD_AMPLIFIER_GET_STATUS,6,{0,1,AMP_OP_STATUS_STDBY,BAND_40M,0,1}};
        settings->amp_addr=8;
        event_bus_parse_message(report); check(INHIBIT_OK_TO_SEND);
        tx_busy=1;
        amplifier_mode_requested(0);
        assert(main_get_inhibit_state()==INHIBIT_NOT_OK_TO_SEND);
        sequencer_footsw_pressed(); assert(!ptt_outputs);
        now+=2u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_bus_parse_message(report); check(INHIBIT_NOT_OK_TO_SEND);
        tx_busy=0; amplifier_presets_poll();
        amplifier_presets_reset(); /* Selecting a different preset cannot release this inhibit. */
        event_bus_parse_message(report); check(INHIBIT_NOT_OK_TO_SEND);
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        report.data[1]=3; report.data[2]=AMP_OP_STATUS_READY;
        event_bus_parse_message(report); check(INHIBIT_NOT_OK_TO_SEND); /* Wrong band. */
        report.data[3]=status.selected_band;
        event_bus_parse_message(report); check(INHIBIT_OK_TO_SEND);
        sequencer_poll(); assert(!ptt_outputs); sequencer_footsw_released();

        report.data[1]=1; report.data[2]=AMP_OP_STATUS_STDBY;
        event_bus_parse_message(report);
        amplifier_mode_requested(0); amplifier_presets_poll();
        now+=4u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_check_pings(); check(INHIBIT_NOT_OK_TO_SEND);
        assert(status.amp_op_status==AMP_OP_STATUS_ERROR && amplifier_mode_pending());
        report.data[2]=AMP_OP_STATUS_ERROR;
        event_bus_parse_message(report); check(INHIBIT_NOT_OK_TO_SEND);
        report.data[2]=AMP_OP_STATUS_STDBY;
        event_bus_parse_message(report); check(INHIBIT_NOT_OK_TO_SEND);
        event_bus_parse_message(report); check(INHIBIT_NOT_OK_TO_SEND);
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_bus_parse_message(report); check(INHIBIT_OK_TO_SEND); /* Confirmed refusal. */
        amplifier_mode_requested(0); amplifier_presets_poll();
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        report.data[1]=0; report.data[2]=AMP_OP_STATUS_OFF;
        event_bus_parse_message(report); check(INHIBIT_OK_TO_SEND);
    }
#ifdef WMV_TRANSACTIONS
    {
        BUS_MESSAGE standby={8,1,0,0,BUS_CMD_AMPLIFIER_GET_STATUS,6,{0,1,AMP_OP_STATUS_STDBY,5,0,1}};
        BUS_MESSAGE reply={8,1,0,0x33,BUS_CMD_AMPLIFIER_GET_STATUS,7,{0,3,AMP_OP_STATUS_READY,5,0,1,2}};
        BUS_MESSAGE bad;
        event_bus_parse_message(standby);
        amplifier_mode_requested(0xfe);
        amplifier_mode_requested(2); /* Newest toggle wins across sequence wrap. */
        assert(amplifier_mode_pending() && main_get_inhibit_state()==INHIBIT_NOT_OK_TO_SEND);
        tx_busy=1; mode_unsent=1;
        event_bus_parse_message(reply); /* New command still queued behind OPEN. */
        mode_unsent=0;
        bad=reply; bad.data[6]=0xfe; event_bus_parse_message(bad);
        bad=reply; bad.data[6]=0; event_bus_parse_message(bad);
        bad=reply; bad.data[6]=3; event_bus_parse_message(bad);
        bad=reply; bad.to_addr=0; event_bus_parse_message(bad);
        bad=reply; bad.to_addr=2; event_bus_parse_message(bad);
        bad=reply; bad.from_addr=9; event_bus_parse_message(bad);
        bad=reply; bad.data[0]=1; event_bus_parse_message(bad);
        bad=reply; bad.flags=0; event_bus_parse_message(bad);
        bad=reply; bad.length=8; event_bus_parse_message(bad);
        assert(amplifier_mode_pending() && status.amp_op_status==AMP_OP_STATUS_STDBY);
        event_bus_parse_message(standby); check(INHIBIT_NOT_OK_TO_SEND);
        /* No clock advance. The reply's own ACK still makes the bus busy. */
        event_bus_parse_message(reply);
        assert(!amplifier_mode_pending() && main_get_inhibit_state()==INHIBIT_OK_TO_SEND);
        bad=reply; bad.data[1]=1; bad.data[2]=AMP_OP_STATUS_STDBY;
        event_bus_parse_message(bad); /* Replayed tag cannot overwrite READY. */
        assert(status.amp_op_status==AMP_OP_STATUS_READY);
        amplifier_mode_requested(4);
        bad.data[6]=4; event_bus_parse_message(bad);
        assert(!amplifier_mode_pending() && status.amp_op_status==AMP_OP_STATUS_STDBY);

        amplifier_mode_requested(6);
        bad=reply; bad.data[6]=6; bad.data[3]=BAND_40M;
        event_bus_parse_message(bad); check(INHIBIT_NOT_OK_TO_SEND);
        assert(!amplifier_mode_pending());
        event_bus_parse_message(standby);
        amplifier_mode_requested(8);
        bad=reply; bad.data[6]=8; bad.data[5]=2;
        event_bus_parse_message(bad); check(INHIBIT_NOT_OK_TO_SEND);
        assert(!amplifier_mode_pending());
        event_bus_parse_message(standby);
        amplifier_mode_requested(10);
        bad=reply; bad.data[6]=10; bad.data[2]=AMP_OP_STATUS_ERROR;
        event_bus_parse_message(bad); check(INHIBIT_NOT_OK_TO_SEND);
        assert(status.amp_op_status==AMP_OP_STATUS_ERROR);

        /* A non-ready confirmation falls back to fresh untagged status. */
        tx_busy=0; amplifier_presets_poll();
        reply.length=6; reply.flags=0;
        event_bus_parse_message(reply); check(INHIBIT_NOT_OK_TO_SEND);
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_bus_parse_message(reply); check(INHIBIT_OK_TO_SEND);
        assert(!amplifier_mode_pending());

        /* A segment request queued behind Operate needs its own feedback. */
        event_bus_parse_message(standby);
        amplifier_mode_requested(12);
        amplifier_presets_manual_recall(2);
        bad=reply; bad.length=7; bad.flags=0x35; bad.data[6]=12;
        event_bus_parse_message(bad); check(INHIBIT_NOT_OK_TO_SEND);
        assert(!amplifier_mode_pending());
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_bus_parse_message(reply); check(INHIBIT_NOT_OK_TO_SEND);
        reply.data[4]=2; event_bus_parse_message(reply); check(INHIBIT_OK_TO_SEND);

        /* A lost confirmation must still work with ordinary reports. */
        event_bus_parse_message(standby);
        amplifier_mode_requested(14); amplifier_presets_poll();
        event_bus_parse_message(reply); check(INHIBIT_NOT_OK_TO_SEND);
        now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_bus_parse_message(reply); check(INHIBIT_OK_TO_SEND);
        assert(!amplifier_mode_pending());
    }
#endif
    {
        BUS_MESSAGE push={8,1,0,0,BUS_CMD_SET_PTT_STATUS,2,{0,1}};
        BUS_MESSAGE report={8,1,0,0,BUS_CMD_AMPLIFIER_GET_STATUS,6,{0,1,AMP_OP_STATUS_STDBY,5,0,1}};
        BUS_MESSAGE other=push;
        settings->amp_addr=8;
        event_bus_parse_message(report);
        other.to_addr=0;
        event_bus_parse_message(other); assert(!sequencer_inputs_held());
        other.to_addr=2;
        event_bus_parse_message(other); assert(!sequencer_inputs_held());
        event_bus_parse_message(push); sequencer_footsw_pressed();
        assert(sequencer_inputs_held()==9);
        other.to_addr=0; other.data[1]=0;
        event_bus_parse_message(other); assert(sequencer_inputs_held()==9);
        other.to_addr=1; other.from_addr=9;
        event_bus_parse_message(other); assert(sequencer_inputs_held()==9);
        other.data[1]=1;
        event_bus_parse_message(other); /* Cannot steal ownership and defeat the timeout. */
        now+=4u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        event_check_pings(); assert(sequencer_inputs_held()==1);
        event_bus_parse_message(other); assert(sequencer_inputs_held()==9);
        other.data[1]=0;
        event_bus_parse_message(other); assert(sequencer_inputs_held()==1);
        event_bus_parse_message(push); assert(sequencer_inputs_held()==1);
        event_bus_parse_message(report);
        event_bus_parse_message(push); assert(sequencer_inputs_held()==9);
        status.function_status|=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS;
        event_bus_parse_message(other); assert(sequencer_inputs_held()==9);
        push.data[1]=0;
        event_bus_parse_message(push); assert(sequencer_inputs_held()==1);
        push.data[1]=1;
        event_bus_parse_message(push); assert(sequencer_inputs_held()==1);
        status.function_status&=~(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS);
        event_bus_parse_message(push); assert(sequencer_inputs_held()==9);
        report.data[1]=0; report.data[2]=AMP_OP_STATUS_OFF;
        event_bus_parse_message(report); assert(sequencer_inputs_held()==1);
        other.data[1]=1;
        event_bus_parse_message(other); assert(sequencer_inputs_held()==9);
        other.data[1]=0;
        event_bus_parse_message(other); assert(sequencer_inputs_held()==1);
        event_bus_parse_message(push); assert(sequencer_inputs_held()==1);
        report.data[1]=1; report.data[2]=AMP_OP_STATUS_STDBY;
        event_bus_parse_message(report);
        now+=4u*BUS_DEVICE_STATUS_MESSAGE_INTERVAL;
        /* RX parsing may run before the ping check on the expiry tick. */
        event_bus_parse_message(push); assert(sequencer_inputs_held()==1);
        sequencer_footsw_released();
        now+=50; sequencer_poll(); now+=50; sequencer_poll(); now+=100; sequencer_poll();
        assert(!ptt_outputs && !sequencer_inputs_held());
    }
    settings->amp_ctrl_enabled=0;
    saved_settings.network_address=1; saved_settings.network_device_is_master=1; saved_settings.network_device_count=2;
    saved_runtime.lcd_backlight_value=255; saved_runtime.radio_ptt_output=255;
    application_load_settings(); assert(!setup && runtime_settings.lcd_backlight_value==20 && !runtime_settings.radio_ptt_output);
    /* An unmodified support box reports occupancy only through its normal ping. */
    {
        BUS_MESSAGE support={208,1,0,0,BUS_CMD_PING,5,{DEVICE_ID_MAINBOX,1,BAND_20M,1,0}};
        BUS_MESSAGE other=support;
        other.from_addr=254; other.data[2]=BAND_17M;
        saved_allow_followers=1;
        application_load_settings();
        bus_ping_init(); error_handler_clear_all();
        lock_mask=(1u<<(BAND_20M-1))|(1u<<(BAND_17M-1));
        assert(main_set_new_band(0));
        assert(main_band_change_ok(BAND_20M) && main_set_new_band(BAND_20M));
        status.selected_ant=1;
        unsigned changes=band_changes;
        for(i=0;i<2;++i) {
            event_bus_parse_message(support);
            application_check_protection();
            assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
            assert(main_band_change_ok(BAND_20M) && status.selected_ant==1 && band_changes==changes);
            check(INHIBIT_OK_TO_SEND);
        }
        event_bus_parse_message(other); application_check_protection();
        assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE) && error_handler_get_band_address()==254);
        check(INHIBIT_NOT_OK_TO_SEND);
        bus_ping_clear_device(254); application_check_protection();
        assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE));
        assert(main_set_new_band(0) && !main_band_change_ok(BAND_20M));
        main_report_band_conflict(BAND_20M); application_check_protection();
        assert(error_handler_get_state(ERROR_TYPE_BAND_IN_USE) && error_handler_get_band_address()==208);
        support.data[2]=0; event_bus_parse_message(support); application_check_protection();
        assert(!error_handler_get_state(ERROR_TYPE_BAND_IN_USE) && main_band_change_ok(BAND_20M));
        saved_allow_followers=0; lock_mask=0; application_load_settings();
    }
    /* Legacy Local mode bytes are ignored. Other runtime settings retain
     * their established restart/power-off persistence. */
    for(i=0;i<2;++i) {
        saved_settings.ethernet_local_mode=i;
        saved_txrx_enabled=i;
        saved_sk3w_buttons=i;
        saved_runtime.ethernet_local_mode=!i;
        saved_runtime.lcd_backlight_value=25+i;
        saved_runtime.radio_ptt_output=i; saved_runtime.amplifier_ptt_output=!i;
        saved_runtime.antenna_disabled[0]=1; saved_runtime.antenna_disabled[8]=2;
        application_load_settings(); assert(!setup && main_get_ethernet_local_mode()==0);
        assert(main_get_txrx_enabled()==i);
        assert(main_get_sk3w_buttons()==i);
        runtime_settings.ethernet_local_mode=!i; runtime_settings.lcd_backlight_value=90;
        runtime_settings.radio_ptt_output=!i; runtime_settings.amplifier_ptt_output=i;
        runtime_settings.antenna_disabled[0]=15; runtime_settings.antenna_disabled[8]=15;
        application_load_settings(); /* Restart does not save these session edits first. */
        assert(main_get_ethernet_local_mode()==0 && runtime_settings.lcd_backlight_value==25+i);
        assert(runtime_settings.radio_ptt_output==i && runtime_settings.amplifier_ptt_output==!i);
        assert(runtime_settings.antenna_disabled[0]==1 && runtime_settings.antenna_disabled[8]==2);
        runtime_settings.ethernet_local_mode=!i;
        runtime_settings.lcd_backlight_value=45+i;
        runtime_settings.radio_ptt_output=runtime_settings.amplifier_ptt_output=1;
        runtime_settings.antenna_disabled[0]=3; runtime_settings.antenna_disabled[8]=15;
        main_save_settings(); /* Power-off still saves the other menu settings. */
        assert(saved_runtime.ethernet_local_mode==!i && saved_settings.ethernet_local_mode==i);
        application_load_settings();
        assert(!setup && main_get_ethernet_local_mode()==0 && settings->ethernet_local_mode==i);
        assert(runtime_settings.lcd_backlight_value==45+i && runtime_settings.radio_ptt_output && runtime_settings.amplifier_ptt_output);
        assert(runtime_settings.antenna_disabled[0]==3 && runtime_settings.antenna_disabled[8]==15);
    }
    saved_settings.ethernet_local_mode=255; application_load_settings(); assert(!main_get_ethernet_local_mode());
    saved_settings.ethernet_local_mode=0;
    radio_interface=RADIO_INTERFACE_BCD; saved_runtime.band_change_mode=BAND_CHANGE_MODE_MANUAL;
    application_load_settings(); assert(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    radio_interface=RADIO_INTERFACE_MANUAL; saved_runtime.band_change_mode=BAND_CHANGE_MODE_AUTO;
    application_load_settings(); assert(runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
    saved_settings.network_address=255; application_load_settings(); assert(setup);
    setup=0; saved_settings.network_address=1; config.footswitch.active=255; application_load_settings(); assert(setup);
    setup=0; config.footswitch.active=0; saved_settings.ptt_interlock_input=8;
    application_load_settings(); assert(setup); saved_settings.ptt_interlock_input=0;
    config.footswitch.active=0; setup=0; radio_model=RADIO_MODEL_FT2000;
    application_load_settings(); assert(!setup); /* Retain every existing model identifier. */
    radio_model=RADIO_MODEL_FTDX101; application_load_settings(); assert(!setup);
    radio_model=RADIO_MODEL_ELECRAFT_K3; application_load_settings(); assert(!setup);
    radio_model=RADIO_MODEL_TS590; application_load_settings(); assert(!setup);
    radio_model=RADIO_MODEL_ICOM_TX; application_load_settings(); assert(!setup);
    radio_model=RADIO_MODEL_MAX+1u; application_load_settings(); assert(setup);
    config.ptt_input=(1u<<PTT_INPUT_FOOTSWITCH)|(1u<<PTT_INPUT_COMPUTER_RTS);
    sequencer_load_eeprom(); status.function_status|=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS;
    sequencer_footsw_pressed(); sequencer_computer_rts_activated(); sequencer_remote_ptt(1);
    assert(sequencer_inputs_held()==13);
    sequencer_footsw_released(); sequencer_computer_rts_deactivated(); assert(sequencer_inputs_held()==8);
    message=(BUS_MESSAGE){2,1,0,0,BUS_CMD_SET_PTT_STATUS,2,{0,0}};
    event_bus_parse_message(message); assert(!sequencer_inputs_held()); /* Remote release survives restart's input guard. */
    message.data[1]=1; event_bus_parse_message(message); assert(!sequencer_inputs_held());
    config.ptt_input=0; sequencer_load_eeprom();
    sequencer_footsw_pressed(); sequencer_computer_rts_activated(); assert(!sequencer_inputs_held());
    setup=1; status.function_status=0; status.selected_band=5; status.selected_ant=1;
    i=band_changes; main_set_new_band(6); assert(band_changes==i && status.selected_band==5);
    check(INHIBIT_NOT_OK_TO_SEND);
    config.ptt_input=1; sequencer_load_eeprom();
    message.cmd=BUS_CMD_SET_PTT_STATUS; message.from_addr=8; message.length=2;
    message.data[0]=bus_get_address(); message.data[1]=1;
    event_bus_parse_message(message); assert(!sequencer_inputs_held() && !ptt_outputs);
    bus_ready=1; error_handler_clear_all(); bus_ready=0;
    error_handler_set(ERROR_TYPE_BUS_SYNC,1,0);
    for(i=0;i<5;++i) {
        assert(!error_handler_clear_latched()); assert(!error_handler_clear_all());
        error_handler_clear(ERROR_TYPE_BUS_SYNC); error_handler_set(ERROR_TYPE_BUS_SYNC,0,0);
        assert(error_handler_get_state(ERROR_TYPE_BUS_SYNC) && error_handler_is_ptt_locked());
    }
    error_handler_set(ERROR_TYPE_ROTATOR_ERROR,1,0);
    assert(error_handler_clear_latched()==1 && error_handler_get_state(ERROR_TYPE_BUS_SYNC));
    bus_ready=1; assert(error_handler_clear_latched()==1 && !error_handler_get_state(ERROR_TYPE_BUS_SYNC));
    bus_ready=0; error_handler_set(ERROR_TYPE_BUS_SYNC,1,0);
    assert(error_handler_is_ptt_locked()); bus_ready=1; error_handler_clear(ERROR_TYPE_BUS_SYNC);
    assert(!error_handler_get_state(ERROR_TYPE_BUS_SYNC));
    puts("Application/PTT integration: antenna and band guards, legacy amplifier status, ACK settling, reflected-power lock, held-input suppression, setup lockout, peer conflicts and active bus-loss acknowledgement passed");
    return 0;
}
