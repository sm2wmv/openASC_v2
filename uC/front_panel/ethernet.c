/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2012 Mikael Larsmark, SM2WMV.
 * Board adapter for the bounded W5100 engine. All work runs in the foreground.
 */
#include "ethernet_io.h"
#include <string.h>
#include "ethernet.h"
#include "net_engine.h"
#include "main.h"
#include "glcd.h"
#include "antenna_ctrl.h"
#include "sub_menu.h"
#include "remote_control.h"
#include "display_handler.h"
#include "../event_queue.h"
#include "../remote_commands.h"
#include "../wmv_bus/bus.h"
#include "../panel_protocol.h"
#include "panel_status.h"
#include "controller_remote.h"
#include "../controller_protocol.h"

static net_engine network;
static uint8_t initialized, startup_step[NET_SOCKET_COUNT], startup_antenna[NET_SOCKET_COUNT];
static uint32_t last_poll,last_status[NET_SOCKET_COUNT];
/* Snapshot producers may run several times before a TCP SEND is acknowledged.
 * Retain only which current values need sending; never fill RAM with copies of
 * obsolete state or treat a normal state burst as a broken connection. */
static uint32_t pending_state[NET_SOCKET_COUNT];
static void send_state_pending(uint8_t socket);

static void receive(uint8_t socket,uint8_t command,uint8_t length,const uint8_t *data)
{
    if(command==PANEL_SUBSCRIBE || command==CONTROLLER_HELLO ||
       command==CONTROLLER_READ || command==CONTROLLER_WRITE || command==CONTROLLER_ACTION) {
        /* The native adapter reserves its own reply until the TX queue drains.
         * In particular, never lose the one-shot HELLO behind initial metadata. */
        controller_remote_receive(socket,command==PANEL_SUBSCRIBE ? CONTROLLER_HELLO : command,length,data);
    } else remote_control_parse_socket(socket,command,length,(char *)data);
}

void ethernet_init(void)
{
    struct_setting *settings = main_get_settings_ptr();
    net_config config;
    net_port port;
    const uint8_t prefix[5] = { 0x00, 0x1c, 0x25, 0x70, 0xcd };
    ethernet_io_port(&port); port.receive=receive;
    remote_control_reset_connection();
    memcpy(config.mac, prefix, 5); config.mac[5] = bus_get_address();
    memcpy(config.ip, settings->ethernet_ip_addr, 4);
    memcpy(config.subnet, settings->ethernet_submask, 4);
    memcpy(config.gateway, settings->ethernet_gateway, 4);
    config.port = settings->ethernet_port;
    last_poll = event_queue_time();
    net_init(&network, &port, &config, last_poll);
    initialized = 1; memset(startup_step,0,sizeof startup_step);
    memset(pending_state,0,sizeof pending_state);
    controller_remote_reset(0); controller_remote_reset(1);
}

