/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_UPDATE_FRAMES_H
#define OPENASC_UPDATE_FRAMES_H
#include "protocol.h"
#include "update_hold.h"
#include "../bootloader/protocol.h"
static inline uint32_t gi_crc(const wmv_message *m)
{
    uint8_t bytes[14]={m->from_addr,m->to_addr,m->cmd};
    memcpy(bytes+3,m->data,m->length-4);
    return fw_crc(bytes,m->length-1);
}
static inline uint8_t gi_control_valid(const wmv_message *m)
{
    return !m->flags && m->length==10 && m->data[0]==FW_VERSION &&
           fw_get(m->data+2) && gi_crc(m)==fw_get(m->data+6);
}
static inline void gi_reply(wmv_message *reply,wmv_update_scope id,uint8_t command,uint8_t profile)
{
    reply->from_addr=id.target; reply->to_addr=id.gateway; reply->flags=0;
    reply->cmd=command; reply->length=10;
    reply->data[0]=FW_VERSION; reply->data[1]=profile;
    fw_put(reply->data+2,id.session); fw_put(reply->data+6,gi_crc(reply));
}
static inline void wmv_control(wmv_message *m,wmv_update_scope id,uint8_t to,uint8_t cmd,uint8_t value)
{
    id.target=id.gateway; id.gateway=to;
    gi_reply(m,id,cmd,value);
}
/* The bootloader commits the manifest last. Read its identity again from
 * the running application before permitting any relay restoration. */
static inline void gi_app_ready(wmv_message *m,wmv_update_scope id,const uint8_t *header)
{
    uint32_t size=fw_get(header+8);
    m->from_addr=id.target; m->to_addr=id.gateway; m->cmd=WMV_APP_READY;
    m->length=15; m->flags=0;
    fw_put(m->data,id.session); m->data[4]=header[5];
    m->data[5]=size>>1; m->data[6]=size>>9;
    fw_put(m->data+7,fw_get(header+12));
    fw_put(m->data+11,gi_crc(m));
}
#endif
