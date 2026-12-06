#include "front_panel/remote_control.h"
#include "front_panel/main.h"
#include "front_panel/sub_menu.h"
#include "front_panel/ethernet.h"
#include "remote_commands.h"
#include "ext_events.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t setup;
unsigned char computer_interface_is_active(void) { return setup; }
struct_status status;
struct_runtime_settings runtime_settings;
static unsigned sent,resets,wakes,movements,tasks;
static uint8_t transmitting,destination,rotator,last_task;
static uint16_t heading;
static uint8_t status_dirty,ptt_led,status_packet[7],txrx_enabled=1;
unsigned char main_get_txrx_enabled(void) { return txrx_enabled; }
static uint16_t leds;
static unsigned status_packets;
static uint8_t band_rejected,default_mode=BAND_CHANGE_MODE_AUTO;
static uint8_t mode_when_band_applied;
static uint8_t rejected_band;
void main_report_band_conflict(unsigned char band) { rejected_band=band; }
void clear_screensaver_timer(void) { ++wakes; }
void event_process_task(unsigned char task) { last_task=task; ++tasks; }
unsigned char ext_key_get_assignment(unsigned char key) { assert(key<21); return key==0 ? EXT_CTRL_ROTATE_STOP : key+10; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
unsigned char main_band_change_ok(unsigned char band) { return !band || !band_rejected; }
unsigned char main_set_new_band(unsigned char band) {
    assert(band<=BAND_MAX);
    if(transmitting || band_rejected) return 0;
    mode_when_band_applied=runtime_settings.band_change_mode;
    status.selected_band=band;
    if(!band) runtime_settings.band_change_mode=default_mode;
    return 1;
}
void main_set_band_change_mode(unsigned char mode) { assert(mode<=1); runtime_settings.band_change_mode=mode; }
void forceHardReset(void) { ++resets; }
uint8_t bus_get_address(void) { return 1; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t command,uint8_t n,const uint8_t *data)
{ assert(from==1 && to && flags==WMV_ACK_REQUEST && command==BUS_CMD_ASCII_DATA && n==1 && data[0]==0xfd); destination=to; ++sent; return WMV_OK; }
unsigned char antenna_ctrl_rotate(unsigned char index,unsigned int value)
{ assert(index<4); rotator=index; heading=value; ++movements; return 1; }
void antenna_ctrl_set_antenna_to_rotate(unsigned char index) { assert(index<4); rotator=index; }
void antenna_ctrl_rotate_stop(void) { ++movements; }
void antenna_ctrl_rotate_cw(void) { ++movements; }
void antenna_ctrl_rotate_ccw(void) { ++movements; }
unsigned char sub_menu_get_combination_count(unsigned char index) { assert(index<4); return 3; }
unsigned char sub_menu_get_type(unsigned char index) { assert(index<4); return SUBMENU_VERT_ARRAY; }
void sub_menu_set_current_pos(unsigned char index,unsigned char position) { assert(index<4 && position<3); }
void sub_menu_send_data_to_bus(unsigned char index,unsigned char position) { assert(index<4 && position<3); }
void display_handler_repaint(void) {}
unsigned char led_get_ptt_status(void) { return ptt_led; }
unsigned int led_get_status(void) { return leds; }
unsigned char led_status_changed(void) { return status_dirty; }
void led_status_clear(void) { status_dirty=0; }
static uint8_t terminal_recipients;
void ethernet_send_data(unsigned char s,unsigned char c,unsigned char n,unsigned char *p)
{
    if(c==REMOTE_COMMAND_TERMINAL_DATA) {
        assert(s<2 && n==1 && p[0]==0xfd); terminal_recipients|=1u<<s;
    } else {
        assert((s<2 || s==ETHERNET_BROADCAST_SOCKET) && c==REMOTE_COMMAND_STATUS && n==sizeof status_packet);
        memcpy(status_packet,p,n); ++status_packets;
    }
}
unsigned char antenna_ctrl_rx_exists(unsigned char index) { assert(index<=12); return 0; }
char *antenna_ctrl_get_rx_antenna_name(unsigned char index) { (void)index; return ""; }
unsigned char antenna_ctrl_get_rx_antenna_name_length(unsigned char index) { (void)index; return 0; }
static void status_updates(void)
{
    unsigned i,before;
    const uint8_t selections[]={2,3,12,1,0};
    status.selected_band=1; status.selected_rx_antenna=1; runtime_settings.band_change_mode=0;
    runtime_settings.ethernet_local_mode=1; leds=0x2000; ptt_led=2;
    remote_control_reset_connection(); assert(remote_control_status_changed());
    remote_control_send_status(); assert(!remote_control_status_changed());
    assert(!memcmp(status_packet,(uint8_t[]){2,0x20,0,1,0,1,1},7));
    for(i=0;i<sizeof selections;++i) {
        before=status_packets;
        status.selected_rx_antenna=selections[i];
        assert(!status_dirty && remote_control_status_changed()); /* No LED edge or clock advance. */
        remote_control_send_status();
        assert(status_packets==before+1 && status_packet[5]==selections[i] && !remote_control_status_changed());
    }
    before=status_packets;
    for(i=0;i<1000;++i) if(remote_control_status_changed()) remote_control_send_status();
    assert(status_packets==before); /* Idle main-loop polls must not flood Ethernet. */
    runtime_settings.band_change_mode=1; assert(remote_control_status_changed());
    remote_control_send_status(); assert(status_packet[4]==1 && !remote_control_status_changed());
    status.selected_band=9; assert(remote_control_status_changed());
    remote_control_send_status(); assert(status_packet[3]==9 && !remote_control_status_changed());
    status_dirty=1; leds=0x3456; ptt_led=1; assert(remote_control_status_changed());
    remote_control_send_status(); assert(!memcmp(status_packet,(uint8_t[]){1,0x34,0x56,9,1,0,1},7));
    txrx_enabled=0; assert(remote_control_status_changed());
    remote_control_send_status(); assert(!status_packet[6] && !remote_control_status_changed());
    assert(!remote_control_status_changed());
    remote_control_reset_connection(); assert(remote_control_status_changed());
    remote_control_send_status(); assert(!remote_control_status_changed());
}
static void band_control(void)
{
    char value=3;
    unsigned before;
    transmitting=setup=0; status.function_status=0;
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_AUTO;
    remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value);
    assert(status.selected_band==3 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
    assert(mode_when_band_applied==BAND_CHANGE_MODE_MANUAL);
    assert(status_packet[3]==3 && status_packet[4]==BAND_CHANGE_MODE_MANUAL);
    value=1; remote_control_parse_command(REMOTE_COMMAND_SET_BAND_MODE,1,&value);
    assert(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO && status.selected_band==3);
    before=wakes; value=2;
    remote_control_parse_command(REMOTE_COMMAND_SET_BAND_MODE,1,&value);
    remote_control_parse_command(REMOTE_COMMAND_SET_BAND_MODE,0,0);
    remote_control_parse_command(REMOTE_COMMAND_SET_BAND_MODE,1,0);
    value=BAND_MAX+1; remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value);
    assert(wakes==before && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    transmitting=1; value=0; remote_control_parse_command(REMOTE_COMMAND_SET_BAND_MODE,1,&value);
    value=4; remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value);
    assert(status.selected_band==3 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    assert(!rejected_band); /* TX guards must not report a band conflict. */
    transmitting=0; band_rejected=1; remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value);
    assert(status.selected_band==3 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    assert(rejected_band==4);
    band_rejected=0; value=0; runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL;
    remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value);
    assert(!status.selected_band && runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    runtime_settings.band_change_mode=BAND_CHANGE_MODE_MANUAL;
    remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value); /* None already selected. */
    assert(runtime_settings.band_change_mode==BAND_CHANGE_MODE_AUTO);
    default_mode=BAND_CHANGE_MODE_MANUAL;
    remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&value);
    assert(runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
}
static void independent_sessions(void)
{
    char target=8,data=(char)0xfd,band=4;
    unsigned before=sent;
    transmitting=setup=0; status.function_status=0; remote_control_reset_connection();
    remote_control_parse_socket(0,REMOTE_COMMAND_TERMINAL_CONNECT,1,&target);
    target=9; remote_control_parse_socket(1,REMOTE_COMMAND_TERMINAL_CONNECT,1,&target);
    remote_control_parse_socket(1,REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(destination==9 && sent==before+1);
    remote_control_parse_socket(0,REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(destination==8 && sent==before+2);
    remote_control_forward_terminal(8,1,(uint8_t *)&data); assert(terminal_recipients==1);
    terminal_recipients=0; remote_control_forward_terminal(9,1,(uint8_t *)&data); assert(terminal_recipients==2);
    remote_control_reset_socket(1); terminal_recipients=0;
    remote_control_forward_terminal(9,1,(uint8_t *)&data); assert(!terminal_recipients);
    remote_control_parse_socket(1,REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(sent==before+2);
    remote_control_parse_socket(0,REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(destination==8 && sent==before+3);
    target=8; remote_control_parse_socket(1,REMOTE_COMMAND_TERMINAL_CONNECT,1,&target);
    remote_control_forward_terminal(8,1,(uint8_t *)&data); assert(terminal_recipients==3);
    remote_control_parse_socket(2,REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(sent==before+3);
    remote_control_parse_socket(1,REMOTE_COMMAND_SET_NEW_BAND,1,&band);
    assert(status.selected_band==4 && runtime_settings.band_change_mode==BAND_CHANGE_MODE_MANUAL);
    transmitting=1; band=5; remote_control_parse_socket(1,REMOTE_COMMAND_SET_NEW_BAND,1,&band);
    assert(status.selected_band==4); transmitting=0;
    remote_control_send_status_to(1); assert(status_packet[3]==4);
}
int main(void)
{
    char target=8,data=(char)0xfd,angle[]={2,(char)0x80,(char)0xfe};
    unsigned before;
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(!sent);
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_CONNECT,1,&target);
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(sent==1 && destination==8);
    remote_control_reset_connection();
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(sent==1);
    target=9; remote_control_parse_command(REMOTE_COMMAND_TERMINAL_CONNECT,1,&target);
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_DATA,1,&data); assert(sent==2 && destination==9);
    before=wakes; remote_control_parse_command(REMOTE_COMMAND_ROTATOR_SET_HEADING,3,angle);
    assert(wakes==before+1 && movements==1 && rotator==2 && heading==0x80fe);
    angle[0]=4; before=wakes;
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_SET_HEADING,3,angle);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_SET_HEADING,3,0);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_SET_HEADING,2,angle);
    assert(wakes==before && movements==1);
    data=20; remote_control_parse_command(REMOTE_COMMAND_KEYPAD_BUTTON_EVENT,1,&data); assert(tasks==1 && last_task==30);
    data=21; remote_control_parse_command(REMOTE_COMMAND_KEYPAD_BUTTON_EVENT,1,&data); assert(tasks==1);
    transmitting=1; remote_control_parse_command(REMOTE_COMMAND_FORCE_RESET,0,0); assert(!resets);
    transmitting=0; remote_control_parse_command(REMOTE_COMMAND_FORCE_RESET,0,0); assert(resets==1);
    status.function_status=1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS;
    before=wakes; remote_control_parse_command(REMOTE_COMMAND_FORCE_RESET,0,0);
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_DATA,1,&data);
    assert(resets==1 && sent==2 && wakes==before);
    data=2; before=movements;
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_STOP,1,&data);
    assert(movements==before+1 && rotator==2);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_TURN_CW,1,&data);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_TURN_CCW,1,&data);
    data=4; remote_control_parse_command(REMOTE_COMMAND_ROTATOR_STOP,1,&data);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_STOP,1,0);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_STOP,0,0);
    assert(movements==before+1);
    before=tasks; data=EXT_CTRL_ROTATE_STOP;
    remote_control_parse_command(REMOTE_COMMAND_BUTTON_EVENT,1,&data); assert(tasks==before+1 && last_task==EXT_CTRL_ROTATE_STOP);
    data=0; remote_control_parse_command(REMOTE_COMMAND_KEYPAD_BUTTON_EVENT,1,&data); assert(tasks==before+2 && last_task==EXT_CTRL_ROTATE_STOP);
    data=EXT_CTRL_ROTATE_CW; remote_control_parse_command(REMOTE_COMMAND_BUTTON_EVENT,1,&data);
    data=1; remote_control_parse_command(REMOTE_COMMAND_KEYPAD_BUTTON_EVENT,1,&data);
    assert(tasks==before+2);
    setup=1; status.function_status=0; before=wakes;
    remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&data);
    remote_control_parse_command(REMOTE_COMMAND_FORCE_RESET,0,0);
    remote_control_parse_command(REMOTE_COMMAND_TERMINAL_DATA,1,&data);
    remote_control_parse_command(REMOTE_COMMAND_ROTATOR_TURN_CW,1,&data);
    assert(wakes==before && resets==1 && sent==2);
    /* Local mode hides the LCD stream, not remote controls or restart. */
    setup=0; runtime_settings.ethernet_local_mode=1;
    data=6; remote_control_parse_command(REMOTE_COMMAND_SET_NEW_BAND,1,&data);
    assert(status.selected_band==6);
    before=tasks; data=EXT_CTRL_ROTATE_STOP;
    remote_control_parse_command(REMOTE_COMMAND_BUTTON_EVENT,1,&data); assert(tasks==before+1);
    remote_control_parse_command(REMOTE_COMMAND_FORCE_RESET,0,0); assert(resets==2);
    transmitting=1; remote_control_parse_command(REMOTE_COMMAND_FORCE_RESET,0,0); assert(resets==2);
    band_control(); status_updates();
    independent_sessions();
    puts("Remote dispatcher: session destination reset, direct-command wake, unsigned headings, malformed inputs and PTT/shutdown guards passed");
    return 0;
}