static void send_initial_state(uint8_t socket)
{
    uint8_t *step=&startup_step[socket],*antenna=&startup_antenna[socket];
    if(!net_has_room(&network,socket)) return;
    if(*step==1) {
        net_send(&network,socket,REMOTE_COMMAND_CONNECTED,0,0);
        *step=2; *antenna=0;
    } else if(*step==2) {
        while(*antenna<RX_ANT_MAX_COUNT && !antenna_ctrl_rx_exists(*antenna+1u)) ++*antenna;
        if(*antenna<RX_ANT_MAX_COUNT) {
            uint8_t data[RX_ANTENNA_NAME_LENGTH+1],size=0;
            const char *name=antenna_ctrl_get_rx_antenna_name(*antenna);
            data[0]=*antenna;
            while(size<RX_ANTENNA_NAME_LENGTH && name[size]) { data[size+1]=name[size]; ++size; }
            if(net_send(&network,socket,REMOTE_COMMAND_RX_ANT_INFO,size+1,data)) ++*antenna;
        } else *step=3;
    } else if(*step==3) {
        remote_control_send_status_to(socket); *step=4;
    } else if(*step==4) {
        uint8_t data[MAINBOX_DEVICE_COUNT*4],i,j;
        for(i=0;i<MAINBOX_DEVICE_COUNT;++i)
            for(j=0;j<4;++j) data[j*MAINBOX_DEVICE_COUNT+i]=status.mainbox_status[i][j];
        net_send(&network,socket,REMOTE_COMMAND_BAND_INFO,sizeof data,data);
        *step=5; *antenna=0;
    } else if(*step==5) {
        if(controller_remote_active(socket)) { *step=0; return; }
        while(*antenna<4) {
            uint8_t index=(*antenna)++,data[4]={index,0,0,0};
            uint16_t heading;
            if(sub_menu_get_type(index)==SUBMENU_VERT_ARRAY) heading=sub_menu_get_current_pos(index);
            else if(antenna_ctrl_get_rotator_addr(index)) {
                heading=antenna_ctrl_get_direction(index); data[3]=antenna_ctrl_get_rotator_flags(index);
            } else continue;
            data[1]=heading>>8; data[2]=(uint8_t)heading;
            net_send(&network,socket,REMOTE_COMMAND_ROTATOR_SET_HEADING,sizeof data,data); return;
        }
        *step=0;
    }
}
/* Keep the outgoing state buffers off the stack while net_poll dispatches
 * received commands. Menu changes can reach an EEPROM write in that callback. */
