/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_GATEWAY_H
#define OPENASC_GATEWAY_H
#include "../bootloader/gateway_protocol.h"
#include "../wmv_bus/update_frames.h"

/* Hardware adapter supplies these operations. No serial or flash waits in
 * the state machine. Only one 32-byte USB block needs to be held in RAM. */
enum { GW_CLEAR=0, GW_LOCKED=1, GW_ARMED=2, GW_RELEASING=3, GW_CANCELLING=4 };
typedef struct {
    wmv_update_scope id;
    uint32_t identity;
    uint8_t checkpoint;
} gw_record;
typedef struct {
    gw_record saved;
    uint32_t size,crc,confirmed,required,last_usb,last_progress,next_tx,next_hold,repeat,page_crc;
    /* Address masks, independent of the station roster's order. running
     * contains targets already proven up to date during interrupted RUN. */
    uint32_t targets,pending,running;
    uint16_t chunk;
    uint8_t roster[GW_ROSTER],count,profile,phase,error,detail,part,retries,attempts,recovering,highest,isolated;
    uint8_t block[GW_BLOCK];
} gw_state;

uint8_t gw_persist(const gw_record *record);
uint8_t gw_local_safe(void);
uint8_t gw_idle(void);
uint8_t gw_send(const wmv_message *message);
uint8_t gw_unlisted(const uint8_t *roster,uint8_t count);
static inline uint8_t gw_probing(const gw_state *g)
{
    return g->phase==GW_HOLD && !g->saved.checkpoint;
}
void gw_poll(gw_state *g,uint32_t now,uint8_t slots);
void gw_receive(gw_state *g,const wmv_message *message,uint32_t now);
void gw_request(gw_state *g,uint8_t address,uint8_t slots,uint32_t now,const uint8_t *data,
                uint8_t length,uint8_t response[GW_REPLY]);
#endif
