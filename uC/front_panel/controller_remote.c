/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "controller_remote.h"
#include "../controller_protocol.h"
#include "../panel_protocol.h"
#include "../remote_commands.h"
#include "main.h"
#include "menu.h"
#include "panel_status.h"
#include "antenna_ctrl.h"
#include "sub_menu.h"
#include "band_ctrl.h"
#include "radio_interface.h"
#include "computer_interface.h"
#include "display_handler.h"
#include "led_control.h"
#include "errors.h"
#include "version.h"
#include "ethernet.h"
#include "remote_control.h"
#include "event_handler.h"
#include "../ext_events.h"
#include "../event_queue.h"
#include "../wmv_bus/bus.h"
static struct {
    uint8_t active,session[4],phase,aux_down,reply_sent,with_targets;
    uint8_t previous_panel[PANEL_STATUS_SIZE],previous_details[CONTROLLER_STATUS_WITH_TARGETS];
    uint8_t reply[44],reply_length;
    uint32_t checked[2],sent[2];
} clients[ETHERNET_SOCKET_COUNT];
/* Held CW/CCW commands retain physical destinations across a band change or
 * disconnect. A rejected STOP stays here until the bus stop queue accepts it. */
static struct {
    uint32_t renewed;
    uint16_t context;
    uint8_t address,subaddress,index,stop_pending,aux;
} manual[ETHERNET_SOCKET_COUNT];
static uint8_t stop_manual(uint8_t socket)
{
    if(!manual[socket].address) return 1;
    manual[socket].stop_pending=1;
    if(!antenna_ctrl_rotate_stop_target(manual[socket].address,manual[socket].subaddress)) return 0;
    memset(&manual[socket],0,sizeof manual[socket]); return 1;
}
static uint16_t word(const uint8_t *p) { return ((uint16_t)p[0]<<8)|p[1]; }
static void put(uint8_t *p,uint16_t v) { p[0]=v>>8; p[1]=(uint8_t)v; }
static uint8_t busy(void) { return computer_interface_is_active() || (status.function_status&(1u<<FUNC_STATUS_SHUTDOWN_IN_PROGRESS)); }
void controller_remote_reset(uint8_t socket) {
    if(socket<ETHERNET_SOCKET_COUNT) { stop_manual(socket); memset(&clients[socket],0,sizeof clients[socket]); }
}
void controller_remote_service(void)
{
    uint8_t socket;
    for(socket=0;socket<ETHERNET_SOCKET_COUNT;++socket)
        if(manual[socket].address && (manual[socket].stop_pending || !clients[socket].active ||
           manual[socket].context!=antenna_ctrl_get_context() ||
           (manual[socket].aux && (uint32_t)(event_queue_time()-manual[socket].renewed)>=3000u))) stop_manual(socket);
}
uint8_t controller_remote_stop_all(void)
{
    uint8_t socket,accepted=1;
    for(socket=0;socket<ETHERNET_SOCKET_COUNT;++socket)
        if(!stop_manual(socket)) accepted=0;
    return accepted;
}
uint8_t controller_remote_active(uint8_t socket) { return socket<ETHERNET_SOCKET_COUNT && clients[socket].active; }
static void details(uint8_t *d,const uint8_t *session)
{
    uint8_t i; uint16_t errors=0; uint32_t frequency=radio_get_frequency_hz(); wmv_failure failure;
    memset(d,0,CONTROLLER_STATUS_SIZE); d[0]=CONTROLLER_VERSION; memcpy(d+1,session,4);
    put(d+5,antenna_ctrl_get_context());
    for(i=0;i<4;++i) d[7+i]=(uint8_t)(frequency>>(24u-i*8u));
    d[11]=status.amp_flags; d[12]=status.amp_op_status; d[13]=status.amp_band;
    d[14]=status.amp_segment; d[15]=status.amp_antenna_comb; d[16]=status.amp_antenna_known;
    for(i=0;i<NR_OF_ERRORS;++i) if(error_handler_get_state(i)) errors|=1u<<i;
    put(d+17,errors); d[19]=error_handler_get_blocking_band(); d[20]=error_handler_get_band_address();
    put(d+21,led_get_status()); d[23]=led_get_ptt_status();
    for(i=0;i<4;++i) d[24+i]=sub_menu_get_current_pos(i);
    if(bus_get_failure(&failure)) { d[28]=failure.reason; d[29]=failure.address; d[30]=failure.command; d[31]=failure.attempts; }
}
static uint8_t send_snapshot_if_due(uint8_t socket,uint32_t now)
{
    uint8_t data[PANEL_STATUS_SIZE],phase=clients[socket].phase,size,command,*previous;
    clients[socket].phase^=1u;
    if((uint32_t)(now-clients[socket].checked[phase])<100u) return 0;
    clients[socket].checked[phase]=now;
    if(!phase) { panel_status_snapshot(data,clients[socket].session); size=PANEL_STATUS_SIZE; command=PANEL_STATUS; }
    else {
        details(data,clients[socket].session); size=CONTROLLER_STATUS_SIZE; command=CONTROLLER_STATUS;
        if(clients[socket].with_targets) {
            uint8_t i;
            for(i=0;i<4;++i)
                put(data+CONTROLLER_STATUS_SIZE+2u*i,event_rotator_target(i));
            size=CONTROLLER_STATUS_WITH_TARGETS;
        }
    }
    previous=phase ? clients[socket].previous_details : clients[socket].previous_panel;
    if(memcmp(data,previous,size) || (uint32_t)(now-clients[socket].sent[phase])>=1000u) {
        ethernet_send_data(socket,command,size,data);
        memcpy(previous,data,size); clients[socket].sent[phase]=now;
        return 1;
    }
    return 0;
}
void controller_remote_poll(uint8_t socket,uint32_t now)
{
    if(!controller_remote_active(socket)) return;
    /* With one free Ethernet slot, alternate a pending reply with due state.
     * A busy reader must still receive its PTT, band and freshness updates. */
    if(!clients[socket].reply_length || clients[socket].reply_sent) {
        clients[socket].reply_sent=0;
        if(send_snapshot_if_due(socket,now)) return;
    }
    if(clients[socket].reply_length) {
        ethernet_send_data(socket,CONTROLLER_REPLY,clients[socket].reply_length,clients[socket].reply);
        clients[socket].reply_length=0;
        clients[socket].reply_sent=1;
    }
}
static uint8_t read_item(uint8_t item,uint8_t index,uint8_t option,uint8_t *data,uint8_t *size)
{
    uint16_t value; uint8_t i,n; const char *name; struct_setting *settings=main_get_settings_ptr();
    *size=0;
    if(menu_read_value(item,&value)) { put(data,value); *size=2; return CTRL_OK; }
    switch(item) {
    case CTRL_INFO:
        data[0]=bus_get_address(); data[1]=radio_interface_get_model();
        data[2]=radio_get_cat_enabled() | (radio_interface_rx_preamp_available() ? 2u : 0u);
        data[3]=main_get_amp_ctrl_enabled(); data[4]=main_get_amp_func_flags();
        data[5]=settings->amp_band_seg_count; data[6]=ethernet_get_chip_enabled();
        name=VERSION; n=(uint8_t)strlen(name); if(n>24) n=24; memcpy(data+7,name,n); *size=7+n; return CTRL_OK;
    case CTRL_NETWORK:
        memcpy(data,settings->ethernet_ip_addr,4); memcpy(data+4,settings->ethernet_gateway,4);
        memcpy(data+8,settings->ethernet_submask,4); put(data+12,settings->ethernet_port);
        put(data+14,ethernet_get_control_port()); *size=16; return CTRL_OK;
    case CTRL_ANTENNA:
        if(index>=4 || !status.selected_band) return CTRL_INVALID;
        data[0]=antenna_ctrl_get_flags(index); data[1]=sub_menu_get_type(index);
        data[2]=sub_menu_get_combination_count(index); put(data+3,antenna_ctrl_get_antenna_ptr()->antenna_direction[index]);
        n=antenna_ctrl_get_antenna_text_length(index); if(n>ANTENNA_TEXT_SIZE) n=ANTENNA_TEXT_SIZE;
        memcpy(data+5,antenna_ctrl_get_antenna_text(index),n); *size=5+n; return CTRL_OK;
    case CTRL_SUB_NAME:
        if(index>=4 || option>=sub_menu_get_combination_count(index)) return CTRL_INVALID;
        name=(const char *)sub_menu_get_text(index,option);
        n=sub_menu_get_type(index)==SUBMENU_VERT_ARRAY ? SUB_MENU_ARRAY_NAME_SIZE : SUB_MENU_STACK_NAME_SIZE;
        for(i=0;i<n && name[i];++i) data[i]=(uint8_t)name[i];
        *size=i; return CTRL_OK;
    case CTRL_SUB_POSITION:
        if(index>=4 || !sub_menu_get_combination_count(index)) return CTRL_INVALID;
        put(data,sub_menu_get_current_pos(index)); *size=2; return CTRL_OK;
    case CTRL_SEGMENT:
        if(!status.selected_band || index>=band_ctrl_segment_count()) return CTRL_INVALID;
        put(data,band_ctrl_get_band_ptr()->segments[index].low);
        put(data+2,band_ctrl_get_band_ptr()->segments[index].high); *size=4; return CTRL_OK;
    case CTRL_CLEAR_ERRORS: put(data,0); *size=2; return CTRL_OK;
    default: return CTRL_UNSUPPORTED;
    }
}
void controller_remote_receive(uint8_t socket,uint8_t command,uint8_t length,const uint8_t *data)
{
    uint8_t *reply,size=0,result=CTRL_OK,item; uint16_t current;
    if(socket>=ETHERNET_SOCKET_COUNT || !data) return;
    if(command==CONTROLLER_HELLO) {
        if(length==5 && data[0]==CONTROLLER_VERSION && !clients[socket].active) {
            controller_remote_reset(socket); clients[socket].active=1; memcpy(clients[socket].session,data+1,4);
            clients[socket].checked[0]=clients[socket].checked[1]=event_queue_time()-100u;
        }
        return;
    }
    if(!clients[socket].active || length<8 || data[0]!=CONTROLLER_VERSION || memcmp(data+1,clients[socket].session,4)) return;
    if(command==CONTROLLER_ACTION) {
        if(data[7]==REMOTE_COMMAND_AUX_BUTTON) {
            uint8_t translated[9],task,index,bit;
            if(length!=10 || data[8]>1 || data[9]>1) return;
            index=data[8]; bit=1u<<index;
            if(!data[9]) {
                clients[socket].aux_down&=(uint8_t)~bit;
                if(manual[socket].aux==index+1u) stop_manual(socket);
                return; /* Release is safe even after a context/setup change. */
            }
            if(word(data+5)!=antenna_ctrl_get_context() || busy()) return;
            if(clients[socket].aux_down&bit) {
                if(manual[socket].aux==index+1u) manual[socket].renewed=event_queue_time();
                return;
            }
            task=main_get_aux_button(index+1u);
            memcpy(translated,data,8); translated[7]=REMOTE_COMMAND_BUTTON_EVENT; translated[8]=task;
            if(task==EXT_CTRL_ROTATE_CW || task==EXT_CTRL_ROTATE_CCW) {
                if(manual[socket].address || !status.selected_band) return;
                translated[7]=task==EXT_CTRL_ROTATE_CW ? REMOTE_COMMAND_ROTATOR_TURN_CW : REMOTE_COMMAND_ROTATOR_TURN_CCW;
                translated[8]=antenna_ctrl_get_antenna_to_rotate();
                if(translated[8]>=4) return;
            }
            clients[socket].aux_down|=bit;
            controller_remote_receive(socket,command,sizeof translated,translated);
            if(translated[7]!=REMOTE_COMMAND_BUTTON_EVENT && manual[socket].address) {
                manual[socket].aux=index+1u; manual[socket].renewed=event_queue_time();
            }
            return;
        }
        if(length==9 && data[7]==REMOTE_COMMAND_ROTATOR_STOP && manual[socket].address &&
           manual[socket].index==data[8] && manual[socket].context==word(data+5)) {
            stop_manual(socket); clear_screensaver_timer(); return;
        }
        if(word(data+5)!=antenna_ctrl_get_context()) return;
        if(busy() && data[7]!=REMOTE_COMMAND_ROTATOR_STOP) return;
        if(length==9 && (data[7]==REMOTE_COMMAND_ROTATOR_TURN_CW || data[7]==REMOTE_COMMAND_ROTATOR_TURN_CCW)) {
            uint8_t address,subaddress,other;
            if(data[8]>=4) return;
            address=antenna_ctrl_get_rotator_addr(data[8]);
            if(!address || manual[socket].stop_pending) return;
            subaddress=antenna_ctrl_get_rotator_sub_addr(data[8]);
            for(other=0;other<ETHERNET_SOCKET_COUNT;++other)
                if(other!=socket && manual[other].address==address && manual[other].subaddress==subaddress) return;
            if(manual[socket].address && (manual[socket].address!=address || manual[socket].subaddress!=subaddress) &&
               !stop_manual(socket)) return;
            clear_screensaver_timer();
            if(!antenna_ctrl_start_manual_rotation(data[8],data[7]==REMOTE_COMMAND_ROTATOR_TURN_CW)) return;
            manual[socket].address=address; manual[socket].subaddress=subaddress;
            manual[socket].index=data[8]; manual[socket].context=word(data+5);
            manual[socket].aux=0;
            return;
        }
        if(data[7]==REMOTE_COMMAND_BUTTON_EVENT && length==9) {
            uint8_t task=data[8];
            if(task>=EXT_CTRL_TOGGLE_TX_ANT1 && task<=EXT_CTRL_TOGGLE_RX_ANT4) {
                event_remote_antenna_button((task-EXT_CTRL_TOGGLE_TX_ANT1)%4u,task>=EXT_CTRL_TOGGLE_RX_ANT1); return;
            }
            if((task>=EXT_CTRL_AMPLIFIER_TOGGLE_ON_OFF && task<=EXT_CTRL_AMPLIFIER_RESET) ||
               (task>=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1 && task<=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6)) {
                uint8_t flags=main_get_amp_func_flags();
                if(!main_get_amp_ctrl_enabled() || radio_get_ptt_status() ||
                   (task!=EXT_CTRL_AMPLIFIER_TOGGLE_ON_OFF && !(status.amp_flags&1u))) return;
                if((task==EXT_CTRL_AMPLIFIER_TOGGLE_ON_OFF && !(flags&(1u<<AMP_MAINS_ON_OFF_ENABLED))) ||
                   (task==EXT_CTRL_AMPLIFIER_TOGGLE_STANDBY && !(flags&(1u<<AMP_OPR_STBY_ENABLED))) ||
                   (task==EXT_CTRL_AMPLIFIER_RESET && !(flags&(1u<<AMP_RESET_ENABLED)))) return;
                if(task>=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1 && task<=EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_6 &&
                   task-EXT_CTRL_TUNE_AMPLIFIER_SEGMENT_1>=main_get_settings_ptr()->amp_band_seg_count) return;
            }
        }
        remote_control_parse_socket(socket,data[7],length-8,(char *)data+8); return;
    }
    if((command!=CONTROLLER_READ || length!=CONTROLLER_HEADER) &&
       (command!=CONTROLLER_WRITE || length!=CONTROLLER_HEADER+4)) return;
    /* One reserved reply per client survives status traffic emitted by a
     * mutation. A flooded client cannot apply unacknowledgeable extra edits. */
    if(clients[socket].reply_length) return;
    reply=clients[socket].reply;
    memcpy(reply,data,CONTROLLER_HEADER); item=data[9];
    if(word(data+7)!=antenna_ctrl_get_context()) result=CTRL_STALE;
    else if(busy()) result=CTRL_BUSY;
    else result=read_item(item,data[10],data[11],reply+13,&size);
    if(command==CONTROLLER_READ && result==CTRL_OK && item==CTRL_INFO &&
       (data[11]&CTRL_INFO_ROTATOR_TARGETS) && !clients[socket].with_targets) {
        clients[socket].with_targets=1;
        clients[socket].previous_details[0]=0; /* Force the first extended snapshot, even for 0 degrees. */
    }
    if(command==CONTROLLER_WRITE && result==CTRL_OK) {
        if(size!=2) result=CTRL_INVALID;
        else if(word(data+12)!=word(reply+13)) result=CTRL_CONFLICT;
        else {
            current=word(data+14);
            if(item==CTRL_SUB_POSITION) {
                if(radio_get_ptt_status()) result=CTRL_PTT;
                else if(current>=sub_menu_get_combination_count(data[10])) result=CTRL_INVALID;
                else { sub_menu_set_current_pos(data[10],(uint8_t)current); sub_menu_send_data_to_bus(data[10],(uint8_t)current); display_handler_repaint(); }
            } else if(item==CTRL_CLEAR_ERRORS) {
                if(current) result=CTRL_INVALID;
                else if(radio_get_ptt_status()) result=CTRL_PTT;
                else menu_clear_errors();
            } else result=menu_write_value(item,current);
            /* Return confirmed state even for a rejected write. */
            read_item(item,data[10],data[11],reply+13,&size);
            if(result==CTRL_OK) clear_screensaver_timer();
        }
    }
    reply[12]=result; clients[socket].reply_length=13+size;
}
