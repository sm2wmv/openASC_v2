#include "front_panel/antenna_ctrl.h"
#include "front_panel/amplifier_presets.h"
#include "front_panel/output_routes.h"
#include "front_panel/event_handler.h"
#include "front_panel/sub_menu.h"
#include "front_panel/eeprom.h"
#include "front_panel/display_handler.h"
#include "front_panel/led_control.h"
#include "front_panel/powermeter.h"
#include "front_panel/rotator_commands.h"
#include "front_panel/remote_control.h"
#include "front_panel/remote_stream.h"
#include "remote_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
unsigned int main_flags;
struct_runtime_settings runtime_settings;
static struct_antenna fixture_ant;
static struct_band fixture_band;
static struct_rx_antennas fixture_rx;
static struct_sub_menu_array fixture_sub;
static BUS_MESSAGE sent[400];
static unsigned sent_count,errors,critical_updates,ptt_updates,status_updates;
static uint8_t transmitting,bus_space=1,internal_full,connected=1,radio_offline;
static uint8_t bus_pending,internal_pending;
static uint8_t remote_status[7],setup,band_rejected;
static uint8_t rejected_band;
static uint32_t now;
static uint8_t amp_configured;
static struct_setting amp_settings;
unsigned char eeprom_get_segment_tune(unsigned char band) { return amp_configured && band==BAND_15M ? 7 : 0; }
struct_setting *main_get_settings_ptr(void) { return &amp_settings; }
unsigned char event_amplifier_status_fresh(void) { return 1; }
unsigned char bus_tx_idle(void) { return !bus_pending; }
uint32_t event_queue_time(void) { return now; }
unsigned char bus_check_critical_cmd_state(void) { return bus_pending; }
unsigned char internal_comm_check_critical_cmd_state(void) { return internal_pending; }
static uint8_t rx_leds[4],radio_band=1,radio_portion=BAND_LOW,radio_interface=RADIO_INTERFACE_MANUAL;
void main_update_critical_list(void) { ++critical_updates; status.curr_critical_cmd_state=output_routes_critical_busy(); }
void main_update_ptt_status(void) { ++ptt_updates; }
void main_update_status_field(void) { ++status_updates; }
void main_set_inhibit_state(enum enum_inhibit_state state) { runtime_settings.inhibit_state=state; }
enum enum_inhibit_state main_get_inhibit_state(void) { return runtime_settings.inhibit_state; }
unsigned char main_band_change_ok(unsigned char band) { return band<=BAND_MAX && (!band || !band_rejected); }
static unsigned char change_band(unsigned char band,unsigned char restore_mode) {
    if(band>BAND_MAX || transmitting || setup || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS))) return 0;
    if(!band && restore_mode) {
      band_ctrl_clear_segment_override();
      main_set_band_change_mode(main_get_default_band_change_mode());
    }
    status.new_band=band;
    if(band==status.selected_band) return 1;
    status.current_band_portion=BAND_LOW;
    band_ctrl_change_band(band);
    return status.selected_band==band;
}
unsigned char main_set_new_band(unsigned char band) { return change_band(band,1); }
unsigned char main_release_band(void) { return change_band(BAND_UNDEFINED,0); }
void main_report_band_conflict(unsigned char band) { rejected_band=band; }
void main_set_band_change_mode(unsigned char mode) {
    if(mode==BAND_CHANGE_MODE_MANUAL) band_ctrl_reset_radio_tracking();
    runtime_settings.band_change_mode=mode;
}
unsigned char main_get_default_band_change_mode(void) {
    return radio_interface==RADIO_INTERFACE_MANUAL ? BAND_CHANGE_MODE_MANUAL : BAND_CHANGE_MODE_AUTO;
}
unsigned char main_get_amp_func_flags(void) { return amp_configured ? 1u<<AMP_AUTO_BAND_CTRL_ENABLED : 0; }
unsigned char main_get_amp_ctrl_enabled(void) { return amp_configured; }
unsigned char main_get_amp_sub_addr(void) { return 0; }
unsigned char main_get_amp_addr(void) { return amp_configured ? 13 : 0; }
uint8_t main_get_ptt_interlock_input(void) { return 1; }
static uint8_t txrx_enabled=1;
static uint8_t sk3w_buttons;
uint8_t main_get_sk3w_buttons(void) { return sk3w_buttons; }
uint8_t main_get_txrx_enabled(void) { return txrx_enabled; }
void set_knob_function(unsigned char function) { status.knob_function=function; }
void set_tx_ant_leds(void) {}
void send_ping(void) {}
void clear_screensaver_timer(void) {}
unsigned char computer_interface_is_active(void) { return setup; }
void event_process_task(unsigned char task) { (void)task; }
unsigned char ext_key_get_assignment(unsigned char key) { (void)key; return 0; }
void forceHardReset(void) { assert(0); }
unsigned char led_get_ptt_status(void) { return 0; }
unsigned int led_get_status(void) { return 0; }
unsigned char led_status_changed(void) { return 0; }
void led_status_clear(void) {}
void event_reset_rotators(void) {}
void display_handler_repaint(void) {}
void display_handler_new_view_powermeter(void) {}
void display_handler_new_view(unsigned int view) { (void)view; }
void error_handler_set(unsigned char type,unsigned char active,unsigned int data) { (void)type;(void)active;(void)data; ++errors; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char sequencer_inputs_held(void) { return 0; }
unsigned char radio_interface_get_interface(void) { return radio_interface; }
unsigned char radio_get_band_portion(void) { return radio_portion; }
unsigned char radio_get_current_band(void) { return radio_band; }
unsigned char radio_is_offline(void) { return radio_offline; }
unsigned char ethernet_is_active(void) { return 0; }
void ethernet_send_data(unsigned char s,unsigned char c,unsigned char n,unsigned char *p) {
    (void)s;
    if(c==REMOTE_COMMAND_STATUS) { assert(n==sizeof remote_status); memcpy(remote_status,p,n); }
}
void led_set_txrx(enum enum_led_state s) { (void)s; }
void led_set_ptt(enum enum_led_ptt_state s) { (void)s; }
void led_set_band_none(void) {}
void led_set_band(unsigned char b) { assert(b<=BAND_MAX); }
void led_set_tx_ant(unsigned char i,enum enum_led_state s) { assert(i>=1 && i<=4); (void)s; }
void led_set_rx_ant(unsigned char i,enum enum_led_state s) { assert(i>=1 && i<=4); rx_leds[i-1]=s; }
void led_set_rotate(enum enum_led_state s) { (void)s; }
void led_set_submenu(enum enum_led_state s) { (void)s; }
void led_set_rxant(enum enum_led_state s) { (void)s; }
void eeprom_get_band_data(unsigned char b,struct_band *p) { assert(b>=1 && b<=BAND_MAX); *p=fixture_band; }
unsigned int eeprom_get_meter_scale(unsigned char b) { return b==1 ? 3000 : b==2 ? 10000 : 0; }
void eeprom_get_antenna_data(struct_antenna *p,unsigned char b) { assert(b>=1 && b<=BAND_MAX); *p=fixture_ant; }
void eeprom_get_rx_antenna_data(struct_rx_antennas *p) { *p=fixture_rx; }
void eeprom_get_ant_sub_menu_array_structure(unsigned char b,unsigned char i,struct_sub_menu_array *p)
{ assert(b>=1 && b<=BAND_MAX && i<4); *p=fixture_sub; }
void eeprom_get_ant_sub_menu_stack_structure(unsigned char b,unsigned char i,struct_sub_menu_stack *p)
{ assert(b>=1 && b<=BAND_MAX && i<4); memset(p,0,sizeof *p); }
unsigned char bus_get_address(void) { return 1; }
unsigned char bus_allowed_to_send(void) { return connected; }
unsigned char bus_tx_available(void) { return bus_space; }
unsigned char internal_comm_is_tx_queue_full(void) { return internal_full; }
static void record(uint8_t address,uint8_t command,uint8_t length,const uint8_t *p)
{
    BUS_MESSAGE *m=sent+sent_count++;
    assert(sent_count<400 && length<=15);
    assert(!transmitting || command==0x1a || command==0x24 || command==0x1e || command==0x1d);
    memset(m,0,sizeof *m); m->to_addr=address; m->cmd=command; m->length=length;
    if(length) memcpy(m->data,p,length);
}
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t command,uint8_t length,const uint8_t *p)
{ assert(bus_space && connected && from==1 && flags==1); record(to,command,length,p); return WMV_OK; }
unsigned char internal_comm_add_tx_message(unsigned char command,unsigned char n,char *p)
{ assert(!internal_full); record(0,command,n,(uint8_t*)p); return 1; }
static void drain(void)
{
    unsigned n=0;
    while(output_routes_busy() && ++n<200) { unsigned before=sent_count; now+=10; output_routes_poll(); assert(sent_count-before<=1); }
    assert(n<200);
}
static void clear(void) { uint8_t i; for(i=0;i<ROUTE_COUNT;++i) output_route_clear(i); drain(); sent_count=0; }
static void full_route_storage(void)
{
    uint8_t group;
    const uint8_t band[]={1,255,0,2,255,82,3,255,83,4,255,84,5,255,254};
    clear();
    /* Fill every slot, including both neighbors of the band group. */
    for(group=0;group<ROUTE_COUNT;++group) {
        uint8_t route[]={1,2,255,10+group,3,255,100+group,4,255,220+group};
        if(group==ROUTE_BAND) assert(output_route_set(group,band,sizeof band));
        else assert(output_route_set(group,route,sizeof route));
    }
    drain();
    /* Oversize inputs must be rejected before the packed length can wrap. */
    assert(!output_route_set(ROUTE_BAND,(uint8_t[]){1,2,3,4,5,6,7,8,9,10,11,12,13,14,255,254},16));
    assert(!output_route_set(ROUTE_SUBMENU4,(uint8_t[]){1,2,3,4,5,6,7,8,9,255,254},11));
    assert(output_routes_critical_busy());
    for(group=0;group<ROUTE_COUNT;++group) output_route_clear(group);
    sent_count=0; bus_space=0;
    output_routes_poll();
    assert(!sent_count && output_routes_critical_busy());
    /* Desired routes are empty. All applied addresses must remain intact
     * until their individual release commands can actually be queued. */
    for(group=0;group<ROUTE_COUNT;++group) {
        if(group==ROUTE_BAND) {
            unsigned i;
            for(i=2;i<sizeof band;i+=3) assert(output_route_uses(group,band[i]));
        } else {
            assert(output_route_uses(group,10+group) && output_route_uses(group,100+group));
            assert(output_route_uses(group,220+group) && !output_route_uses(group,254));
        }
    }
    bus_space=1; drain();
    /* Nine ordinary groups with three addresses each, five band destinations and
     * six additional mode-off commands for TX and RX combinations. */
    assert(sent_count==9*3+5+6);
    clear();
}
static void remote_command(uint8_t command,uint8_t value)
{
    remote_stream stream={0};
    const uint8_t frame[]={0xfe,0xfe,command,1,value,0xfd};
    unsigned i,complete=0;
    for(i=0;i<sizeof frame;++i) if(remote_stream_byte(&stream,frame[i],now)) {
        ++complete;
        remote_control_parse_command(stream.command,stream.length,(char*)stream.data);
    }
    assert(complete==1);
}
static void remote_band_selection(void)
{
    unsigned i,n;
    const uint8_t interfaces[]={RADIO_INTERFACE_BCD,RADIO_INTERFACE_CAT_POLL};
    for(i=0;i<sizeof interfaces;++i) {
        clear(); status.function_status=0; status.selected_band=0;
        radio_interface=interfaces[i]; radio_band=1; radio_portion=BAND_UNDEFINED; radio_offline=0;
        runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,2); drain();
        assert(status.selected_band==2 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
        assert(status.current_band_portion==BAND_LOW && output_route_uses(ROUTE_BAND,3));
        assert(remote_status[3]==2 && remote_status[4]==BAND_CHANGE_MODE_MANUAL);
        n=sent_count; band_ctrl_sync_radio(); drain();
        assert(status.selected_band==2 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL && sent_count==n);
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,2); drain(); assert(sent_count==n);
        /* An existing off indication is not a new radio power-off event. */
        radio_offline=1; radio_band=0;
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,3); drain();
        n=sent_count; band_ctrl_sync_radio(); drain();
        assert(status.selected_band==3 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL && sent_count==n);
        /* Once the radio returns, its next shutdown releases ownership, but
         * only after every TX output has dropped. */
        radio_offline=0; radio_band=1; band_ctrl_sync_radio(); drain(); assert(status.selected_band==3);
        radio_offline=1; radio_band=0; transmitting=1;
        band_ctrl_sync_radio(); output_routes_poll(); assert(status.selected_band==3 && sent_count==n);
        transmitting=0; band_ctrl_sync_radio(); drain();
        assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
        radio_offline=0; radio_band=1; radio_portion=BAND_LOW; band_ctrl_sync_radio(); drain();
        assert(status.selected_band==1);
        transmitting=1; n=sent_count; remote_command(REMOTE_COMMAND_SET_NEW_BAND,2); output_routes_poll();
        assert(status.selected_band==1 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO && sent_count==n);
        transmitting=0; band_rejected=1; remote_command(REMOTE_COMMAND_SET_NEW_BAND,2); drain();
        assert(status.selected_band==1 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO && sent_count==n);
        band_rejected=0;
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,BAND_60M); drain();
        assert(status.selected_band==BAND_60M && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,BAND_6M); drain();
        assert(status.selected_band==BAND_6M && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
        /* Physical knob uses the local entry point, with no remote mode override.
         * Rejecting 60 m used to select None, restore Auto, then follow BCD 40 m. */
        radio_band=BAND_40M; band_rejected=1; rejected_band=0;
        assert(!main_set_new_band(BAND_60M)); drain();
        assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
        assert(rejected_band==BAND_60M);
        band_rejected=0; band_ctrl_sync_radio(); drain();
        assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
        assert(main_set_new_band(BAND_60M)); drain(); band_ctrl_sync_radio();
        assert(status.selected_band==BAND_60M && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
        radio_band=1;
        remote_command(REMOTE_COMMAND_SET_BAND_MODE,BAND_CHANGE_MODE_AUTO); band_ctrl_sync_radio(); drain();
        assert(status.selected_band==1 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,2); drain();
        remote_command(REMOTE_COMMAND_SET_NEW_BAND,0); drain();
        assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
        band_rejected=1; rejected_band=0; band_ctrl_sync_radio();
        assert(rejected_band==1 && !status.selected_band); /* Rejected even from None. */
        radio_band=0; band_ctrl_sync_radio(); assert(!rejected_band);
        band_rejected=0;
    }
}

