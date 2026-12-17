#include "front_panel/ethernet.h"
#include "front_panel/ethernet_io.h"
#include "front_panel/main.h"
#include "front_panel/sub_menu.h"
#include "remote_commands.h"
#include "panel_protocol.h"
#include "controller_protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "w5100_mock.h"
struct_status status;
static struct_setting settings;
static uint32_t now;
static uint8_t local_mode,reset_sockets;
static uint8_t display[1024];
static unsigned reset_all;
static uint8_t latest_peers[2][MAINBOX_DEVICE_COUNT*4];
static uint8_t latest_rx_name[2][2][RX_ANTENNA_NAME_LENGTH+1];
void panel_status_snapshot(uint8_t *d,const uint8_t *session) {
    memset(d,0,PANEL_STATUS_SIZE); d[0]=PANEL_VERSION; memcpy(d+1,session,4);
}
void ethernet_io_port(net_port *p) { *p=(net_port){read_reg,write_reg,ok,reset_io,0}; }
uint32_t event_queue_time(void) { return now; }
struct_setting *main_get_settings_ptr(void) { return &settings; }
unsigned char bus_get_address(void) { return 25; }
unsigned char main_get_ethernet_local_mode(void) { return local_mode; }
void display_handler_repaint(void) {}
void glcd_ethernet_send_disp(void) { assert(!ethernet_send_display_data(0,display,sizeof display)); }
unsigned char antenna_ctrl_rx_exists(unsigned char index) { return index==1 || index==12; }
char *antenna_ctrl_get_rx_antenna_name(unsigned char index) { assert(index==0 || index==11); return index ? "RX 12" : "RX 1"; }
unsigned char sub_menu_get_type(unsigned char index) { assert(index<4); return index==1 ? SUBMENU_VERT_ARRAY : 0; }
unsigned char sub_menu_get_current_pos(unsigned char index) { assert(index==1); return 2; }
unsigned char antenna_ctrl_get_rotator_addr(unsigned char index) { assert(index<4); return index==0 ? 7 : 0; }
unsigned int antenna_ctrl_get_direction(unsigned char index) { assert(!index); return 180; }
unsigned char antenna_ctrl_get_rotator_flags(unsigned char index) { assert(!index); return 1; }
void remote_control_reset_connection(void) { ++reset_all; }
void remote_control_reset_socket(unsigned char socket) { assert(socket<2); reset_sockets|=1u<<socket; }
void remote_control_parse_socket(unsigned char socket,unsigned char cmd,unsigned char length,char *data)
{ assert(socket<2 && cmd==0x12 && length==1 && (uint8_t)data[0]==0xfd); ++received[socket]; }
void remote_control_send_status_to(unsigned char socket)
{ uint8_t data[7]={0,0,0,BAND_80M,1,1,1}; ethernet_send_data(socket,REMOTE_COMMAND_STATUS,sizeof data,data); }
/* Protocol behavior has its own production-code test. This adapter double
 * verifies identical subscriptions, dispatch, backpressure and resets. */
