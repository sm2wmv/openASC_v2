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

static net_engine network;
static uint8_t initialized, startup_step[NET_SOCKET_COUNT], startup_antenna[NET_SOCKET_COUNT];
static uint32_t last_poll,last_status[NET_SOCKET_COUNT];
static uint8_t panel_subscribed,panel_session[4];
static uint32_t panel_last;

static void receive(uint8_t socket,uint8_t command,uint8_t length,const uint8_t *data)
{
    if(command==PANEL_SUBSCRIBE) {
        if(socket==1 && !panel_subscribed && length==5 && data[0]==PANEL_VERSION) {
            memcpy(panel_session,data+1,4); panel_subscribed=1;
            panel_last=event_queue_time()-100u;
        }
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
    panel_subscribed=0;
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
        if(!socket && !main_get_ethernet_local_mode()) glcd_ethernet_send_disp();
    }
}
void ethernet_process(void)
{
    uint32_t now=event_queue_time();
    uint8_t events,detected,socket;
    if(!initialized || now==last_poll) return;
    last_poll=now;
    if(main_get_ethernet_local_mode()) net_hide_display(&network);
    detected=network.detected;
    /* One socket per millisecond, sharing the same capped SPI work budget. */
    events=net_poll(&network,now);
    if(!detected && network.detected) display_handler_repaint();
    for(socket=0;socket<NET_SOCKET_COUNT;++socket,events>>=2) {
        if(events&NET_EVENT_CONNECTED) { startup_step[socket]=1; last_status[socket]=now; }
        if(events&NET_EVENT_DISCONNECTED) {
            startup_step[socket]=0; remote_control_reset_socket(socket);
            if(socket==1) panel_subscribed=0;
        }
        if(network.sockets[socket].connected) {
            send_initial_state(socket);
            /* Periodic snapshots also detect a dead client without LCD traffic. */
            if(!startup_step[socket] && net_has_room(&network,socket) &&
               (uint32_t)(now-last_status[socket])>=(socket ? 1000u : 5000u)) {
                remote_control_send_status_to(socket); last_status[socket]=now;
            }
        }
    }
    if(panel_subscribed && !startup_step[1] && net_has_room(&network,1) &&
       (uint32_t)(now-panel_last)>=100u) {
        uint8_t data[PANEL_STATUS_SIZE];
        panel_status_snapshot(data,panel_session);
        net_send(&network,1,PANEL_STATUS,sizeof data,data); panel_last=now;
    }
}
unsigned char ethernet_socket_is_active(unsigned char socket)
{ return initialized && socket<NET_SOCKET_COUNT && network.sockets[socket].connected; }
unsigned char ethernet_is_active(void)
{ return ethernet_socket_is_active(0) || ethernet_socket_is_active(1); }
unsigned char ethernet_get_chip_enabled(void) { return initialized && network.detected; }
unsigned int ethernet_get_control_port(void)
{ return net_control_port(main_get_settings_ptr()->ethernet_port); }
void ethernet_send_data(unsigned char socket,unsigned char command,unsigned char length,unsigned char *data)
{
    if(socket==ETHERNET_BROADCAST_SOCKET) {
        uint8_t i;
        for(i=0;i<NET_SOCKET_COUNT;++i) net_send(&network,i,command,length,data);
    } else net_send(&network,socket,command,length,data);
}
unsigned int ethernet_send_display_data(unsigned char socket,unsigned char *frame,unsigned int length)
{
    if(socket || !ethernet_socket_is_active(0) || !frame || !length || length>2042) return 0;
    /* Static framebuffer; only socket zero can publish display revisions. */
    net_display(&network,frame,length);
    return 1;
}
unsigned int ethernet_send(unsigned char socket,const unsigned char *frame,unsigned int length)
{
    if(socket>=NET_SOCKET_COUNT || !frame || length<6 || frame[0]!=0xfe || frame[1]!=0xfe ||
       frame[3] || frame[4]!=length-6u || frame[length-1]!=0xfd) return 0;
    return net_send(&network,socket,frame[2],frame[4],frame+5);
}
