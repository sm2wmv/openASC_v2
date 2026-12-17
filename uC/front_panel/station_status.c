/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "main.h"
#include "radio_interface.h"
#include "ethernet.h"
#include "../remote_commands.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_ping.h"
void main_update_mainbox_list(unsigned char from_address)
{
    uint8_t i,j,count=1,own=bus_get_address();
    uint8_t *addresses=bus_ping_get_mainbox_adresses();
    (void)from_address;
    memset(status.mainbox_status,0,sizeof status.mainbox_status);
    /* Reserve one of the six slots for this station even when peers fill the
     * discovery list. Rebuild all slots so a removed peer cannot linger. */
    status.mainbox_status[0][0]=own;
    status.mainbox_status[0][1]=status.selected_band;
    status.mainbox_status[0][2]=status.selected_ant;
    status.mainbox_status[0][3]=status.selected_rx_antenna|(radio_get_ptt_status() ? 128u : 0u);
    for(i=0;i<MAINBOX_DEVICE_COUNT && addresses[i] && count<MAINBOX_DEVICE_COUNT;++i) {
        bus_struct_ping_status *peer;
        if(addresses[i]==own) continue;
        peer=bus_ping_get_ping_data(addresses[i]-1u);
        if(!(peer->flags&(1u<<PING_FLAG_DEV_PRESENT))) continue;
        status.mainbox_status[count][0]=peer->addr;
        memcpy(status.mainbox_status[count]+1,peer->data+1,3);
        ++count;
    }
    if(ethernet_is_active()) {
        uint8_t data[MAINBOX_DEVICE_COUNT*4];
        for(i=0;i<MAINBOX_DEVICE_COUNT;++i)
            for(j=0;j<4;++j) data[j*MAINBOX_DEVICE_COUNT+i]=status.mainbox_status[i][j];
        ethernet_send_data(ETHERNET_BROADCAST_SOCKET,REMOTE_COMMAND_BAND_INFO,sizeof data,data);
    }
}
