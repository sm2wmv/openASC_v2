#include "front_panel/ethernet.h"
#include "front_panel/ethernet_io.h"
#include "front_panel/main.h"
#include "front_panel/sub_menu.h"
#include "remote_commands.h"
#include "panel_protocol.h"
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
void panel_status_snapshot(uint8_t *d,const uint8_t *session) {
    memset(d,0,PANEL_STATUS_SIZE); d[0]=PANEL_VERSION; memcpy(d+1,session,4);
}
void ethernet_io_port(net_port *p) { *p=(net_port){read_reg,write_reg,ok,reset_io,0}; }
uint32_t event_queue_time(void) { return now; }
struct_setting *main_get_settings_ptr(void) { return &settings; }
unsigned char bus_get_address(void) { return 25; }
unsigned char main_get_ethernet_local_mode(void) { return local_mode; }
void display_handler_repaint(void) {}
void glcd_ethernet_send_disp(void) { assert(ethernet_send_display_data(0,display,sizeof display)); }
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
static void step(unsigned ms)
{
    while(ms--) {
        unsigned commands=received[0]+received[1];
        ++now; io_count=payload_io=0; ethernet_process();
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
    assert(packet_counts[0][REMOTE_COMMAND_ROTATOR_SET_HEADING]==2 && packet_counts[0][REMOTE_COMMAND_DISPLAY_DATA]==1);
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
        unsigned before;
        step(120); assert(!packet_counts[1][PANEL_STATUS]);
        feed(0,subscription,sizeof subscription); step(120); assert(!packet_counts[0][PANEL_STATUS] && !packet_counts[1][PANEL_STATUS]);
        subscription[4]=99; feed(1,subscription,sizeof subscription); step(120); assert(!packet_counts[1][PANEL_STATUS]);
        subscription[4]=PANEL_VERSION; feed(1,subscription,sizeof subscription); step(120);
        assert(packet_counts[1][PANEL_STATUS]>=1 && !packet_counts[0][PANEL_STATUS]);
        before=packet_counts[1][PANEL_STATUS]; step(500);
        assert(packet_counts[1][PANEL_STATUS]-before==5);
        before=packet_counts[1][PANEL_STATUS];
        { unsigned i; for(i=0;i<20;++i) { feed(1,subscription,sizeof subscription); step(4); } }
        assert(packet_counts[1][PANEL_STATUS]-before<=1);
        step(20); before=packet_counts[1][PANEL_STATUS];
        chip[0x503]=0x1c; step(8); chip[0x503]=0x17; step(250);
        assert(packet_counts[1][PANEL_STATUS]==before); /* Reconnect requires a new subscription. */
    }
    puts("Ethernet service: targeted initial snapshots, metadata, broadcasts, independent resets/commands, secondary-only operation and no secondary LCD passed");
    return 0;
}
