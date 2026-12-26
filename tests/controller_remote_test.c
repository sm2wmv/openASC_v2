#include "front_panel/controller_remote.h"
#include "controller_protocol.h"
#include "panel_protocol.h"
#include "remote_commands.h"
#include "front_panel/main.h"
#include "front_panel/antenna_ctrl.h"
#include "front_panel/band_ctrl.h"
#include "front_panel/sub_menu.h"
#include "wmv_bus/bus.h"
#include "ext_events.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
struct_runtime_settings runtime_settings;
static struct_setting settings;
static struct_antenna antennas;
static struct_band band;
static uint32_t now;
static uint16_t context=1,setting=50;
static uint8_t transmitting,setup,subpos,amp_flags=15;
static uint8_t aux_task=EXT_CTRL_ROTATE_CW;
unsigned char main_get_aux_button(unsigned char i) { assert(i==1 || i==2); return aux_task; }
unsigned char antenna_ctrl_get_antenna_to_rotate(void) { return 0; }
static unsigned writes,actions,ant_actions,routes,clears;
static unsigned stops;
static uint8_t stopped_address,stopped_subaddress,stop_blocked;
static uint8_t start_blocked;
unsigned char antenna_ctrl_start_manual_rotation(unsigned char index,unsigned char clockwise)
{
    assert(index<4 && clockwise<=1);
    if(start_blocked) return 0;
    ++actions;
    return 1;
}
static uint8_t replies[2][44],reply_size[2],reply_command[2];
static unsigned packets[2][256];
static uint8_t last_details[2][CONTROLLER_STATUS_WITH_TARGETS],details_size[2];
uint32_t event_queue_time(void) { return now; }
unsigned int antenna_ctrl_get_context(void) { return context; }
unsigned char computer_interface_is_active(void) { return setup; }
unsigned char radio_get_ptt_status(void) { return transmitting; }
uint32_t radio_get_frequency_hz(void) { return 7085000; }
unsigned char radio_interface_get_model(void) { return 6; }
unsigned char radio_get_cat_enabled(void) { return 1; }
unsigned char radio_interface_rx_preamp_available(void) { return 1; }
unsigned char main_get_amp_ctrl_enabled(void) { return 1; }
unsigned char main_get_amp_func_flags(void) { return amp_flags; }
unsigned char ethernet_get_chip_enabled(void) { return 1; }
unsigned int ethernet_get_control_port(void) { return 64336; }
unsigned char bus_get_address(void) { return 25; }
unsigned int led_get_status(void) { return 0; }
unsigned char led_get_ptt_status(void) { return 0; }
unsigned char error_handler_get_state(unsigned char type) { (void)type; return 0; }
unsigned char error_handler_get_blocking_band(void) { return 0; }
unsigned char error_handler_get_band_address(void) { return 0; }
uint8_t bus_get_failure(wmv_failure *failure) { (void)failure; return 0; }
struct_setting *main_get_settings_ptr(void) { return &settings; }
struct_antenna *antenna_ctrl_get_antenna_ptr(void) { return &antennas; }
struct_band *band_ctrl_get_band_ptr(void) { return &band; }
unsigned char antenna_ctrl_get_flags(unsigned char i) { assert(i<4); return 1; }
unsigned char antenna_ctrl_get_rotator_addr(unsigned char i) { return i<4 ? 10+context*4+i : 0; }
unsigned char antenna_ctrl_get_rotator_sub_addr(unsigned char i) { assert(i<4); return i; }
unsigned char antenna_ctrl_rotate_stop_target(unsigned char address,unsigned char subaddress) {
    if(stop_blocked) return 0;
    ++stops; stopped_address=address; stopped_subaddress=subaddress; return 1;
}
unsigned char antenna_ctrl_get_antenna_text_length(unsigned char i) { assert(i<4); return 255; }
char *antenna_ctrl_get_antenna_text(unsigned char i) { assert(i<4); return "1234567890"; }
unsigned char sub_menu_get_type(unsigned char i) { assert(i<4); return SUBMENU_VERT_ARRAY; }
unsigned char sub_menu_get_combination_count(unsigned char i) { assert(i<4); return 4; }
unsigned char *sub_menu_get_text(unsigned char i,unsigned char p) { assert(i<4 && p<4); return (unsigned char *)"NWNW"; }
unsigned char sub_menu_get_current_pos(unsigned char i) { assert(i<4); return subpos; }
void sub_menu_set_current_pos(unsigned char i,unsigned char p) { assert(i<4 && p<4 && !transmitting); subpos=p; }
void sub_menu_send_data_to_bus(unsigned char i,unsigned char p) { assert(i<4 && p==subpos && !transmitting); ++routes; }
unsigned char band_ctrl_segment_count(void) { return 3; }
void display_handler_repaint(void) {}
void clear_screensaver_timer(void) {}
void menu_clear_errors(void) { ++clears; }
unsigned char menu_read_value(unsigned char item,uint16_t *value) { if(item!=CTRL_BACKLIGHT) return 0; *value=setting; return 1; }
unsigned char menu_write_value(unsigned char item,uint16_t value) { assert(item==CTRL_BACKLIGHT); if(value>100) return CTRL_INVALID; setting=value; ++writes; return CTRL_OK; }
static uint16_t targets[4]={0,270,UINT16_MAX,359};
uint16_t event_rotator_target(uint8_t i) { assert(i<4); return targets[i]; }
void event_remote_antenna_button(unsigned char i,unsigned char rx) { assert(i<4 && rx<2); ++ant_actions; }
void remote_control_parse_socket(unsigned char socket,unsigned char cmd,unsigned char length,char *data)
{ assert(socket<2 && length==1 && data); (void)cmd; ++actions; }
void ethernet_send_data(unsigned char socket,unsigned char command,unsigned char length,unsigned char *data)
{
    assert(socket<2 && length<=44);
    if(command==CONTROLLER_STATUS) {
        assert(length==CONTROLLER_STATUS_SIZE || length==CONTROLLER_STATUS_WITH_TARGETS);
        memcpy(last_details[socket],data,length); details_size[socket]=length;
    }
    memcpy(replies[socket],data,length); reply_size[socket]=length; reply_command[socket]=command; ++packets[socket][command];
}
void panel_status_snapshot(uint8_t *d,const uint8_t *session)
{ memset(d,0,PANEL_STATUS_SIZE); d[0]=PANEL_VERSION; memcpy(d+1,session,4); d[5]=status.selected_band; d[12]=context>>8; d[13]=(uint8_t)context; }
static uint8_t request[16]={1,1,2,3,4,0,1,0,1,CTRL_BACKLIGHT,0,0,0,50,0,70};
static void send(uint8_t socket,uint8_t command,uint8_t length) {
    unsigned before=packets[socket][CONTROLLER_REPLY];
    controller_remote_receive(socket,command,length,request);
    /* The real adapter drains the reserved reply only when the TX queue has space. */
    controller_remote_poll(socket,now);
    if(before==packets[socket][CONTROLLER_REPLY]) controller_remote_poll(socket,now);
}
int main(void)
{
    uint8_t hello[]={1,1,2,3,4},other[]={1,5,6,7,8}; unsigned before;
    status.selected_band=BAND_40M; settings.ethernet_port=64335; settings.amp_band_seg_count=3;
    controller_remote_reset(0); controller_remote_reset(1);
    send(0,CONTROLLER_WRITE,16); assert(!writes);
    controller_remote_receive(0,CONTROLLER_HELLO,5,hello);
    controller_remote_receive(1,CONTROLLER_HELLO,5,other);
    assert(controller_remote_active(0) && controller_remote_active(1));
    send(0,CONTROLLER_READ,12); assert(reply_command[0]==CONTROLLER_REPLY && reply_size[0]==15 && replies[0][14]==50);
    send(1,CONTROLLER_WRITE,16); assert(!writes && !packets[1][CONTROLLER_REPLY]); /* Session isolation. */
    send(0,CONTROLLER_WRITE,15); assert(!writes);
    send(0,CONTROLLER_WRITE,16); assert(writes==1 && setting==70 && replies[0][12]==CTRL_OK);
    send(0,CONTROLLER_WRITE,16); assert(writes==1 && replies[0][12]==CTRL_CONFLICT);
    memcpy(request+1,other+1,4); request[13]=70; request[15]=80;
    send(1,CONTROLLER_WRITE,16); assert(writes==2 && setting==80 && replies[1][12]==CTRL_OK);
    memcpy(request+1,hello+1,4); request[13]=70;
    send(0,CONTROLLER_WRITE,16); assert(writes==2 && replies[0][12]==CTRL_CONFLICT && replies[0][14]==80);
    /* A full transport queue must not allow an unacknowledgeable second
     * mutation. Another client's reserved reply remains independent. */
    request[13]=80; request[15]=90;
    controller_remote_receive(0,CONTROLLER_WRITE,16,request);
    assert(writes==3 && setting==90);
    request[13]=90; request[15]=95;
    controller_remote_receive(0,CONTROLLER_WRITE,16,request);
    assert(writes==3 && setting==90);
    memcpy(request+1,other+1,4); send(1,CONTROLLER_READ,12);
    assert(replies[1][14]==90);
    controller_remote_poll(0,now); assert(replies[0][14]==90 && replies[0][12]==CTRL_OK);
    memcpy(request+1,hello+1,4); request[13]=90; request[15]=80;
    send(0,CONTROLLER_WRITE,16); assert(writes==4 && setting==80);
    ++context; send(0,CONTROLLER_WRITE,16); assert(writes==4 && replies[0][12]==CTRL_STALE);
    request[8]=(uint8_t)context; setup=1; send(0,CONTROLLER_READ,12); assert(replies[0][12]==CTRL_BUSY); setup=0;
    request[9]=CTRL_ANTENNA; request[10]=0; send(0,CONTROLLER_READ,12); assert(reply_size[0]==28); /* Bounded, non-NUL name. */
    request[10]=255; send(0,CONTROLLER_READ,12); assert(replies[0][12]==CTRL_INVALID);
    request[9]=CTRL_SUB_NAME; request[10]=0; request[11]=4; send(0,CONTROLLER_READ,12); assert(replies[0][12]==CTRL_INVALID);
    request[9]=CTRL_SUB_POSITION; request[11]=0; request[13]=0; request[15]=1;
    transmitting=1; send(0,CONTROLLER_WRITE,16); assert(!routes && replies[0][12]==CTRL_PTT);
    transmitting=0; send(0,CONTROLLER_WRITE,16); assert(routes==1 && subpos==1 && replies[0][14]==1);
    request[9]=CTRL_CLEAR_ERRORS; request[15]=0; send(0,CONTROLLER_WRITE,16); assert(clears==1);
    {
        uint8_t action[]={1,1,2,3,4,0,2,REMOTE_COMMAND_BUTTON_EVENT,EXT_CTRL_TOGGLE_TX_ANT1};
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(ant_actions==1 && !actions);
        action[6]=1; controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(ant_actions==1);
        action[6]=2; action[8]=EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY;
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(!actions); /* Amp off. */
        action[8]=EXT_CTRL_AMPLIFIER_TOGGLE_ON_OFF; controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(actions==1);
        transmitting=1; controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(actions==1); transmitting=0;
        amp_flags=0; controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(actions==1);
        amp_flags=15; status.amp_flags=1; action[8]=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_4;
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(actions==1);
        action[8]=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_3;
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action); assert(actions==2);
    }
    memset(packets,0,sizeof packets);
    now=1000; controller_remote_poll(0,now); controller_remote_poll(0,now);
    controller_remote_poll(1,now); controller_remote_poll(1,now);
    assert(packets[0][PANEL_STATUS]==1 && packets[1][PANEL_STATUS]==1);
    assert(packets[0][CONTROLLER_STATUS]==1 && packets[1][CONTROLLER_STATUS]==1);
    assert(!memcmp(replies[0]+1,hello+1,4) && !memcmp(replies[1]+1,other+1,4));
    before=packets[0][PANEL_STATUS]; now+=100; controller_remote_poll(0,now); controller_remote_poll(0,now); assert(packets[0][PANEL_STATUS]==before);
    now+=900; controller_remote_poll(0,now); controller_remote_poll(0,now); assert(packets[0][PANEL_STATUS]==before+1);
    /* An updated client and a legacy client can watch the same box. */
    assert(details_size[0]==CONTROLLER_STATUS_SIZE && details_size[1]==CONTROLLER_STATUS_SIZE);
    request[9]=CTRL_INFO; request[11]=CTRL_INFO_ROTATOR_TARGETS;
    send(0,CONTROLLER_READ,12); assert(replies[0][12]==CTRL_OK);
    request[11]=0;
    now+=100; controller_remote_poll(0,now); controller_remote_poll(0,now);
    assert(details_size[0]==CONTROLLER_STATUS_WITH_TARGETS);
    assert(!memcmp(last_details[0]+CONTROLLER_STATUS_SIZE,(uint8_t[]){0,0,1,14,255,255,1,103},8));
    controller_remote_poll(1,now); controller_remote_poll(1,now); /* Drain the 1 s heartbeat. */
    before=packets[1][CONTROLLER_STATUS];
    targets[1]=91; now+=100;
    controller_remote_poll(0,now); controller_remote_poll(0,now);
    controller_remote_poll(1,now); controller_remote_poll(1,now);
    assert(last_details[0][34]==0 && last_details[0][35]==91 && packets[1][CONTROLLER_STATUS]==before);
    targets[1]=UINT16_MAX; now+=100;
    controller_remote_poll(0,now); controller_remote_poll(0,now);
    assert(last_details[0][34]==255 && last_details[0][35]==255);
    controller_remote_reset(0); assert(!controller_remote_active(0) && controller_remote_active(1));
    controller_remote_receive(0,CONTROLLER_HELLO,5,hello);
    controller_remote_poll(0,now); controller_remote_poll(0,now);
    assert(details_size[0]==CONTROLLER_STATUS_SIZE);
    controller_remote_reset(0);
    request[9]=CTRL_BACKLIGHT; request[13]=80; request[15]=90; send(0,CONTROLLER_WRITE,16); assert(writes==4);
    {
        uint8_t action[]={1,1,2,3,4,0,0,REMOTE_COMMAND_ROTATOR_TURN_CW,0};
        uint8_t old_address=antenna_ctrl_get_rotator_addr(0);
        controller_remote_receive(0,CONTROLLER_HELLO,5,hello);
        action[6]=(uint8_t)context; controller_remote_receive(0,CONTROLLER_ACTION,sizeof action,action);
        memcpy(action+1,other+1,4); action[8]=1;
        controller_remote_receive(1,CONTROLLER_ACTION,sizeof action,action);
        controller_remote_reset(0); assert(stops==1 && stopped_address==old_address && !stopped_subaddress);
        assert(controller_remote_active(1));
        /* A local/other-client band change must stop the old physical target,
         * even if the new band reuses that antenna index for another rotator. */
        ++context; controller_remote_service();
        assert(stops==2 && stopped_address==old_address+1 && stopped_subaddress==1);
        controller_remote_service(); assert(stops==2);
        action[6]=(uint8_t)context; controller_remote_receive(1,CONTROLLER_ACTION,sizeof action,action);
        old_address=antenna_ctrl_get_rotator_addr(1);
        stop_blocked=1; controller_remote_reset(1); controller_remote_service(); assert(stops==2);
        stop_blocked=0; controller_remote_service();
        assert(stops==3 && stopped_address==old_address && stopped_subaddress==1);
        controller_remote_service(); assert(stops==3); /* Stop retries end on acceptance. */
    }
    {
        uint8_t aux[]={1,1,2,3,4,0,0,REMOTE_COMMAND_AUX_BUTTON,0,1};
        unsigned old_actions=actions,old_stops=stops; uint8_t destination=antenna_ctrl_get_rotator_addr(0);
        aux[6]=(uint8_t)context; controller_remote_receive(0,CONTROLLER_HELLO,5,hello);
        controller_remote_receive(1,CONTROLLER_HELLO,5,other);
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux); assert(actions==old_actions+1);
        now+=1000; controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux); assert(actions==old_actions+1);
        /* The other client cannot take over an already held physical target. */
        memcpy(aux+1,other+1,4); controller_remote_receive(1,CONTROLLER_ACTION,sizeof aux,aux); assert(actions==old_actions+1);
        aux[9]=0; controller_remote_receive(1,CONTROLLER_ACTION,sizeof aux,aux); assert(stops==old_stops);
        memcpy(aux+1,hello+1,4); setup=1; ++context;
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux);
        assert(stops==old_stops+1 && stopped_address==destination); /* Release after context change/setup. */
        setup=0; aux[6]=(uint8_t)context; aux[9]=1;
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux); assert(actions==old_actions+2);
        now+=2999; controller_remote_service(); assert(stops==old_stops+1);
        ++now; controller_remote_service(); assert(stops==old_stops+2);
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux); assert(actions==old_actions+2); /* Expiry cannot restart on renewal. */
        aux[9]=0; controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux);
        aux_task=EXT_CTRL_TOGGLE_TX_ANT1; aux[9]=1;
        old_actions=ant_actions; controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux);
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux); assert(ant_actions==old_actions+1);
        aux[9]=0; controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux);
        aux[9]=1; controller_remote_receive(0,CONTROLLER_ACTION,sizeof aux,aux); assert(ant_actions==old_actions+2);
    }
    {
        uint8_t turn[]={1,1,2,3,4,0,0,REMOTE_COMMAND_ROTATOR_TURN_CCW,0};
        unsigned old_actions=actions,old_stops=stops;
        uint8_t destination=antenna_ctrl_get_rotator_addr(0);
        turn[6]=(uint8_t)context;
        start_blocked=1;
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof turn,turn);
        start_blocked=0;
        memcpy(turn+1,other+1,4);
        controller_remote_receive(1,CONTROLLER_ACTION,sizeof turn,turn);
        assert(actions==old_actions+1); /* Rejected starts do not own the rotator. */
        ++context;
        turn[7]=REMOTE_COMMAND_ROTATOR_STOP;
        controller_remote_receive(1,CONTROLLER_ACTION,sizeof turn,turn);
        assert(stops==old_stops+1 && stopped_address==destination);
        turn[6]=(uint8_t)context; turn[7]=REMOTE_COMMAND_ROTATOR_TURN_CW;
        controller_remote_receive(1,CONTROLLER_ACTION,sizeof turn,turn);
        turn[8]=1; memcpy(turn+1,hello+1,4);
        controller_remote_receive(0,CONTROLLER_ACTION,sizeof turn,turn);
        assert(actions==old_actions+3);
        stop_blocked=1; assert(!controller_remote_stop_all()); assert(stops==old_stops+1);
        stop_blocked=0; assert(controller_remote_stop_all()); assert(stops==old_stops+3);
        assert(controller_remote_stop_all()); assert(stops==old_stops+3);
    }
    {
        unsigned i,old_panel=packets[0][PANEL_STATUS],old_details=packets[0][CONTROLLER_STATUS];
        unsigned old_replies=packets[0][CONTROLLER_REPLY];
        request[8]=(uint8_t)context; request[9]=CTRL_BACKLIGHT;
        for(i=0;i<600;++i) {
            unsigned accepted=packets[0][CONTROLLER_REPLY];
            request[6]=(uint8_t)i;
            controller_remote_receive(0,CONTROLLER_READ,12,request);
            controller_remote_poll(0,now+=5);
            if(packets[0][CONTROLLER_REPLY]==accepted) controller_remote_poll(0,now+=5);
            assert(packets[0][CONTROLLER_REPLY]==accepted+1);
        }
        assert(packets[0][CONTROLLER_REPLY]==old_replies+600);
        assert(packets[0][PANEL_STATUS]>=old_panel+2 && packets[0][CONTROLLER_STATUS]>=old_details+2);
    }
    puts("Native controller sessions, queue admission, shutdown STOP retries, PTT, amp controls, heartbeat and AUX ownership passed");
    return 0;
}
