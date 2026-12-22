#include "front_panel/main.h"
#include "front_panel/ethernet.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_ping.h"
#include "remote_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct_status status;
static uint8_t own=25;
static uint8_t last_report[24];
uint8_t bus_get_address(void) { return own; }
unsigned char radio_get_ptt_status(void) { return 1; }
unsigned char ethernet_is_active(void) { return 1; }
void ethernet_send_data(unsigned char s,unsigned char c,unsigned char length,unsigned char *data)
{
    unsigned i,j; assert(s==ETHERNET_BROADCAST_SOCKET && c==REMOTE_COMMAND_BAND_INFO && length==24);
    memcpy(last_report,data,length);
    for(i=0;i<6;++i) for(j=0;j<4;++j) assert(data[j*6+i]==status.mainbox_status[i][j]);
}
int main(void)
{
    uint8_t i,data[4]={1,5,3,2};
    bus_ping_init(); status.selected_band=7; status.selected_ant=15; status.selected_rx_antenna=12;
    for(i=1;i<=6;++i) bus_ping_new_stamp(i,DEVICE_ID_MAINBOX,4,data);
    main_update_mainbox_list(6);
    assert(status.mainbox_status[0][0]==25 && status.mainbox_status[0][3]==140);
    for(i=1;i<6;++i) assert(status.mainbox_status[i][0]==i && status.mainbox_status[i][1]==5);
    /* A peer's TX bit must reach the Ethernet report without a band change. */
    data[3]=128|2; bus_ping_new_stamp(3,DEVICE_ID_MAINBOX,4,data); main_update_mainbox_list(3);
    assert(last_report[3]==3 && last_report[6+3]==5 && last_report[18+3]==(128|2));
    data[3]=2; bus_ping_new_stamp(3,DEVICE_ID_MAINBOX,4,data); main_update_mainbox_list(3);
    assert(last_report[18+3]==2);
    bus_ping_clear_device(2); main_update_mainbox_list(2); assert(status.mainbox_status[2][0]==3);
    bus_ping_advance(301); main_update_mainbox_list(0);
    for(i=1;i<6;++i) assert(!memcmp(status.mainbox_status[i],"\0\0\0\0",4));
    own=2; bus_ping_new_stamp(2,DEVICE_ID_MAINBOX,4,data); main_update_mainbox_list(2);
    assert(status.mainbox_status[0][0]==2 && !status.mainbox_status[1][0]);
    puts("Station status: full discovery list, own station, peer removal, expiry, no duplicates and wire column order passed");
    return 0;
}