static uint8_t subscribed[2],sessions[2][4];
static uint32_t native_last[2];
uint8_t controller_remote_active(uint8_t socket) { return socket<2 && subscribed[socket]; }
void controller_remote_reset(uint8_t socket) { subscribed[socket]=0; }
void controller_remote_service(void) {}
void controller_remote_receive(uint8_t socket,uint8_t command,uint8_t length,const uint8_t *data) {
    assert(command==CONTROLLER_HELLO);
    if(length==5 && data[0]==1 && !subscribed[socket]) {
        subscribed[socket]=1; memcpy(sessions[socket],data+1,4); native_last[socket]=now-1000u;
    }
}
void controller_remote_poll(uint8_t socket,uint32_t time) {
    if(subscribed[socket] && (uint32_t)(time-native_last[socket])>=1000u) {
        uint8_t data[PANEL_STATUS_SIZE]; panel_status_snapshot(data,sessions[socket]);
        ethernet_send_data(socket,PANEL_STATUS,sizeof data,data); native_last[socket]=time;
    }
}
static void step(unsigned ms)
{
    while(ms--) {
        unsigned commands=received[0]+received[1];
        ++now; io_count=payload_io=0; ethernet_process();
        { uint8_t s; for(s=0;s<2;++s)
            if(last_size[s]==MAINBOX_DEVICE_COUNT*4+6 && last[s][2]==REMOTE_COMMAND_BAND_INFO)
                memcpy(latest_peers[s],last[s]+5,MAINBOX_DEVICE_COUNT*4);
          for(s=0;s<2;++s) if(last_size[s]>=7 && last[s][2]==REMOTE_COMMAND_RX_ANT_INFO &&
              (last[s][5]==0 || last[s][5]==11)) {
              uint8_t n=last_size[s]-7u; assert(n<=RX_ANTENNA_NAME_LENGTH);
              memset(latest_rx_name[s][last[s][5]==11],0,RX_ANTENNA_NAME_LENGTH+1);
              memcpy(latest_rx_name[s][last[s][5]==11],last[s]+6,n);
          }
        }
        assert(io_count<=NET_POLL_BYTES+40 && payload_io<=NET_POLL_BYTES);
        assert(received[0]+received[1]-commands<=1);
        io_count=0; ethernet_process(); assert(!io_count); /* Same millisecond cannot double work. */
    }
}
static void feed(uint8_t socket,const uint8_t *data,uint8_t length)
{
    uint8_t i;
    for(i=0;i<length;++i) chip[0x6000+socket*2048u+(rx_write[socket]++&0x7ff)]=data[i];
    put(0x426+socket*0x100u,rx_write[socket]-rx_read[socket]);
}
int main(void)
{
    unsigned primary_displays;
    const uint8_t request[]={0xfe,0xfe,0x12,1,0xfd,0xfd};
    settings.ethernet_port=64335; memset(display,0xa5,sizeof display);
    status.mainbox_status[0][0]=25; status.mainbox_status[0][1]=BAND_80M;
    ethernet_init(); assert(reset_all==1 && !ethernet_is_active()); step(260);
    assert(ethernet_get_chip_enabled() && ethernet_get_control_port()==64336);
    chip[0x403]=0x17; step(100);
    assert(ethernet_socket_is_active(0) && !ethernet_socket_is_active(1));
    assert(packet_counts[0][REMOTE_COMMAND_CONNECTED]==1 && packet_counts[0][REMOTE_COMMAND_RX_ANT_INFO]==2);
    assert(packet_counts[0][REMOTE_COMMAND_STATUS]==1 && packet_counts[0][REMOTE_COMMAND_BAND_INFO]==1);
    assert(packet_counts[0][REMOTE_COMMAND_ROTATOR_SET_HEADING]==2 && packet_counts[0][REMOTE_COMMAND_DISPLAY_DATA]==0);
    primary_displays=packet_counts[0][REMOTE_COMMAND_DISPLAY_DATA];
    chip[0x503]=0x17; step(100);
    assert(ethernet_socket_is_active(1) && reset_all==1 && !reset_sockets);
    assert(packet_counts[1][REMOTE_COMMAND_CONNECTED]==1 && packet_counts[1][REMOTE_COMMAND_RX_ANT_INFO]==2);
    assert(packet_counts[1][REMOTE_COMMAND_STATUS]==1 && packet_counts[1][REMOTE_COMMAND_BAND_INFO]==1);
    assert(packet_counts[1][REMOTE_COMMAND_ROTATOR_SET_HEADING]==2 && !packet_counts[1][REMOTE_COMMAND_DISPLAY_DATA]);
    assert(packet_counts[0][REMOTE_COMMAND_DISPLAY_DATA]==primary_displays);
    feed(0,request,sizeof request); feed(1,request,sizeof request); step(8);
    assert(received[0]==1 && received[1]==1);
    remote_control_send_status_to(ETHERNET_BROADCAST_SOCKET); step(8);
    assert(packet_counts[0][REMOTE_COMMAND_STATUS]==2 && packet_counts[1][REMOTE_COMMAND_STATUS]==2);
    local_mode=1; assert(!ethernet_send_display_data(1,display,sizeof display)); step(1100);
    assert(packet_counts[0][REMOTE_COMMAND_DISPLAY_DATA]==primary_displays && !packet_counts[1][REMOTE_COMMAND_DISPLAY_DATA]);
    assert(packet_counts[1][REMOTE_COMMAND_STATUS]>=3); /* Heartbeat needs no display. */
    feed(1,request,3); step(4); chip[0x503]=0x1c; step(8);
    assert(reset_sockets==2 && ethernet_socket_is_active(0) && !ethernet_socket_is_active(1));
    chip[0x503]=0x17; step(100); feed(1,request+3,3); step(6);
    assert(received[1]==1 && !packet_counts[1][REMOTE_COMMAND_DISPLAY_DATA]);
    feed(1,request,sizeof request); step(6); assert(received[1]==2);
    chip[0x403]=0x1c; step(8);
    assert(!ethernet_socket_is_active(0) && ethernet_is_active());
    feed(1,request,sizeof request); step(6); assert(received[1]==3);
    chip[0x403]=0x17; step(100);
    {
        uint8_t subscription[]={0xfe,0xfe,PANEL_SUBSCRIBE,5,PANEL_VERSION,1,2,3,4,0xfd};
        unsigned before0,before1;
        step(120); assert(!packet_counts[0][PANEL_STATUS] && !packet_counts[1][PANEL_STATUS]);
        subscription[4]=99; feed(1,subscription,sizeof subscription); step(120); assert(!packet_counts[1][PANEL_STATUS]);
        subscription[4]=PANEL_VERSION;
        /* Initial replies or a stalled reader may fill the primary TX queue.
         * Its one-shot subscription must still be recorded while RX works. */
        put(0x420,0);
        { unsigned i; uint8_t value=0; for(i=0;i<NET_QUEUE_CAPACITY;++i)
            ethernet_send_data(0,REMOTE_COMMAND_TERMINAL_DATA,1,&value); }
        feed(0,subscription,sizeof subscription); feed(1,subscription,sizeof subscription); step(20);
        assert(subscribed[0] && subscribed[1]);
        put(0x420,2048); step(120);
        assert(packet_counts[0][PANEL_STATUS]==1 && packet_counts[1][PANEL_STATUS]==1);
        before0=packet_counts[0][PANEL_STATUS]; before1=packet_counts[1][PANEL_STATUS]; step(1000);
        assert(packet_counts[0][PANEL_STATUS]==before0+1 && packet_counts[1][PANEL_STATUS]==before1+1);
        before1=packet_counts[1][PANEL_STATUS];
        { unsigned i; for(i=0;i<20;++i) { feed(1,subscription,sizeof subscription); step(4); } }
        assert(packet_counts[1][PANEL_STATUS]==before1); /* Re-subscription cannot flood snapshots. */
        chip[0x503]=0x1c; step(8); chip[0x503]=0x17; step(250);
        assert(packet_counts[1][PANEL_STATUS]==before1); /* Fresh connection, fresh subscription. */
        subscription[2]=CONTROLLER_HELLO; feed(1,subscription,sizeof subscription); step(120);
        assert(packet_counts[1][PANEL_STATUS]==before1+1);
        assert(!packet_counts[0][REMOTE_COMMAND_DISPLAY_DATA] && !packet_counts[1][REMOTE_COMMAND_DISPLAY_DATA]);
    }
    {
        unsigned i,round,s,mode,reply_before,status_before,heading_before,names_before;
        uint8_t hello[]={0xfe,0xfe,CONTROLLER_HELLO,5,PANEL_VERSION,1,2,3,4,0xfd};
        uint8_t native[44]={1},reply[15]={1},heading[4]={0,0,180,0},peers[MAINBOX_DEVICE_COUNT*4]={0};
        /* Reproduce the first-action burst with an outstanding TCP send:
         * native panel/details + a menu reply + station information, followed
         * by the legacy status/direction broadcasts emitted by local actions. */
        for(mode=0;mode<3;++mode) {
          if(!mode) { chip[0x503]=0x1c; step(8); } /* One client, as reported. */
          else if(mode==1) { chip[0x503]=0x17; step(100); feed(1,hello,sizeof hello); step(120); }
          else { controller_remote_reset(0); controller_remote_reset(1); } /* Legacy status consumers too. */
          for(s=0;s<(mode ? 2u : 1u);++s) {
            step(120); hold[s]=1;
            reply_before=packet_counts[s][CONTROLLER_REPLY];
            status_before=packet_counts[s][REMOTE_COMMAND_STATUS];
            heading_before=packet_counts[s][REMOTE_COMMAND_ROTATOR_SET_HEADING];
            names_before=packet_counts[s][REMOTE_COMMAND_RX_ANT_INFO];
            ethernet_send_data(s,PANEL_STATUS,44,native); step(4);
            ethernet_send_data(s,CONTROLLER_STATUS,32,native);
            ethernet_send_data(s,CONTROLLER_REPLY,15,reply);
            peers[0]=25; peers[MAINBOX_DEVICE_COUNT]=BAND_40M;
            status.mainbox_status[0][0]=25; status.mainbox_status[0][1]=BAND_40M;
            ethernet_send_data(s,REMOTE_COMMAND_BAND_INFO,sizeof peers,peers);
            /* Name updates are not periodic; a deferred one must survive too. */
            { uint8_t name[]={0,'R','X',' ','1','2'};
              ethernet_send_data(s,REMOTE_COMMAND_RX_ANT_INFO,5,name);
              name[0]=11; ethernet_send_data(s,REMOTE_COMMAND_RX_ANT_INFO,6,name); }
            remote_control_send_status_to(ETHERNET_BROADCAST_SOCKET);
            for(i=0;i<4;++i) { heading[0]=i; ethernet_send_data(ETHERNET_BROADCAST_SOCKET,REMOTE_COMMAND_ROTATOR_SET_HEADING,4,heading); }
            /* New station state must eventually win even while the old one
             * is queued or in flight. This also covers repeated antenna clicks. */
            for(round=0;round<10;++round) {
                peers[MAINBOX_DEVICE_COUNT]=BAND_80M;
                peers[2*MAINBOX_DEVICE_COUNT]=(uint8_t)(round+1u);
                status.mainbox_status[0][1]=BAND_80M; status.mainbox_status[0][2]=(uint8_t)(round+1u);
                ethernet_send_data(ETHERNET_BROADCAST_SOCKET,REMOTE_COMMAND_BAND_INFO,sizeof peers,peers);
                remote_control_send_status_to(ETHERNET_BROADCAST_SOCKET); step(20);
                assert(ethernet_socket_is_active(0) && (!mode || ethernet_socket_is_active(1)));
            }
            hold[s]=0; chip[0x402+s*0x100u]|=0x10; step(160);
            assert(latest_peers[s][MAINBOX_DEVICE_COUNT]==BAND_80M && latest_peers[s][2*MAINBOX_DEVICE_COUNT]==10);
            assert(ethernet_socket_is_active(0) && (!mode || ethernet_socket_is_active(1)));
            assert(packet_counts[s][CONTROLLER_REPLY]==reply_before+1);
            assert(packet_counts[s][REMOTE_COMMAND_RX_ANT_INFO]==names_before+2);
            assert(!strcmp((char *)latest_rx_name[s][0],"RX 1") && !strcmp((char *)latest_rx_name[s][1],"RX 12"));
            if(mode<2) {
                assert(packet_counts[s][REMOTE_COMMAND_STATUS]==status_before);
                assert(packet_counts[s][REMOTE_COMMAND_ROTATOR_SET_HEADING]==heading_before);
            }
          }
        }
    }
    puts("Ethernet service: identical ports, independent recovery, bounded SPI work, first-action status bursts and latest state under TCP backpressure passed");
    return 0;
}