static __attribute__((noinline)) void service_sockets(uint8_t events, uint32_t now)
{
    uint8_t socket;
    for(socket=0;socket<NET_SOCKET_COUNT;++socket,events>>=2) {
        if(events&NET_EVENT_CONNECTED) { startup_step[socket]=1; last_status[socket]=now; }
        if(events&NET_EVENT_DISCONNECTED) {
            startup_step[socket]=0; pending_state[socket]=0; remote_control_reset_socket(socket);
            controller_remote_reset(socket);
        }
        if(network.sockets[socket].connected) {
            send_initial_state(socket);
            /* Periodic snapshots also detect a dead client without LCD traffic. */
            if(!startup_step[socket] && net_has_room(&network,socket) &&
               (uint32_t)(now-last_status[socket])>=1000u) {
                remote_control_send_status_to(socket); last_status[socket]=now;
            }
            if(!startup_step[socket] && net_has_room(&network,socket)) controller_remote_poll(socket,now);
            if(!startup_step[socket] && net_has_room(&network,socket)) send_state_pending(socket);
        }
    }
    controller_remote_service();
}
void ethernet_process(void)
{
    uint32_t now=event_queue_time();
    uint8_t events,detected;
    if(!initialized || now==last_poll) return;
    last_poll=now;
    detected=network.detected;
    /* One socket per millisecond, sharing the same capped SPI work budget. */
    events=net_poll(&network,now);
    if(!detected && network.detected) display_handler_repaint();
    service_sockets(events,now);
}
unsigned char ethernet_socket_is_active(unsigned char socket)
{ return initialized && socket<NET_SOCKET_COUNT && network.sockets[socket].connected; }
unsigned char ethernet_is_active(void)
{ return ethernet_socket_is_active(0) || ethernet_socket_is_active(1); }
unsigned char ethernet_get_chip_enabled(void) { return initialized && network.detected; }
unsigned int ethernet_get_control_port(void)
{ return net_control_port(main_get_settings_ptr()->ethernet_port); }
static uint32_t state_bit(uint8_t command,uint8_t length,const uint8_t *data)
{
    if(command==REMOTE_COMMAND_STATUS && length==7) return 1ul;
    if(command==REMOTE_COMMAND_BAND_INFO && length==MAINBOX_DEVICE_COUNT*4) return 2ul;
    if(data && command==REMOTE_COMMAND_ROTATOR_SET_HEADING && length==4 && data[0]<4) return 4ul<<data[0];
    if(data && command==REMOTE_COMMAND_RX_ANT_INFO && length && length<=RX_ANTENNA_NAME_LENGTH+1 && data[0]<RX_ANT_MAX_COUNT)
        return 64ul<<data[0];
    return 0;
}
static void send_data_to(uint8_t socket,uint8_t command,uint8_t length,const uint8_t *data)
{
    uint32_t bit;
    if(!ethernet_socket_is_active(socket)) return;
    bit=state_bit(command,length,data);
    /* C2/D1 already contain LEDs and directions. These legacy broadcasts are
     * ignored by native clients and otherwise compete with their read replies. */
    if(controller_remote_active(socket) && (command==REMOTE_COMMAND_STATUS || command==REMOTE_COMMAND_ROTATOR_SET_HEADING)) {
        pending_state[socket]&=~bit; return;
    }
    if(bit && !net_has_room(&network,socket)) { pending_state[socket]|=bit; return; }
    if(net_send(&network,socket,command,length,data)) pending_state[socket]&=~bit;
    else pending_state[socket]|=bit;
}
static void send_state_pending(uint8_t socket)
{
    uint8_t i,j,data[MAINBOX_DEVICE_COUNT*4];
    if(!pending_state[socket]) return;
    if(controller_remote_active(socket)) pending_state[socket]&=~(1ul | (15ul<<2));
    if(!pending_state[socket]) return;
    if(pending_state[socket]&1ul) { remote_control_send_status_to(socket); return; }
    if(pending_state[socket]&2ul) {
        for(i=0;i<MAINBOX_DEVICE_COUNT;++i)
            for(j=0;j<4;++j) data[j*MAINBOX_DEVICE_COUNT+i]=status.mainbox_status[i][j];
        send_data_to(socket,REMOTE_COMMAND_BAND_INFO,sizeof data,data); return;
    }
    for(i=0;i<4;++i) if(pending_state[socket]&(4ul<<i)) {
        uint16_t heading;
        data[0]=i; data[3]=0;
        if(sub_menu_get_type(i)==SUBMENU_VERT_ARRAY) heading=sub_menu_get_current_pos(i);
        else if(antenna_ctrl_get_rotator_addr(i)) {
            heading=antenna_ctrl_get_direction(i); data[3]=antenna_ctrl_get_rotator_flags(i);
        } else { pending_state[socket]&=~(4ul<<i); return; }
        data[1]=heading>>8; data[2]=(uint8_t)heading;
        send_data_to(socket,REMOTE_COMMAND_ROTATOR_SET_HEADING,4,data); return;
    }
    for(i=0;i<RX_ANT_MAX_COUNT;++i) if(pending_state[socket]&(64ul<<i)) {
        const char *name;
        if(!antenna_ctrl_rx_exists(i+1u)) { pending_state[socket]&=~(64ul<<i); return; }
        name=antenna_ctrl_get_rx_antenna_name(i); data[0]=i; j=0;
        while(j<RX_ANTENNA_NAME_LENGTH && name[j]) { data[j+1]=name[j]; ++j; }
        send_data_to(socket,REMOTE_COMMAND_RX_ANT_INFO,j+1,data); return;
    }
}
void ethernet_send_data(unsigned char socket,unsigned char command,unsigned char length,unsigned char *data)
{
    if(socket==ETHERNET_BROADCAST_SOCKET) {
        uint8_t i;
        for(i=0;i<NET_SOCKET_COUNT;++i) send_data_to(i,command,length,data);
    } else send_data_to(socket,command,length,data);
}
unsigned int ethernet_send_display_data(unsigned char socket,unsigned char *frame,unsigned int length)
{
    (void)socket; (void)frame; (void)length;
    return 0; /* Both ports carry structured data only. */
}
unsigned int ethernet_send(unsigned char socket,const unsigned char *frame,unsigned int length)
{
    if(socket>=NET_SOCKET_COUNT || !frame || length<6 || frame[0]!=0xfe || frame[1]!=0xfe ||
       frame[3] || frame[4]!=length-6u || frame[length-1]!=0xfd) return 0;
    return net_send(&network,socket,frame[2],frame[4],frame+5);
}