static uint16_t cat_frequency;
static uint8_t cat_enabled,power_band;
static unsigned segment_popups;
void cat_power_band_changed(uint8_t b) { power_band=b; }
void frequency_display_segment(void) { ++segment_popups; }
void frequency_display_clear(void) {}
unsigned char radio_get_cat_enabled(void) { return cat_enabled; }
unsigned int radio_get_cat_frequency(void) { return cat_frequency; }
unsigned char radio_freq_to_band(unsigned int f) {
    unsigned char b;
    for(b=1;b<=BAND_MAX;++b) if(f && f>=band_ctrl_low_limit(b) && f<=band_ctrl_high_limit(b)) return b;
    return 0;
}

int main(void)
{
    uint8_t route[]={1,255,2,2,255,3,3,255,0,4,255,4,5,255,5};
    unsigned i,n;
    /* A slow local clear must not be overtaken by activation on the WMV bus,
     * nor a slow WMV clear by local activation. Retain the newest request. */
    output_route_set(ROUTE_ANT,(uint8_t[]){1,255,0},3); drain();
    output_route_set(ROUTE_BAND,(uint8_t[]){2,255,2},3); drain(); sent_count=0;
    output_route_set(ROUTE_ANT,(uint8_t[]){3,255,3},3);
    output_route_set(ROUTE_BAND,(uint8_t[]){4,255,0},3);
    bus_pending=internal_pending=1;
    for(i=0;i<5;++i) output_routes_poll();
    assert(sent_count==2 && sent[0].cmd==0x22 && sent[1].cmd==0x17 && sent[1].length==1 && sent[1].data[0]==2);
    internal_pending=0; now+=1000; output_routes_poll(); assert(sent_count==2);
    bus_pending=0; now=UINT32_MAX-2u; output_routes_poll(); assert(sent_count==2);
    output_route_set(ROUTE_ANT,(uint8_t[]){5,255,4},3);
    now+=4; output_routes_poll(); assert(sent_count==2); /* Five ms after ACKs, across clock wrap. */
    ++now; output_routes_poll(); assert(sent_count==3 && sent[2].to_addr==4 && sent[2].data[0]==5);
    drain(); assert(sent_count==4 && sent[3].to_addr==0);
    clear();
    assert(output_route_set(ROUTE_BAND,route,15)); assert(output_routes_busy() && critical_updates);
    bus_space=0; output_routes_poll(); assert(!sent_count);
    bus_space=1; connected=0; output_routes_poll(); assert(!sent_count);
    connected=1; output_routes_poll(); assert(sent_count==1 && sent[0].to_addr==2);
    output_routes_poll(); assert(sent_count==2 && sent[1].to_addr==3);
    internal_full=1; output_routes_poll(); assert(sent_count==2); internal_full=0;
    drain(); assert(sent_count==5);
    for(i=0;i<5;++i) assert(sent[i].length==1 && sent[i].data[0]==i+1 && sent[i].cmd==0x18);
    assert(output_route_uses(ROUTE_BAND,5));
    n=sent_count; assert(output_route_set(ROUTE_BAND,route,15)); drain(); assert(sent_count==n); /* No unnecessary relay cycle. */
    assert(!output_route_set(ROUTE_BAND,(uint8_t[]){1,255},2)); assert(errors==1 && sent_count==n);
    output_route_clear(ROUTE_BAND); drain(); assert(sent_count==10);
    for(i=5;i<10;++i) assert(sent[i].cmd==0x17 && sent[i].length==1);
    clear();
    /* A new segment can arrive while a release is waiting for its ACK. Keep
     * the shared relays and never apply the superseded segment's new output. */
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){2,3,4,255,5},5)); drain(); sent_count=0;
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){2,3,5,255,5},5));
    bus_space=0; output_routes_poll(); assert(!sent_count); bus_space=1; bus_pending=1;
    output_routes_poll(); assert(sent_count==1 && sent[0].cmd==0x17 && sent[0].length==1 && sent[0].data[0]==4);
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){2,3,6,255,5},5));
    for(i=0;i<20;++i) { ++now; output_routes_poll(); } assert(sent_count==1);
    bus_pending=0; drain();
    assert(sent_count==2 && sent[1].cmd==0x18 && sent[1].length==1 && sent[1].data[0]==6);
    assert(output_route_set(ROUTE_BAND,(uint8_t[]){6,3,2,255,5},5)); drain(); assert(sent_count==2);
    clear();
    assert(output_route_set(ROUTE_ANT,(uint8_t[]){1,255,2},3)); output_routes_poll();
    assert(sent_count==1 && output_route_uses(ROUTE_ANT,2));
    /* Coalesce a change while the first activation is in flight, then replace it again. */
    output_route_set(ROUTE_ANT,(uint8_t[]){2,255,3},3);
    output_route_set(ROUTE_ANT,(uint8_t[]){3,255,4},3); drain();
    assert(sent_count==3 && sent[1].cmd==0x22 && sent[1].to_addr==2 && sent[2].to_addr==4);
    clear();
    output_route_set(ROUTE_TX_COMB,(uint8_t[]){1,255,2},3);
    output_route_set(ROUTE_RX_COMB,(uint8_t[]){2,255,2},3); drain();
    assert(sent_count==6 && sent[0].cmd==0x12 && sent[1].cmd==0x25 && sent[2].cmd==0x10 && sent[3].cmd==0x14 && sent[4].cmd==0x25 && sent[5].cmd==0x10);
    assert(sent[1].length==2 && sent[1].data[0]==1 && !sent[1].data[1]);
    output_route_clear(ROUTE_TX_COMB); drain(); assert(sent_count==7 && sent[6].cmd==0x32);
    output_route_clear(ROUTE_RX_COMB); drain(); assert(sent_count==9 && sent[7].cmd==0x33 && sent[8].cmd==0x11);
    clear();
    assert(!output_route_set(ROUTE_TX_COMB,(uint8_t[]){1,255,0},3)); /* Unsupported local TX/RX must inhibit. */
    assert(output_routes_busy()); output_route_clear(ROUTE_TX_COMB); drain();
    full_route_storage();
    /* Copy tests exercise the production setters that formerly copied &pointer. */
    memset(&fixture_ant,0,sizeof fixture_ant); fixture_ant.antenna_comb_allowed=0xffff;
    for(i=0;i<4;++i) { fixture_ant.antenna_flag[i]=(1u<<ANTENNA_EXIST_FLAG); fixture_ant.antenna_output_length[i]=3;
        memcpy(fixture_ant.antenna_comb_output_str[i],(uint8_t[]){(uint8_t)(i+1),255,2},3); }
    fixture_ant.sub_menu_type[0]=SUBMENU_VERT_ARRAY; fixture_sub.direction_count=1;
    fixture_sub.output_str_dir_length[0]=3; memcpy(fixture_sub.output_str_dir[0],(uint8_t[]){5,255,4},3);
    fixture_band.segment_count=2;
    fixture_band.segments[1].length=15; memcpy(fixture_band.segments[1].outputs,route,15);
    fixture_band.segments[0].length=3; memcpy(fixture_band.segments[0].outputs,(uint8_t[]){6,255,3},3);
    fixture_rx.name_length[11]=6; memcpy(fixture_rx.name[11],"LastRX",6);
    fixture_rx.output_length[11]=3; memcpy(fixture_rx.output_str[11],(uint8_t[]){7,255,0},3);
    antenna_ctrl_set_antenna_data(&fixture_ant); antenna_ctrl_set_rx_antenna_data(&fixture_rx);
    assert(!memcmp(antenna_ctrl_get_antenna_ptr(),&fixture_ant,sizeof fixture_ant));
    assert(antenna_ctrl_get_rx_antenna_count()==1 && antenna_ctrl_next_rx(0,1)==12 && antenna_ctrl_next_rx(12,0)==12);
    for(i=4;i<256;++i) { assert(!antenna_ctrl_get_flags((uint8_t)i)); assert(!antenna_ctrl_get_direction((uint8_t)i)); }
    for(i=1;i<16;++i) assert(antenna_ctrl_get_comb_value((uint8_t)i)<15);
    assert(antenna_ctrl_get_comb_value(0)==15);
    status.current_band_portion=BAND_LOW; status.function_status=1u<<FUNC_STATUS_MENU_ACTIVE;
    powermeter_init(100,50); powermeter_update_values(1000,200,300,1);
    band_ctrl_change_band(1); drain();
    assert(!powermeter_get_fwd_power() && !powermeter_get_ref_power() && !powermeter_get_vswr());
    assert(!powermeter_bar_percent(1000,0) && powermeter_get_text_update_rate()==100);
    powermeter_update_values(1500,100,120,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==50); /* Band 1's scale, not the pickup's 1000 W. */
    band_ctrl_load_band(2); assert(!powermeter_get_bar_percent(0));
    powermeter_update_values(1500,100,120,PICKUP_TYPE_1000W);
    assert(powermeter_get_bar_percent(0)==15);
    band_ctrl_load_band(1);
    assert(status.selected_band==1 && status.selected_ant==1 && (status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE)));
    assert(antenna_ctrl_check_address_in_use(4) && band_ctrl_check_address_in_use(3));
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO; radio_interface=RADIO_INTERFACE_CAT_MON;
    radio_portion=BAND_HIGH; band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==BAND_HIGH && output_route_uses(ROUTE_BAND,5));
    transmitting=1; radio_portion=BAND_LOW; band_ctrl_sync_radio(); assert(status.current_band_portion==BAND_HIGH);
    transmitting=0; band_ctrl_sync_radio(); drain(); assert(status.current_band_portion==BAND_LOW);
    radio_interface=RADIO_INTERFACE_BCD; radio_portion=BAND_HIGH; band_ctrl_sync_radio(); assert(status.current_band_portion==BAND_LOW);
    /* A lost CAT band uses the normal route release. Even if observation has
     * changed during TX, no clear can reach either link until TX releases. */
    radio_interface=RADIO_INTERFACE_CAT_POLL; radio_band=BAND_UNDEFINED; transmitting=1; n=sent_count;
    band_ctrl_sync_radio(); output_routes_poll();
    assert(status.selected_band==1 && status.selected_ant==1 && sent_count==n);
    transmitting=0; band_ctrl_sync_radio(); drain();
    assert(!status.selected_band && !status.selected_ant && !status.selected_rx_antenna);
    assert(!output_route_uses(ROUTE_BAND,3) && !antenna_ctrl_check_address_in_use(4));
    assert(status.function_status&(1u<<FUNC_STATUS_MENU_ACTIVE));
    radio_band=1; radio_portion=BAND_LOW; band_ctrl_sync_radio(); drain();
    assert(status.selected_band==1 && status.selected_ant==1 && output_route_uses(ROUTE_BAND,3));
    /* A manual override ignores a live radio's band, but not a confirmed
     * radio-off indication. Releasing it must still wait for every PTT tail. */
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL; radio_band=2; n=sent_count;
    band_ctrl_sync_radio(); output_routes_poll(); assert(status.selected_band==1 && sent_count==n);
    radio_offline=1; radio_band=0; transmitting=1;
    band_ctrl_sync_radio(); output_routes_poll(); assert(status.selected_band==1 && sent_count==n);
    transmitting=0; band_ctrl_sync_radio(); drain();
    assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    assert(!output_route_uses(ROUTE_BAND,3) && !antenna_ctrl_check_address_in_use(4));
    radio_offline=0; radio_band=1; band_ctrl_sync_radio(); drain();
    assert(status.selected_band==1 && status.selected_ant==1);
    {
        struct_band *live=band_ctrl_get_band_ptr();
        uint8_t low_length=live->segments[0].length,high_length=live->segments[1].length;
        unsigned before;
        live->segments[0].length=live->segments[1].length=0;
        band_ctrl_change_band_portion(BAND_LOW); drain();
        radio_interface=RADIO_INTERFACE_CAT_MON; radio_portion=BAND_UNDEFINED;
        n=sent_count; before=ptt_updates; band_ctrl_sync_radio();
        assert(status.current_band_portion==BAND_UNDEFINED && sent_count==n && ptt_updates==before+1);
        radio_portion=BAND_LOW; before=ptt_updates; band_ctrl_sync_radio();
        assert(status.current_band_portion==BAND_LOW && sent_count==n && ptt_updates==before+1);
        /* Even a valid low/high transition must refresh policy without cycling identical routes. */
        radio_portion=BAND_HIGH; before=ptt_updates; band_ctrl_sync_radio();
        assert(status.current_band_portion==BAND_HIGH && sent_count==n && ptt_updates==before+1);
        live->segments[0].length=low_length; live->segments[1].length=high_length;
        radio_portion=BAND_LOW; band_ctrl_sync_radio(); drain();
    }
    /* No TX selection while outputs still active, even if a fault changed the inhibit reason. */
    transmitting=1; runtime_settings.inhibit_state=INHIBIT_NOT_OK_TO_SEND; n=sent_count;
    event_tx_button2_pressed(); band_ctrl_change_band(2);
    output_routes_poll(); assert(sent_count==n && status.selected_band==1 && status.selected_ant==1);
    event_set_rx_antenna(12); assert(!output_routes_critical_busy()); drain();
    assert(sent_count==n+1 && sent[n].cmd==0x1a && status.selected_rx_antenna==12);
    n=sent_count; event_set_rx_antenna(0); assert(!output_routes_critical_busy());
    {
        uint32_t started=now; drain();
        assert(now-started<CRITICAL_CMD_CHANGE_TAIL_TIME && sent_count==n+1 && sent[n].cmd==0x24);
    }
    transmitting=0;
    /* A suspended rotator chooser must not consume normal TX buttons after
     * the operator gives the knob to RX antenna selection. */
    status.function_status|=(1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_SELECT_ANT_ROTATE);
    status.knob_function=KNOB_FUNCTION_RX_ANT;
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==3);
    status.function_status&=~((1u<<FUNC_STATUS_ROTATE)|(1u<<FUNC_STATUS_SELECT_ANT_ROTATE));
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==1);
    event_set_rx_antenna(12); drain(); assert(status.selected_rx_antenna==12);
    event_set_rx_antenna(1); assert(status.selected_rx_antenna==12); /* A hole is not an antenna. */
    status.knob_function=KNOB_FUNCTION_RX_ANT;
    event_set_rx_antenna(0); drain(); assert(!(status.function_status&(1u<<FUNC_STATUS_RXANT)));
    assert(status.knob_function==KNOB_FUNCTION_AUTO); /* RX NONE also releases direct/keypad knob focus. */
    status.knob_function=KNOB_FUNCTION_SET_HEADING; event_set_rx_antenna(12); event_set_rx_antenna(0); drain();
    assert(status.knob_function==KNOB_FUNCTION_SET_HEADING); /* Preserve an unrelated editor. */
    {
        const uint8_t focus[]={KNOB_FUNCTION_AUTO,KNOB_FUNCTION_SET_HEADING,KNOB_FUNCTION_SET_SUBMENU,KNOB_FUNCTION_RX_ANT};
        for(i=0;i<sizeof focus;++i) {
            status.knob_function=focus[i];
            event_set_rx_antenna(12); drain(); /* The same selection path used by keypad and Ethernet commands. */
            n=sent_count; transmitting=1;
            event_rxant_button_pressed();
            assert(!status.selected_rx_antenna && !(status.function_status&(1u<<FUNC_STATUS_RXANT)));
            assert(status.last_rx_antenna==12 && !output_routes_critical_busy());
            assert(status.knob_function==(focus[i]==KNOB_FUNCTION_RX_ANT ? KNOB_FUNCTION_AUTO : focus[i]));
            drain(); assert(sent_count==n+1 && sent[n].cmd==0x24);
            event_rxant_button_pressed(); drain(); /* The next press restores the last selected antenna. */
            assert(status.selected_rx_antenna==12 && status.knob_function==KNOB_FUNCTION_RX_ANT);
            event_rxant_button_pressed(); drain(); assert(!status.selected_rx_antenna);
            transmitting=0;
        }
    }
    /* Availability edits release active TX and separate RX combinations,
     * including SK3W mode; re-enabling never silently selects an antenna. */
    for(i=0;i<2;++i) {
        sk3w_buttons=i; band_ctrl_change_band(1); drain();
        event_remote_antenna_button(1,0); drain(); assert(status.selected_ant==3);
        n=sent_count; event_set_antenna_disabled(1); drain();
        assert(status.selected_ant==2 && sent_count>n && runtime_settings.antenna_disabled[0]==1);
        event_remote_antenna_button(0,0); drain(); assert(status.selected_ant==2);
        n=sent_count; event_set_antenna_disabled(0); drain(); assert(status.selected_ant==2 && sent_count==n);
        event_txrx_mode_pressed(); drain(); event_remote_antenna_button(0,1); drain(); assert(status.selected_ant==0x32);
        event_set_antenna_disabled(2); drain(); assert(status.selected_ant==0x10);
        transmitting=1; event_set_antenna_disabled(15); assert(status.selected_ant==0x10 && runtime_settings.antenna_disabled[0]==2);
        transmitting=0; event_set_antenna_disabled(15); drain(); assert(!status.selected_ant);
        event_set_antenna_disabled(0);
    }
    sk3w_buttons=0; band_ctrl_change_band(1); drain(); event_remote_antenna_button(1,0); drain();
    {
        struct_antenna *a=antenna_ctrl_get_antenna_ptr(); uint16_t allowed=a->antenna_comb_allowed;
        a->antenna_comb_allowed&=~(1u<<antenna_ctrl_get_comb_value(2));
        event_set_antenna_disabled(1); drain(); assert(!status.selected_ant); /* No unsafe fallback. */
        a->antenna_comb_allowed=allowed; event_set_antenna_disabled(0);
    }
    band_ctrl_change_band(1); drain();
    /* SK3W rolling two-press selection, through the real relay route path. */
    sk3w_buttons=1;
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==3);
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==2);
    event_tx_button1_pressed(); drain(); assert(status.selected_ant==3);
    n=sent_count; event_tx_button2_pressed(); drain(); assert(status.selected_ant==3 && sent_count==n);
    event_tx_button3_pressed(); drain(); assert(status.selected_ant==6); /* Last press, not lowest bit. */
    event_tx_button4_pressed(); drain(); assert(status.selected_ant==12);
    event_tx_button4_pressed(); drain(); assert(status.selected_ant==8);
    runtime_settings.antenna_disabled[0]|=2;
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==8);
    runtime_settings.antenna_disabled[0]&=~2u;
    transmitting=1; event_tx_button3_pressed(); drain(); assert(status.selected_ant==8);
    transmitting=0; event_tx_button1_pressed(); drain(); assert(status.selected_ant==9);
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==3);
    event_tx_button2_pressed(); drain(); assert(status.selected_ant==2);
    event_txrx_mode_pressed(); drain(); assert(status.selected_ant==0x22);
    event_rx_button1_pressed(); drain(); assert(status.selected_ant==0x32);
    event_rx_button1_pressed(); drain(); assert(status.selected_ant==0x12);
    event_tx_button3_pressed(); drain(); assert(status.selected_ant==0x16);
    event_rx_button4_pressed(); drain(); assert(status.selected_ant==0x96);
    event_txrx_mode_pressed(); drain();
    {
        struct_antenna *a=antenna_ctrl_get_antenna_ptr();
        uint16_t allowed=a->antenna_comb_allowed;
        a->antenna_comb_allowed&=~(1u<<antenna_ctrl_get_comb_value(12));
        event_tx_button4_pressed(); drain(); assert(status.selected_ant==8); /* Disallowed pair: clicked single. */
        a->antenna_comb_allowed&=~(1u<<antenna_ctrl_get_comb_value(1));
        a->antenna_comb_allowed&=~(1u<<antenna_ctrl_get_comb_value(9));
        event_tx_button1_pressed(); drain(); assert(status.selected_ant==8); /* Both forbidden: preserve history. */
        a->antenna_comb_allowed=allowed;
        event_tx_button2_pressed(); drain(); assert(status.selected_ant==10);
    }
    band_ctrl_change_band(1); drain(); assert(status.selected_ant==1 && !status.txrx_mode);
    event_tx_button3_pressed(); drain(); assert(status.selected_ant==5); /* Old band's history cleared. */
    band_ctrl_change_band(1); drain(); assert(status.selected_ant==1);
    sk3w_buttons=0;
    /* Native remote antenna selection is independent of the physical editor. */
    status.function_status|=1u<<FUNC_STATUS_SUBMENU; status.knob_function=KNOB_FUNCTION_SET_SUBMENU;
    event_remote_antenna_button(1,0); drain(); assert(status.selected_ant==3);
    assert(status.knob_function==KNOB_FUNCTION_SET_SUBMENU && (status.function_status&(1u<<FUNC_STATUS_SUBMENU)));
    transmitting=1; event_remote_antenna_button(1,0); drain(); assert(status.selected_ant==3); transmitting=0;
    event_remote_antenna_button(1,0); drain(); assert(status.selected_ant==1);
    status.function_status&=~(1u<<FUNC_STATUS_SUBMENU); status.knob_function=KNOB_FUNCTION_AUTO;
    txrx_enabled=0; n=sent_count;
    event_txrx_mode_pressed(); drain(); assert(!status.txrx_mode && status.selected_ant==1 && sent_count==n);
    /* A disabled TX/RX policy does not disable the independent receive antennas. */
    event_set_rx_antenna(12); drain(); assert(status.selected_rx_antenna==12);
    event_rxant_button_pressed(); drain(); assert(!status.selected_rx_antenna);
    txrx_enabled=1;
    event_txrx_mode_pressed(); drain(); assert(status.txrx_mode && status.selected_ant==0x11);
    event_rx_button1_pressed(); drain(); assert(status.selected_ant==1); /* Zero RX mask never indexes route 15. */
    event_tx_button1_pressed(); drain(); assert(status.selected_ant==0); /* Zero TX mask clears old output. */
    txrx_enabled=0; event_txrx_mode_pressed(); drain(); assert(!status.txrx_mode);
    txrx_enabled=1;
    band_ctrl_change_band_portion(BAND_HIGH); drain();
    n=sent_count; band_ctrl_change_band(0); drain(); assert(sent_count>n && status.selected_band==0);
    assert(!antenna_ctrl_check_address_in_use(4) && !band_ctrl_check_address_in_use(3));
    fixture_ant.antenna_flag[0]|=1u<<ANTENNA_ROTATOR_FLAG;
    fixture_ant.rotator_addr[0]=8; fixture_ant.rotator_sub_addr[0]=2;
    fixture_ant.rotator_min_heading[0]=300; fixture_ant.rotator_max_rotation[0]=360;
    antenna_ctrl_ant_read_eeprom(1);
    /* Configured routes and editors must stay inactive while no band is selected.
     * RX ANT is independent and must still operate, including its real output. */
    sub_menu_load(1); n=sent_count;
    assert(!sub_menu_get_count() && !antenna_ctrl_rotate(0,500));
    antenna_ctrl_rotate_cw(); antenna_ctrl_rotate_ccw();
    status.function_status=1u<<FUNC_STATUS_SUBMENU; status.knob_function=KNOB_FUNCTION_SET_SUBMENU;
    status.sub_menu_antenna_index=3;
    event_tx_button1_pressed(); event_tx_button2_pressed(); event_tx_button3_pressed(); event_tx_button4_pressed();
    event_rx_button1_pressed(); event_rx_button2_pressed(); event_rx_button3_pressed(); event_rx_button4_pressed();
    event_txrx_mode_pressed(); sub_menu_set_array_dir(0); sub_menu_activate_all(); drain();
    assert(sent_count==n && !status.selected_ant && !status.txrx_mode && status.sub_menu_antenna_index==3);
    {
        char heading[3]={0,1,(char)244},direction[2]={0,0};
        remote_control_parse_command(REMOTE_COMMAND_ROTATOR_SET_HEADING,3,heading);
        remote_control_parse_command(REMOTE_COMMAND_ROTATOR_TURN_CW,1,heading);
        remote_control_parse_command(REMOTE_COMMAND_ROTATOR_TURN_CCW,1,heading);
        remote_control_parse_command(REMOTE_COMMAND_SET_ARRAY_DIR,2,direction);
        drain(); assert(sent_count==n);
    }
    event_rxant_button_pressed(); drain();
    assert(status.selected_rx_antenna==12 && (status.function_status&(1u<<FUNC_STATUS_RXANT)) && sent_count>n);
    assert(output_route_uses(ROUTE_RX_ANT,0));
    event_rxant_button_pressed(); drain(); assert(!status.selected_rx_antenna && !output_route_uses(ROUTE_RX_ANT,0));
    n=sent_count; antenna_ctrl_rotate_stop(); assert(sent_count==n+1 && sent[n].cmd==BUS_CMD_ROTATOR_STOP);
    status.selected_band=1; status.function_status=0; status.knob_function=KNOB_FUNCTION_AUTO;
    n=sent_count; assert(antenna_ctrl_rotate(0,500));
    assert(sent_count==n+1 && sent[n].to_addr==8 && sent[n].data[0]==2 && sent[n].data[1]==1 && sent[n].data[2]==244);
    bus_space=0; assert(!antenna_ctrl_rotate(0,600));
    antenna_ctrl_rotate_stop(); assert(rotator_stops_pending());
    fixture_ant.rotator_addr[0]=9; fixture_ant.rotator_sub_addr[0]=3;
    antenna_ctrl_ant_read_eeprom(2); /* Loading another band cannot retarget a pending stop. */
    bus_space=1; rotator_commands_poll();
    assert(!rotator_stops_pending() && sent_count==n+2 && sent[n+1].to_addr==8 && sent[n+1].data[0]==2);
    assert(sent[n+1].cmd==BUS_CMD_ROTATOR_STOP && !antenna_ctrl_rotate(0,700));
    assert(!antenna_ctrl_rotate(255,500));
    /* All six frequency segments, exact boundaries, gaps and malformed counts.
     * The same route engine is used for CAT and manual segment selections. */
    clear(); memset(&fixture_ant,0,sizeof fixture_ant); memset(&fixture_band,0,sizeof fixture_band);
    fixture_ant.default_antenna=255; fixture_band.segment_count=6;
    for(i=0;i<6;++i) {
        struct_band_segment *s=fixture_band.segments+i;
        s->low=50000+100*i; s->high=50100+100*i; s->length=5;
        memcpy(s->outputs,(uint8_t[]){2,3,(uint8_t)(4+i),255,5},5);
    }
    status.selected_band=BAND_UNDEFINED;
    band_ctrl_load_band_limits();
    assert(!band_ctrl_segment_count() && !band_ctrl_get_lock_conf());
    for(i=0;i<BAND_MAX;++i) assert(band_limits[i].low==50000 && band_limits[i].high==50600);
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    radio_interface=RADIO_INTERFACE_CAT_POLL; radio_band=BAND_6M; radio_portion=3;
    band_ctrl_change_band(BAND_6M); drain();
    assert(status.selected_band==BAND_6M && status.current_band_portion==3);
    assert(sent_count==1 && sent[0].cmd==0x18 && sent[0].data[2]==6); /* No temporary segment 1. */
    for(i=0;i<6;++i) {
        assert(band_ctrl_frequency_segment(BAND_6M,50000+100*i)==i+1);
        assert(band_ctrl_frequency_segment(BAND_6M,50099+100*i)==i+1);
    }
    assert(band_ctrl_frequency_segment(BAND_6M,50600)==6);
    assert(!band_ctrl_frequency_segment(BAND_6M,49999) && !band_ctrl_frequency_segment(BAND_6M,50601));
    transmitting=1; radio_portion=4; n=sent_count; band_ctrl_sync_radio();
    assert(status.current_band_portion==3 && sent_count==n);
    transmitting=0; band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==4 && sent_count==n+2);
    assert(sent[n].cmd==0x17 && sent[n].length==1 && sent[n].data[0]==6);
    assert(sent[n+1].cmd==0x18 && sent[n+1].length==1 && sent[n+1].data[0]==7);
    radio_portion=6; n=sent_count; band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==6 && sent_count==n+2 && sent[n+1].data[0]==9);
    band_ctrl_select_segment(5,1); drain(); band_ctrl_select_segment(6,1); drain();
    radio_portion=2; band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==6 && band_ctrl_segment_overridden());
    band_ctrl_select_segment(7,1); assert(status.current_band_portion==6);
    band_ctrl_clear_segment_override();
    band_ctrl_get_band_ptr()->segments[1].low=50120;
    assert(!band_ctrl_frequency_segment(BAND_6M,50110));
    fixture_band.segment_count=1; fixture_band.segments[0].low=5300; fixture_band.segments[0].high=5500;
    radio_band=BAND_60M; radio_portion=1; band_ctrl_change_band(BAND_60M); drain();
    assert(band_ctrl_segment_count()==1 && band_ctrl_frequency_segment(BAND_60M,5300)==1 &&
        band_ctrl_frequency_segment(BAND_60M,5500)==1 && !band_ctrl_frequency_segment(BAND_60M,5501));
    band_ctrl_get_band_ptr()->segment_count=255;
    assert(!band_ctrl_segment_count() && !band_ctrl_frequency_segment(BAND_60M,5350));
    fixture_rx.band_output_length[4]=3;
    memcpy(fixture_rx.band_output_str[4],(uint8_t[]){9,255,5},3); antenna_ctrl_rx_ant_read_eeprom();
    transmitting=1; n=sent_count; antenna_ctrl_send_rx_ant_band_data_to_bus(BAND_60M); drain();
    assert(sent_count==n+1 && sent[n].cmd==0x1e && sent[n].data[0]==9);
    assert(!output_routes_critical_busy()); /* Independent RX route never inhibits PTT. */
    transmitting=0;
    /* Restore the fixture used by the remote command/poll integration checks. */
    fixture_band.segment_count=2;
    fixture_band.segments[0].length=3;
    memcpy(fixture_band.segments[0].outputs,(uint8_t[]){1,255,3},3);
    remote_band_selection();
    clear(); memset(&fixture_ant,0,sizeof fixture_ant); memset(&fixture_band,0,sizeof fixture_band);
    fixture_ant.default_antenna=255; fixture_band.segment_count=5;
    for(i=0;i<5;++i) {
        struct_band_segment *s=fixture_band.segments+i;
        s->low=50000+100*i; s->high=50100+100*i; s->length=5;
        memcpy(s->outputs,(uint8_t[]){2,3,(uint8_t)(4+i),255,5},5);
    }
    memset(band_limits,0,sizeof band_limits); band_limits[BAND_6M-1]=(struct_band_limits){50000,50500};
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO; radio_interface=RADIO_INTERFACE_BCD;
    cat_enabled=1; cat_frequency=0; radio_band=BAND_6M; band_ctrl_change_band(BAND_6M); drain();
    assert(power_band==BAND_6M && status.current_band_portion==1);
    status_updates=0;
    n=sent_count; band_ctrl_step_segment(1); drain(); assert(status.current_band_portion==2 && sent_count==n+2 && segment_popups);
    assert(status_updates); /* Manual segment changes refresh an unchanged CAT frequency label. */
    assert(sent[n].data[0]==4 && sent[n+1].data[0]==5); /* Common outputs stay active. */
    cat_frequency=50310; band_ctrl_sync_radio(); drain(); assert(status.current_band_portion==4);
    band_ctrl_step_segment(0); assert(status.current_band_portion==4); /* Live CAT owns segments. */
    cat_frequency=1800; band_ctrl_sync_radio(); drain(); assert(status.current_band_portion==4 && status.selected_band==BAND_6M);
    cat_frequency=0; band_ctrl_sync_radio(); assert(status.current_band_portion==4);
    transmitting=1; n=sent_count; band_ctrl_step_segment(0); drain(); assert(status.current_band_portion==4 && sent_count==n);
    transmitting=0; band_ctrl_step_segment(0); drain(); assert(status.current_band_portion==3);
    band_ctrl_step_segment(1); drain(); band_ctrl_step_segment(1); drain(); n=sent_count;
    band_ctrl_step_segment(1); drain(); assert(status.current_band_portion==5 && sent_count==n);
    for(i=1;i<=5;++i) { band_ctrl_select_segment(i,1); drain(); assert(status.current_band_portion==i); }
    n=segment_popups; band_ctrl_select_segment(5,1); assert(segment_popups==n+1); /* Explicit retry without CAT. */
    band_ctrl_select_segment(0,1); band_ctrl_select_segment(6,1); assert(status.current_band_portion==5);
    cat_frequency=50310; band_ctrl_select_segment(1,1); band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==1 && band_ctrl_segment_overridden());
    assert(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO && radio_get_cat_frequency()==50310);
    main_set_band_change_mode(BAND_CHANGE_MODE_MANUAL);
    band_ctrl_select_segment(1,1); drain(); assert(status.current_band_portion==1);
    radio_band=0; radio_offline=1; band_ctrl_sync_radio(); drain();
    assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    radio_band=BAND_6M; radio_offline=0; band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==1 && band_ctrl_segment_overridden());
    /* Explicit None cancels the override. CAT is on S4. */
    assert(main_set_new_band(BAND_UNDEFINED)); drain(); band_ctrl_sync_radio(); drain();
    assert(status.current_band_portion==4 && !band_ctrl_segment_overridden());
    band_ctrl_select_segment(1,1); drain(); cat_frequency=0;
    radio_band=0; band_ctrl_sync_radio(); drain(); assert(!status.selected_band && !power_band && !band_ctrl_segment_overridden());
    now=UINT32_MAX-50u; antenna_ctrl_set_direction(278,0);
    assert(antenna_ctrl_get_direction_age(0)==0);
    now=49; assert(antenna_ctrl_get_direction_age(0)==1);
    now=100000; assert(antenna_ctrl_get_direction_age(0)==254);
    { unsigned int context=antenna_ctrl_get_context(); antenna_ctrl_ant_read_eeprom(0);
      assert(antenna_ctrl_get_direction_age(0)==255 && antenna_ctrl_get_context()==(uint16_t)(context+1)); }
    /* The station's three 15 m rows use the same local and remote relays.
     * Cross both boundaries in each direction without changing the TX antenna. */
    clear(); memset(&fixture_band,0,sizeof fixture_band);
    fixture_band.segment_count=3;
    {
        const uint16_t limits[]={21000,21150,21300,21500};
        const uint16_t frequencies[]={21149,21150,21299,21300,21299,21149};
        const uint8_t portions[]={1,2,2,3,2,1};
        const uint8_t outputs[]={5,255,0,11,255,5};
        for(i=0;i<3;++i) {
            struct_band_segment *row=fixture_band.segments+i;
            row->low=limits[i]; row->high=limits[i+1];
            row->length=sizeof outputs; memcpy(row->outputs,outputs,sizeof outputs);
        }
        radio_interface=RADIO_INTERFACE_CAT_POLL; radio_band=BAND_15M; radio_portion=1;
        runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
        band_ctrl_change_band(radio_band);
        status.selected_ant=1;
        output_route_set(ROUTE_ANT,(uint8_t[]){3,255,5},3);
        drain(); n=sent_count;
        for(i=0;i<sizeof portions;++i) {
            radio_portion=band_ctrl_frequency_segment(radio_band,frequencies[i]);
            band_ctrl_sync_radio(); drain();
            assert(status.current_band_portion==portions[i] && status.selected_ant==1);
            assert(sent_count==n && output_route_uses(ROUTE_ANT,5));
            assert(output_route_uses(ROUTE_BAND,0) && output_route_uses(ROUTE_BAND,5));
        }
    }
    /* Exercise the band/CAT/amp handover with the actual relay selector and
     * preset worker. BCD leads CAT into 15 m, with S1 on both bands. */
    radio_interface=RADIO_INTERFACE_BCD; amp_configured=1; amp_settings.amp_band_seg_count=3;
    fixture_ant.default_antenna=0; fixture_ant.antenna_flag[0]=1u<<ANTENNA_EXIST_FLAG;
    fixture_ant.antenna_comb_allowed=0xffff;
    band_limits[BAND_20M-1]=(struct_band_limits){14000,14350};
    band_limits[BAND_15M-1]=(struct_band_limits){21000,21500};
    radio_band=BAND_20M; cat_frequency=0; band_ctrl_sync_radio(); drain(); main_update_critical_list();
    status.amp_flags=3; status.amp_op_status=AMP_OP_STATUS_READY;
    status.amp_band=BAND_20M; status.amp_segment=0; status.amp_antenna_known=1; status.amp_antenna_comb=1;
    amplifier_presets_reset();
    radio_band=BAND_15M; cat_frequency=14040; band_ctrl_sync_radio(); drain(); main_update_critical_list();
    assert(status.selected_band==BAND_15M && status.current_band_portion==1 && !band_ctrl_segment_overridden());
    n=sent_count; amplifier_presets_poll(); assert(sent_count==n);
    cat_frequency=21040; band_ctrl_sync_radio(); amplifier_presets_poll();
    assert(sent_count==n+1 && sent[n].cmd==BUS_CMD_AMPLIFIER_TUNE && sent[n].data[1]==BAND_15M && sent[n].data[2]==0);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; status.amp_band=BAND_15M;
    amplifier_presets_status_received(); assert(!amplifier_presets_inhibited());

    transmitting=1; band_ctrl_select_segment(2,1); transmitting=0;
    band_ctrl_select_segment(4,1); assert(!band_ctrl_segment_overridden());
    band_ctrl_select_segment(1,1); /* Even an already-selected S1 pins the band. */
    cat_frequency=21200; band_ctrl_sync_radio(); amplifier_presets_poll();
    assert(band_ctrl_segment_overridden() && status.current_band_portion==1);
    assert(sent_count==n+2 && sent[n+1].cmd==BUS_CMD_AMPLIFIER_TUNE && sent[n+1].data[2]==0);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; amplifier_presets_status_received();
    band_ctrl_select_segment(3,1); band_ctrl_sync_radio(); drain(); main_update_critical_list(); n=sent_count; amplifier_presets_poll();
    assert(status.current_band_portion==3 && sent_count==n+1 && sent[n].cmd==BUS_CMD_AMPLIFIER_TUNE && sent[n].data[2]==2);
    cat_frequency=0; band_ctrl_sync_radio(); cat_frequency=21040; band_ctrl_sync_radio();
    assert(status.current_band_portion==3 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    radio_interface=RADIO_INTERFACE_CAT_POLL; radio_portion=2; band_ctrl_sync_radio();
    assert(status.current_band_portion==3 && band_ctrl_segment_overridden());
    /* Temporary radio band loss releases all routes, then restores the
     * keyed segment before any CAT-selected preset can be queued. */
    radio_band=BAND_UNDEFINED; band_ctrl_sync_radio(); drain(); main_update_critical_list(); amplifier_presets_poll();
    assert(!status.selected_band && !status.selected_ant && !band_ctrl_segment_overridden());
    assert(!output_route_uses(ROUTE_BAND,5) && !output_route_uses(ROUTE_BAND,0));
    radio_band=BAND_15M; cat_frequency=21200; band_ctrl_sync_radio(); drain(); main_update_critical_list();
    assert(status.current_band_portion==3 && band_ctrl_segment_overridden());
    n=sent_count; amplifier_presets_poll();
    assert(sent_count==n+1 && sent[n].cmd==BUS_CMD_AMPLIFIER_TUNE && sent[n].data[2]==2);

    /* A fresh TUNING report can be redirected with one key press, even if
     * CAT keeps reporting S2. A late S3 READY cannot confirm the new S1. */
    status.amp_op_status=AMP_OP_STATUS_TUNING; status.amp_segment=2;
    amplifier_presets_status_received(); band_ctrl_select_segment(1,1);
    band_ctrl_sync_radio(); amplifier_presets_poll();
    assert(sent_count==n+2 && sent[n+1].cmd==BUS_CMD_AMPLIFIER_TUNE && sent[n+1].data[2]==0);
    now+=BUS_DEVICE_STATUS_MESSAGE_INTERVAL; status.amp_op_status=AMP_OP_STATUS_READY;
    amplifier_presets_status_received(); assert(amplifier_presets_inhibited());
    status.amp_segment=0; amplifier_presets_status_received(); assert(!amplifier_presets_inhibited());
    band_ctrl_sync_radio(); amplifier_presets_poll();
    assert(sent_count==n+2 && status.current_band_portion==1 && band_ctrl_segment_overridden());
    radio_band=BAND_20M; band_ctrl_sync_radio(); drain(); main_update_critical_list(); amplifier_presets_poll();
    assert(status.selected_band==BAND_20M && !band_ctrl_segment_overridden());
    radio_band=BAND_15M; cat_frequency=21200; band_ctrl_sync_radio(); drain(); main_update_critical_list(); n=sent_count; amplifier_presets_poll();
    assert(status.current_band_portion==2 && sent_count==n+1 && sent[n].cmd==BUS_CMD_AMPLIFIER_TUNE && sent[n].data[2]==1);
    puts("Routing integration: queue backpressure/coalescing, five destinations, empty routes, TX/RX ownership, menu retention, sparse RX slots, remote manual bands and PTT release guards passed");
    return 0;
}
