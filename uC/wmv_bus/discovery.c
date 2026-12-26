/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "discovery.h"
#include "compatibility.h"
#if defined(OPENASC_PASSIVE_HOLD) || defined(OPENASC_FINNPA_HOLD)
#include "passive_hold.h"
#endif
#include "bus.h"
#include <avr/io.h>
#if defined(OPENASC_GATEWAY) || defined(OPENASC_GENERAL_IO)
#include "../bootloader/handoff.h"
#endif

void wmv_identity(uint8_t row[SCAN_RECORD])
{
    memset(row,0,SCAN_RECORD);
    row[0]=bus_get_address();
    if(bus_is_master()) row[3]|=UNIT_MASTER;
#ifdef WMV_MODEL
    row[2]=WMV_MODEL;
#endif
#if defined(DEVICE_TYPE_MAIN_FRONT_UNIT)
    row[1]=DEVICE_ID_MAINBOX; row[2]=FW_FRONT;
#elif defined(DEVICE_TYPE_DRIVER_UNIT_V2)
    row[1]=(PINF & (1u<<7)) ? DEVICE_ID_DRIVER_POS : DEVICE_ID_DRIVER_NEG;
#elif defined(DEVICE_TYPE_AMP_CTRL_BOARD2)
    row[1]=DEVICE_ID_AMP_CTRL_BOARD;
#elif defined(DEVICE_TYPE_POWERMETER_PICKUP) || defined(DEVICE_TYPE_POWERMETER_PICKUP_V2)
    row[1]=DEVICE_ID_POWERMETER_PICKUP;
#elif defined(DEVICE_TYPE_GENERAL_IO) && WMV_MODEL==FW_GENIO_PA
    row[1]=DEVICE_ID_GENERAL_IO;
#else
    row[1]=DEVICE_ID_ROTATOR_UNIT;
#endif
#if defined(OPENASC_PASSIVE_HOLD) || defined(OPENASC_FINNPA_HOLD)
    if(passive_hold_available()) row[3]|=UNIT_HOLD;
#elif defined(OPENASC_GATEWAY) || defined(OPENASC_GENERAL_IO)
    row[3]|=UNIT_HOLD;
    if(boot_installed(row[2])) {
        uint8_t h[FW_HEADER],i;
        row[3]|=UNIT_LOADER;
        for(i=0;i<FW_HEADER;i++) h[i]=boot_flash_byte(fw_limit(row[2])+i);
        if(fw_header_valid(h,row[2])) {
            row[3]|=UNIT_IMAGE;
            memcpy(row+4,h+12,4);
        }
    }
#endif
}

/* Called in foreground, after removing a validated frame from the RX queue.
 * Discovery is best effort. Leave space for normal actions and never request ACK. */
uint8_t wmv_discovery_reply(const wmv_message *m)
{
    uint8_t data[4+SCAN_RECORD+1],length=4+SCAN_RECORD;
    if(m->cmd!=WMV_DISCOVER && m->cmd!=WMV_QUERY_VERSION && m->cmd!=WMV_GROUP_PROBE) return 0;
    if(!m->to_addr && !m->flags && m->length==4 && fw_get(m->data) &&
       m->from_addr && m->from_addr!=bus_get_address() && m->from_addr<bus_get_device_count() &&
       bus_allowed_to_send() && bus_tx_available()>1) {
        memcpy(data,m->data,4);
        wmv_identity(data+4);
#if defined(OPENASC_PASSIVE_HOLD) || defined(OPENASC_FINNPA_HOLD)
        if(m->cmd==WMV_GROUP_PROBE && (data[7]&UNIT_HOLD)) data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED;
#elif defined(OPENASC_GATEWAY) || defined(OPENASC_GENERAL_IO)
        if(m->cmd==WMV_GROUP_PROBE) {
            data[7]|=UNIT_GROUP_HOLD|UNIT_GROUP_EXTENDED;
#ifdef OPENASC_GENERAL_IO
            if(boot_group_installed(data[6])) data[7]|=UNIT_GROUP_LOADER;
#if OPENASC_GENERAL_IO==FW_DRIVER_V2
            if(data[4]==1 && (data[7]&UNIT_MASTER) && bus_get_device_count()==DEF_NR_DEVICES &&
               boot_master_installed()) data[7]|=UNIT_GROUP_MASTER;
#endif
#endif
        }
#endif
        if(m->cmd==WMV_QUERY_VERSION) data[length++]=wmv_compat_revision(data[5],data[6]);
        bus_add_tx_message(bus_get_address(),m->from_addr,0,WMV_UNIT_INFO,length,data);
    }
    return 1;
}
