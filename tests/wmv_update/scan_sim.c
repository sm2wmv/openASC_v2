/* SPDX-License-Identifier: GPL-3.0-or-later
 * Qt integration fixture. Real foreground scanner with simulated time,
 * two discovery responders, an empty PING cache and no physical UART.
 */
#include "front_panel/bus_scan.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_ping.h"
static uint32_t now;
uint8_t bus_get_address(void) { return 4; }
uint8_t bus_get_device_count(void) { return 25; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_available(void) { return 4; }
uint8_t bus_ping_capacity_exceeded(void) { return 0; }
bus_struct_ping_status *bus_ping_get_ping_data(uint8_t index)
{
    static bus_struct_ping_status empty;
    (void)index;
    return &empty;
}
void bus_get_statistics(wmv_stats *stats) { memset(stats,0,sizeof *stats); }
void wmv_identity(uint8_t row[SCAN_RECORD])
{
    row[0]=4; row[1]=1; row[2]=FW_FRONT;
    row[3]=UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE|UNIT_MASTER;
}
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t n,const uint8_t *p)
{
    wmv_message info={12,4,0,0,WMV_UNIT_INFO,12,{0,0,0,0,12,2,FW_DRIVER_V2,UNIT_HOLD|UNIT_LOADER|UNIT_IMAGE}};
    if(from!=4 || to || flags || (cmd!=WMV_DISCOVER && cmd!=WMV_QUERY_VERSION) || n!=4)
        return WMV_INVALID;
    if(cmd==WMV_QUERY_VERSION) info.data[info.length++]=1;
    memcpy(info.data,p,4);
    scan_observe(&info);
    info.from_addr=info.data[4]=6; info.data[5]=1; info.data[6]=FW_FRONT;
    scan_observe(&info);
    return WMV_OK;
}
void sim_scan(const uint8_t *p,uint8_t n,uint8_t *out,uint8_t locked)
{
    scan_request(p,n,out,now,locked);
    if(n==SCAN_REQUEST && p[1]==SCAN_START_CHECK && out[1]==SCAN_LISTENING) {
        scan_poll(now+750,locked);
        scan_poll(now+1500,locked);
        scan_poll(now+2250,locked);
    }
    now+=3700;
}
