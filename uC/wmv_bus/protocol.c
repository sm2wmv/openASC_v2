/* SPDX-License-Identifier: GPL-3.0-or-later
 * Derived from the WMV wire contract by Mikael Larsmark, SM2WMV.
 * Fixed storage, explicit parser states, no heap, hardware, waits or callbacks.
 */
#include "protocol.h"
#include "../relay_commands.h"
#if defined(WMV_UPDATE_PROTOTYPE) || defined(OPENASC_WMV_BOOT)
#include "update_hold.h"
#include "../bootloader/gateway_protocol.h"
#endif
#if defined(OPENASC_WMV_BOOT) && OPENASC_GENERAL_IO==FW_DRIVER_V2
#define WMV_DRIVER_BOOT
#endif
#ifdef WMV_UPDATE_PROTOTYPE
#include "bus_commands.h"
#endif
#include <string.h>
enum { RX_DISCARD = 2 };

#if BUS_TX_QUEUE_SIZE < 1 || BUS_TX_QUEUE_SIZE > 127 || BUS_RX_QUEUE_SIZE < 1 || BUS_RX_QUEUE_SIZE > 127
#error WMV queue capacities must be between 1 and 127
#endif
#define INC(value) do { if ((value) != UINT16_MAX) ++(value); } while (0)
enum { TX_SYNC = 1, TX_REPLY, TX_RELIABLE, TX_UNRELIABLE };
static void add_reply(wmv_bus *b, const wmv_message *request, uint8_t command);
void wmv_record_failure(wmv_bus *b, uint8_t reason, uint8_t address, uint8_t command, uint8_t attempts)
{
    if (!b || b->failure.reason) return;
    b->failure.reason=reason; b->failure.address=address;
    b->failure.command=command; b->failure.attempts=attempts;
}

static uint8_t next(uint8_t head, uint8_t capacity)
{
    return (uint8_t)(head + 1U == capacity ? 0U : head + 1U);
}
static uint8_t tail(uint8_t head, uint8_t count, uint8_t capacity)
{
    uint8_t index = (uint8_t)(head + count);
    return index >= capacity ? (uint8_t)(index - capacity) : index;
}
static uint8_t valid(const wmv_message *m)
{
    if (!m || !m->from_addr || m->length > WMV_PAYLOAD_MAX) return 0;
#ifdef OPENASC_WMV_V2
    if(m->from_addr==255 || m->to_addr==255) return 0;
#endif
    switch (m->cmd) {
    case WMV_SYNC: return !m->to_addr && !m->flags && m->length == 1 && m->data[0];
#ifdef OPENASC_WMV_V2
    case WMV_ACK: return m->to_addr && !(m->flags&WMV_ACK_REQUEST) && m->length==2;
    case WMV_NACK: return m->to_addr && !(m->flags&WMV_ACK_REQUEST) && m->length==3;
    case WMV_SEQUENCE_OPEN:
        /* An early WMV2 node must not auto-ACK an unsupported OPEN. */
        return m->to_addr && !(m->flags&WMV_ACK_REQUEST) &&
               (m->flags&WMV_SEQUENCE_MASK) && !m->length;
#else
    case WMV_ACK: return m->to_addr && !m->flags && m->length == 0;
    case WMV_NACK: return m->to_addr && !m->flags && m->length == 1;
#endif
    case 0x02: /* PING needs a device type. */
        if(!m->length) return 0;
        break;
    default: break;
    }
#ifdef OPENASC_WMV_V2
    /* Only reliable unicast carries a transaction number. Never accept
     * an earlier unnumbered command as a fresh operation. */
    return !m->flags || (m->to_addr && (m->flags&WMV_ACK_REQUEST) &&
                         (m->flags&WMV_SEQUENCE_MASK));
#else
    return 1;
#endif
}
wmv_sum_t wmv_checksum(const wmv_message *m)
{
#ifdef OPENASC_WMV_V2
    uint16_t crc=0xffffu;
    uint8_t i;
    if(!m || m->length>WMV_PAYLOAD_MAX) return 0;
    crc=wmv_crc_byte(crc,m->from_addr); crc=wmv_crc_byte(crc,m->to_addr);
    crc=wmv_crc_byte(crc,m->flags); crc=wmv_crc_byte(crc,m->cmd); crc=wmv_crc_byte(crc,m->length);
    for(i=0;i<m->length;i++) crc=wmv_crc_byte(crc,m->data[i]);
    return crc;
#else
    uint8_t result, i;
    if (!m || m->length > WMV_PAYLOAD_MAX) return 0;
    result = (uint8_t)(m->from_addr + m->to_addr + m->flags + m->cmd + m->length);
    for (i = 0; i < m->length; ++i) result = (uint8_t)(result + m->data[i]);
    return result;
#endif
}
static uint8_t encode_frame(const wmv_message *m,uint8_t *out,wmv_sum_t crc)
{
#ifdef OPENASC_WMV_V2
    {
        out[0]=0xfe; out[1]=0xfc; out[2]=m->from_addr; out[3]=m->to_addr;
        out[4]=m->flags; out[5]=m->cmd; out[6]=m->length;
        memcpy(out+7,m->data,m->length);
        out[7+m->length]=crc; out[8+m->length]=crc>>8;
        out[9+m->length]=0xfd;
        return 10+m->length;
    }
#else
    out[0] = out[1] = 0xfe;
    out[2] = m->from_addr; out[3] = m->to_addr; out[4] = crc;
    out[5] = m->flags; out[6] = m->cmd; out[7] = m->length;
    memcpy(out + 8, m->data, m->length);
    out[8 + m->length] = 0xfd;
    return (uint8_t)(9 + m->length);
#endif
}
uint8_t wmv_encode(const wmv_message *m,uint8_t out[WMV_FRAME_MAX])
{
    if(!out || !valid(m)) return 0;
    return encode_frame(m,out,wmv_checksum(m));
}
static void reset_rx(wmv_bus *b, uint8_t busy)
{
    b->position = b->preamble = b->checksum = b->receiving = 0;
    b->occupied = busy;
#ifdef OPENASC_WMV_V2
    b->sync_ready=0;
#ifdef WMV_DRIVER_BOOT
    /* After TXC only the in-progress echo may finish. A fresh preamble,
     * malformed byte or UART fault closes the window. */
    if(b->master && !b->transmitting) b->active_command=0;
#endif
#endif
    memset(&b->incoming, 0, sizeof b->incoming);
}
#ifdef WMV_TRANSACTIONS
/* One stop-and-wait head per sender, with independent numbers in each
 * direction for each peer. Never evict a live entry to admit a retry. */
static uint8_t peer_index(const wmv_bus *b,uint8_t address)
{
    uint8_t i;
    for(i=0;i<b->peer_count;i++) if(b->peers[i].address==address) break;
    return i;
}
static wmv_peer *peer_for(wmv_bus *b,uint8_t address,uint8_t create)
{
    uint8_t i=peer_index(b,address);
    if(i==b->peer_count) {
        if(!create || i==WMV_SEQUENCE_PEERS) return NULL;
        b->peers[i].address=address; /* wmv_init zeroes the whole table. */
        ++b->peer_count;
    }
    return &b->peers[i];
}
static uint8_t next_flags(uint8_t previous)
{
    uint8_t sequence=(uint8_t)((previous&WMV_SEQUENCE_MASK)+2u);
    return (sequence ? sequence : 2u)|WMV_ACK_REQUEST;
}
uint8_t wmv_next_flags(const wmv_bus *b,uint8_t destination)
{
    uint8_t i=peer_index(b,destination);
    return next_flags(i<b->peer_count ? b->peers[i].tx : 0);
}
static void remember(wmv_peer *peer,const wmv_message *m)
{
    peer->rx=m->flags;
    peer->crc=m->checksum;
}
static void discard_received(wmv_bus *b,const wmv_message *m)
{
    wmv_peer *peer;
    if(!(m->flags&WMV_ACK_REQUEST)) return;
    peer=peer_for(b,m->from_addr,0);
    /* A dropped queue entry can no longer justify a duplicate ACK. A
     * pending driver command has no ACK yet, but its retry must not revive
     * discarded work either. Preserve newer OPENs and consumed commands. */
    if(peer && ((peer->rx==m->flags && peer->crc==m->checksum) ||
       (b->defer_critical_ack && wmv_is_critical(m->cmd)))) peer->rx=0;
}
static void abandon_request(wmv_bus *b,const wmv_message *m)
{
    /* A cancelled queue entry used a number the receiver may never see.
     * Reopen before sending the next command, even across a full wrap. */
    if(m->flags&WMV_ACK_REQUEST) {
        wmv_peer *peer=peer_for(b,m->to_addr,0);
        if(peer) peer->tx&=WMV_SEQUENCE_MASK;
    }
}
static void reset_exchange(wmv_bus *b)
{
    b->opening=b->reopened=0;
}
#endif
static void drop_tx(wmv_bus *b)
{
    if (b->tx_count) {
        b->tx_head = next(b->tx_head, BUS_TX_QUEUE_SIZE);
        --b->tx_count;
    }
    b->waiting_ack = b->retry_due = b->attempts = b->wraps = 0;
#ifdef WMV_TRANSACTIONS
    reset_exchange(b);
#endif
}
uint8_t wmv_cancel_tx_head(wmv_bus *b)
{
    if(!b || b->transmitting || !b->tx_count) return 0;
#ifdef WMV_TRANSACTIONS
    abandon_request(b,&b->tx[b->tx_head]);
#endif
    drop_tx(b);
    return 1;
}
static void unsynchronize(wmv_bus *b)
{
#ifdef WMV_TRANSACTIONS
    uint8_t index=b->rx_head,count=b->rx_count;
    while(count--) {
        discard_received(b,&b->rx[index]);
        index=next(index,BUS_RX_QUEUE_SIZE);
    }
#endif
    if (b->synchronized) {
        INC(b->stats.sync_losses);
        b->faults |= WMV_FAULT_SYNC;
    }
    if (wmv_critical_pending(b)) b->critical_failed=1;
    if (b->tx_count) {
        const wmv_message *m=&b->tx[b->tx_head];
#ifdef WMV_TRANSACTIONS
        uint8_t i;
        for(i=0;i<b->peer_count;i++) b->peers[i].tx&=WMV_SEQUENCE_MASK;
#endif
        wmv_record_failure(b,WMV_FAILURE_UNSYNCHRONIZED,m->to_addr,m->cmd,b->attempts);
        b->faults |= WMV_FAULT_DELIVERY;
    }
    b->synchronized = b->slot_active = 0;
    b->tx_count = b->rx_count = b->reply_count = 0;
    b->waiting_ack = b->retry_due = b->attempts = b->wraps = 0;
    b->sync_age = 0;
#ifdef WMV_TRANSACTIONS
    reset_exchange(b); /* Keep consumed IDs across a temporary SYNC loss. */
#endif
    b->sync_pending = b->force_sync = b->master;
}
uint8_t wmv_init(wmv_bus *b, uint8_t address, uint8_t master, uint8_t count)
{
    if (!b) return 0;
    memset(b, 0, sizeof *b);
    if (!address || (master && (!count || address >= count))) return 0;
    b->address = address; b->master = master != 0;
    b->device_count = master ? count : 0;
    b->sync_pending = b->force_sync = b->master;
    b->idle_ticks = 5;
    return 1;
}
#ifdef WMV_UPDATE_PROTOTYPE
static uint8_t safety_release(const wmv_message *m)
{
    return m->to_addr && ((m->cmd==BUS_CMD_ROTATOR_STOP && m->length==1) ||
        (m->cmd==BUS_CMD_SET_PTT_STATUS && m->length==2 && !m->data[0] && !m->data[1]));
}
#endif
#if defined(WMV_TRANSACTIONS) || defined(WMV_UPDATE_PROTOTYPE)
/* A zero limit enters maintenance. Otherwise keep traffic for addresses
 * still included by a smaller SYNC, including unrelated safety releases. */
static uint8_t keep_message(const wmv_message *m,uint8_t limit)
{
#ifdef WMV_UPDATE_PROTOTYPE
    if(!limit) return safety_release(m);
#endif
    return m->from_addr<limit && m->to_addr<limit;
}
static uint8_t prune_messages(wmv_bus *b,uint8_t outgoing,uint8_t limit)
{
    wmv_message *queue=outgoing ? b->tx : b->rx;
    uint8_t head=outgoing ? b->tx_head : b->rx_head;
    uint8_t count=outgoing ? b->tx_count : b->rx_count;
    uint8_t capacity=outgoing ? BUS_TX_QUEUE_SIZE : BUS_RX_QUEUE_SIZE;
    uint8_t out=head,kept=0;
    while(count--) {
        if(keep_message(&queue[head],limit)) {
            if(out!=head) {
                queue[out]=queue[head];
#ifdef WMV_TRANSACTIONS
                if(!outgoing) b->rx_ttl[out]=b->rx_ttl[head];
#endif
            }
            out=next(out,capacity);
            ++kept;
        } else if(outgoing) {
#ifdef WMV_TRANSACTIONS
            const wmv_message *m=&queue[head];
            if(limit) {
                if(wmv_is_critical(m->cmd)) b->critical_failed=1;
                wmv_record_failure(b,WMV_FAILURE_UNSYNCHRONIZED,m->to_addr,m->cmd,
                                   head==b->tx_head ? b->attempts : 0);
                b->faults|=WMV_FAULT_DELIVERY;
            }
            abandon_request(b,m);
#endif
            /* Keep an in-flight head's attempts and OPEN state if retained.
             * A lost ACK must never become a first attempt after pruning. */
            if(head==b->tx_head) {
                b->waiting_ack=b->retry_due=b->attempts=b->wraps=b->tx_kind=0;
#ifdef WMV_TRANSACTIONS
                reset_exchange(b);
#endif
            }
        }
#ifdef WMV_TRANSACTIONS
        else discard_received(b,&queue[head]);
#endif
        head=next(head,capacity);
    }
    return kept;
}
#endif
#ifdef WMV_TRANSACTIONS
static void shrink_slots(wmv_bus *b,uint8_t limit)
{
    uint8_t i=b->reply_head,out=i,count=b->reply_count;
    b->tx_count=prune_messages(b,1,limit);
    b->rx_count=prune_messages(b,0,limit);
    while(count--) {
        if(b->replies[i].peer<limit) {
            if(out!=i) b->replies[out]=b->replies[i];
            out=next(out,WMV_REPLY_CAPACITY);
        } else --b->reply_count;
        i=next(i,WMV_REPLY_CAPACITY);
    }
}
#endif
#ifdef WMV_UPDATE_PROTOTYPE
uint8_t wmv_hold_begin(wmv_bus *b,wmv_update_scope id)
{
    if(!b || !id.session || !id.gateway || id.gateway==255 || !id.target ||
       id.gateway==id.target) return 0;
    if(b->hold.session) return wmv_same_update(b->hold,id);
    b->hold=id;
    /* Finish bytes already in flight. Drop old actions and pending retries,
     * retaining only addressed STOP and PTT release, in order. The actuator
     * must independently stop before it can confirm the hold. */
    if(wmv_critical_pending(b)) b->critical_failed=1;
    b->tx_count=prune_messages(b,1,0);
    b->rx_count=prune_messages(b,0,0);
    b->reply_count=0;
    return 1;
}

uint8_t wmv_hold_end(wmv_bus *b,wmv_update_scope id)
{
    if(!b || !wmv_same_update(b->hold,id) || !b->synchronized || b->occupied ||
       b->transmitting || b->tx_count || b->rx_count || b->reply_count) return 0;
    memset(&b->hold,0,sizeof b->hold);
    return 1;
}

/* Membership is checked separately by the gateway and by each admitted
 * target. A group never uses the broadcast address for a boot command. */
static uint8_t update_endpoint(const wmv_update_scope *id,uint8_t address)
{
    return id->target==GW_GROUP_TARGET ? address>=1 && address<=31 && address!=id->gateway :
                                       address==id->target;
}
uint8_t wmv_hold_permitted(const wmv_bus *b,const wmv_message *m)
{
    const wmv_update_scope *id=&b->hold;
    uint8_t i;
    if(!id->session) return 1;
    switch(m->cmd) {
    case WMV_SYNC: case WMV_ACK: case WMV_NACK: return 1;
#ifdef WMV_TRANSACTIONS
    case WMV_SEQUENCE_OPEN: return 1; /* Transport only. Data still passes the hold filter. */
#endif
    case BUS_CMD_PING:
    case BUS_CMD_ROTATOR_STATUS_UPDATE: case BUS_CMD_ROTATOR_ERROR:
    case BUS_CMD_AMPLIFIER_ERROR: case BUS_CMD_POWERMETER_STATUS:
        return !m->flags && m->length;
    case BUS_CMD_AMPLIFIER_GET_STATUS:
        /* Reports share the command ID with one-byte status requests. */
#ifdef WMV_TRANSACTIONS
        if(m->length==7) return m->to_addr && (m->flags&WMV_ACK_REQUEST) &&
            (m->flags&WMV_SEQUENCE_MASK) && m->data[6] && !(m->data[6]&WMV_ACK_REQUEST);
#endif
        return m->length==5 || m->length==6;
    case BUS_CMD_SET_PTT_STATUS: case BUS_CMD_ROTATOR_STOP: return safety_release(m);
    case WMV_IDENTIFY: case WMV_IDENTIFIED:
    case WMV_ENTER_BOOT: case WMV_RUN_IMAGE: case WMV_BOOT_READY:
        if(m->flags || m->length!=10 || m->data[0]!=1) return 0;
        for(i=0;i<4;++i) if(m->data[i+2]!=(uint8_t)(id->session>>(8u*i))) return 0;
        if(m->cmd==WMV_BOOT_READY || m->cmd==WMV_IDENTIFIED)
            return update_endpoint(id,m->from_addr) && m->to_addr==id->gateway;
        return m->from_addr==id->gateway && update_endpoint(id,m->to_addr);
    case WMV_BEGIN_IMAGE: case WMV_FINISH_IMAGE: case WMV_IMAGE_RESULT: case WMV_APP_READY:
        if(m->flags || m->length!=15) return 0;
        for(i=0;i<4;++i) if(m->data[i]!=(uint8_t)(id->session>>(8u*i))) return 0;
        if(m->cmd==WMV_IMAGE_RESULT || m->cmd==WMV_APP_READY)
            return update_endpoint(id,m->from_addr) && m->to_addr==id->gateway;
        return m->from_addr==id->gateway && update_endpoint(id,m->to_addr);
    case WMV_FRAGMENT: case WMV_COMMIT_PAGE: case WMV_PAGE_RESULT: case WMV_RESTORE_DATA:
        if(m->length<4) return 0;
        for(i=0;i<4;++i) if(m->data[i]!=(uint8_t)(id->session>>(8u*i))) return 0;
        if(m->cmd==WMV_RESTORE_DATA)
            return m->to_addr==id->target && m->length>=9 && (m->flags&WMV_ACK_REQUEST);
        if(m->flags) return 0;
        if(m->cmd==WMV_PAGE_RESULT)
            return update_endpoint(id,m->from_addr) && m->to_addr==id->gateway && m->length==15;
        return m->from_addr==id->gateway && m->to_addr==(id->target==GW_GROUP_TARGET ? 0 : id->target) &&
               m->length==(m->cmd==WMV_FRAGMENT ? 15 : 14);
    case WMV_HOLD_ALL: case WMV_HELD: case WMV_RESTORE: case WMV_REPLAYED:
    case WMV_RELEASE_ALL: case WMV_CANCEL_HOLD: case WMV_RELEASED:
        if(m->flags || m->length!=(m->cmd==WMV_HOLD_ALL && id->target==GW_GROUP_TARGET ? 14 : 10) ||
           m->data[0]!=1 || m->data[1]!=id->target) return 0;
        for(i=0;i<4;++i) if(m->data[i+2]!=(uint8_t)(id->session>>(8u*i))) return 0;
        if(m->cmd==WMV_HELD || m->cmd==WMV_REPLAYED || m->cmd==WMV_RELEASED) return m->to_addr==id->gateway;
        return m->from_addr==id->gateway && !m->to_addr;
    default: return 0; /* Includes ASCII, transparent and unknown extensions. */
    }
}
#endif
void wmv_prepare(wmv_message *m)
{
    if(!m->to_addr) m->flags&=(uint8_t)~WMV_ACK_REQUEST;
    m->checksum=wmv_checksum(m);
}
wmv_result wmv_send(wmv_bus *b, const wmv_message *m)
{
    wmv_message ready;
    if(!b || !m) return WMV_INVALID;
    ready=*m;
#ifdef WMV_TRANSACTIONS
    if(ready.to_addr && (ready.flags&WMV_ACK_REQUEST))
        ready.flags=wmv_next_flags(b,ready.to_addr);
#endif
    wmv_prepare(&ready);
    return wmv_submit(b,&ready);
}
wmv_result wmv_submit(wmv_bus *b, const wmv_message *m)
{
    wmv_message *entry;
    if (!b || !valid(m) || m->from_addr != b->address) return WMV_INVALID;
#ifdef WMV_UPDATE_PROTOTYPE
    if(!wmv_hold_permitted(b,m)) return WMV_BLOCKED;
#endif
    if (m->cmd == WMV_SYNC) {
        if (!b->master || m->data[0] != b->device_count) return WMV_INVALID;
        b->sync_pending = 1;
        return WMV_OK;
    }
    if (!b->synchronized || b->address >= b->device_count) return WMV_UNSYNCHRONIZED;
#ifdef OPENASC_WMV_V2
    if(m->to_addr>=b->device_count) return WMV_INVALID;
#endif
    if (b->tx_count == BUS_TX_QUEUE_SIZE) return WMV_FULL;
#ifdef WMV_TRANSACTIONS
    if(m->cmd==WMV_SEQUENCE_OPEN || m->cmd==WMV_ACK || m->cmd==WMV_NACK) return WMV_INVALID;
    if(m->flags&WMV_ACK_REQUEST) {
        wmv_peer *peer=peer_for(b,m->to_addr,1);
        if(!peer) return WMV_FULL;
        if(m->flags!=next_flags(peer->tx)) return WMV_INVALID;
        peer->tx=(peer->tx&1u)|(m->flags&WMV_SEQUENCE_MASK);
    }
#endif
    entry = &b->tx[tail(b->tx_head, b->tx_count, BUS_TX_QUEUE_SIZE)];
    *entry = *m;
    ++b->tx_count;
    return WMV_OK;
}
uint8_t wmv_peek(const wmv_bus *b, wmv_message *m)
{
    if (!b || !m || !b->rx_count) return 0;
    *m = b->rx[b->rx_head];
    return 1;
}
uint8_t wmv_consume(wmv_bus *b, const wmv_message *m)
{
    if (!b || !m || !b->rx_count || memcmp(m,&b->rx[b->rx_head],sizeof *m)) return 0;
    if (b->defer_critical_ack && m->to_addr && (m->flags&WMV_ACK_REQUEST) && wmv_is_critical(m->cmd)) {
        if (b->reply_count==WMV_REPLY_CAPACITY) return 0;
#ifdef WMV_TRANSACTIONS
        if(b->rx_ttl[b->rx_head]==1) return 0;
        if(m->flags&WMV_SEQUENCE_MASK) {
            wmv_peer *peer=peer_for(b,m->from_addr,0);
            if(!peer) return 0;
            remember(peer,m);
        }
#endif
        add_reply(b,m,WMV_ACK);
    }
    b->rx_head = next(b->rx_head, BUS_RX_QUEUE_SIZE);
    --b->rx_count;
    return 1;
}
uint8_t wmv_receive(wmv_bus *b, wmv_message *m)
{ return wmv_peek(b,m) && wmv_consume(b,m); }
static uint8_t sync_candidate(const wmv_message *m)
{
    return m->from_addr && !m->to_addr && !m->flags && m->cmd == WMV_SYNC && m->length == 1;
}
static void add_reply(wmv_bus *b, const wmv_message *request, uint8_t command)
{
    wmv_reply *reply;
    if (b->reply_count == WMV_REPLY_CAPACITY) { INC(b->stats.reply_full); return; }
    reply = &b->replies[tail(b->reply_head, b->reply_count, WMV_REPLY_CAPACITY)];
    reply->peer = request->from_addr; reply->command = command; reply->error = 0;
#ifdef OPENASC_WMV_V2
    reply->request_crc=request->checksum;
    reply->sequence=request->cmd==WMV_SEQUENCE_OPEN ? 0 : request->flags&WMV_SEQUENCE_MASK;
    if(command==WMV_NACK) reply->error=WMV_NEED_OPEN;
#endif
    ++b->reply_count;
}
static void failed_ack(wmv_bus *b)
{
    if(b->tx_count) {
        const wmv_message *m=&b->tx[b->tx_head];
        wmv_record_failure(b,WMV_FAILURE_ACK,m->to_addr,m->cmd,b->attempts);
        if(wmv_is_critical(m->cmd)) b->critical_failed=1;
#ifdef WMV_TRANSACTIONS
        abandon_request(b,m);
#endif
    }
    INC(b->stats.exhausted);
    b->faults|=WMV_FAULT_DELIVERY;
    drop_tx(b);
}
#ifdef WMV_TRANSACTIONS
static void accept_reply(wmv_bus *b,const wmv_message *m)
{
    const wmv_message *head;
    wmv_peer *peer;
    uint16_t crc=m->data[0]|((uint16_t)m->data[1]<<8);
    if(!b->waiting_ack || !b->tx_count) return;
    head=&b->tx[b->tx_head];
    if(head->to_addr!=m->from_addr) return;
    if(b->opening) {
        /* OPEN has its own CRC and a reserved sequence-zero ACK. It can
         * never acknowledge the application command waiting behind it. */
        if(m->flags || crc!=b->open_crc || m->cmd!=WMV_ACK) return;
        peer=peer_for(b,m->from_addr,0);
        if(!peer) return;
        peer->tx|=1u;
        b->opening=b->waiting_ack=b->retry_due=b->attempts=b->wraps=0;
        return;
    }
    if(m->flags!=(head->flags&WMV_SEQUENCE_MASK) || crc!=head->checksum) return;
    if(m->cmd==WMV_ACK) {
#ifdef WMV_UPDATE_PROTOTYPE
        /* There can be discarded numbers between retained releases, even
         * when the current release finished an OPEN after entering hold. */
        if(b->hold.session && safety_release(head)) abandon_request(b,head);
#endif
        drop_tx(b);
        return;
    }
    if(m->data[2]!=WMV_NEED_OPEN) { b->retry_due=1; return; }
    /* A first-attempt refusal proves that this command was never admitted.
     * On a retry the receiver may have rebooted AFTER acting. Fail closed. */
    peer=peer_for(b,m->from_addr,0);
    if(!peer || b->attempts!=1 || b->reopened) { failed_ack(b); return; }
    peer->tx&=WMV_SEQUENCE_MASK;
    b->reopened=1;
    b->waiting_ack=b->retry_due=b->attempts=b->wraps=0;
}
static uint8_t pending_driver_action(const wmv_bus *b,uint8_t source)
{
    uint8_t i,index=b->rx_head;
    if(b->defer_critical_ack) for(i=0;i<b->rx_count;i++) {
        const wmv_message *q=&b->rx[index];
        if(q->from_addr==source && (q->flags&WMV_ACK_REQUEST) &&
           wmv_is_critical(q->cmd)) return 1;
        index=next(index,BUS_RX_QUEUE_SIZE);
    }
    return 0;
}
static void open_sequence(wmv_bus *b,const wmv_message *m)
{
    wmv_peer *peer;
    if(pending_driver_action(b,m->from_addr)) return;
    if(b->reply_count==WMV_REPLY_CAPACITY) { INC(b->stats.reply_full); return; }
    peer=peer_for(b,m->from_addr,1);
    if(!peer) { INC(b->stats.rx_full); return; }
    peer->rx=m->flags&WMV_SEQUENCE_MASK;
    add_reply(b,m,WMV_ACK);
}
/* Called before allocating RX storage. The last accepted command remains
 * repeatable as an ACK even when the foreground queue is full. */
static wmv_peer *new_request(wmv_bus *b,const wmv_message *m)
{
    wmv_peer *peer=peer_for(b,m->from_addr,0);
    if(peer && peer->rx==m->flags) {
        if(peer->crc==m->checksum) add_reply(b,m,WMV_ACK);
        else INC(b->stats.malformed);
        return NULL;
    }
    /* Retransmissions while PTT is held, even with conflicting data,
     * must neither enter the queue twice nor produce an early ACK. */
    if(pending_driver_action(b,m->from_addr)) return NULL;
    if(!peer || !peer->rx || m->flags!=((peer->rx&1u) ?
       next_flags(peer->rx) : (peer->rx|WMV_ACK_REQUEST))) {
        add_reply(b,m,WMV_NACK);
        return NULL;
    }
    return peer;
}
#endif
static void accept_frame(wmv_bus *b)
{
    const wmv_message *m = &b->incoming;
#ifdef OPENASC_WMV_BOOT
    /* Bus loader. Single foreground mailbox. Never ACK an ordinary
     * command while application flash is unavailable. The page protocol
     * retries a missing response and tolerates a dropped fragment. */
    if(b->checksum==m->checksum && m->from_addr && !m->flags) {
        if(sync_candidate(m)) {
#ifdef WMV_DRIVER_BOOT
            b->active_command=0; /* Verified complete echo, including FD. */
#endif
            b->device_count=m->data[0]; b->sync_age=0;
            b->synchronized=b->device_count>b->address && b->device_count>b->active_address;
            if(!b->synchronized) b->tx_count=b->rx_count=0;
        } else if(!b->transmitting && b->synchronized &&
                  (m->to_addr==b->address || (!m->to_addr &&
                   (m->cmd==WMV_FRAGMENT || m->cmd==WMV_COMMIT_PAGE))) &&
                  !b->rx_count && m->from_addr==b->active_address) {
            b->rx[0]=*m;
            b->rx_count=1;
        }
    }
#else
    uint8_t addressed = !b->transmitting && m->from_addr && m->from_addr != b->address &&
        (!m->to_addr || m->to_addr == b->address);
#ifdef OPENASC_RS232_BENCH
    /* The bare adapter only consumes broadcasts. Never ACK a directed move. */
    if(m->to_addr) addressed=0;
#endif
#ifdef WMV_UPDATE_PROTOTYPE
    /* Reject before queue insertion and before generating a legacy ACK. */
    if(!wmv_hold_permitted(b,m)) { reset_rx(b,0); return; }
#endif
    if (b->checksum != m->checksum) {
        INC(b->stats.bad_checksum);
        if (addressed && m->to_addr && m->cmd != WMV_SYNC) add_reply(b, m, WMV_NACK);
    } else if (!valid(m)) {
        INC(b->stats.malformed);
    } else if (sync_candidate(m)) {
        /* Even the master must receive its own physical echo. */
#ifdef WMV_TRANSACTIONS
        /* A valid SYNC can remove our slot. Drop outstanding work now,
         * since later SYNCs would otherwise keep it alive indefinitely. */
        if(b->address>=m->data[0]) unsynchronize(b);
        else if(m->data[0]<b->device_count) shrink_slots(b,m->data[0]);
        b->synchronized = b->address<m->data[0];
#else
        b->synchronized = 1;
#endif
        b->device_count = m->data[0]; b->sync_age = 0;
        INC(b->stats.rx_frames);
    } else if (addressed
#ifdef OPENASC_WMV_V2
               && b->synchronized && b->address<b->device_count && m->from_addr<b->device_count
#endif
    ) {
        INC(b->stats.rx_frames);
        if (m->cmd == WMV_ACK || m->cmd == WMV_NACK) {
#ifdef WMV_TRANSACTIONS
            accept_reply(b,m);
        } else if(m->cmd==WMV_SEQUENCE_OPEN) {
            open_sequence(b,m);
#else
            if (b->waiting_ack && b->tx_count && b->tx[b->tx_head].to_addr == m->from_addr) {
                if (m->cmd == WMV_ACK) drop_tx(b);
                else b->retry_due = 1;
            }
#endif
        } else {
            uint8_t acknowledge = m->to_addr && (m->flags & WMV_ACK_REQUEST);
            uint8_t deferred = acknowledge && b->defer_critical_ack && wmv_is_critical(m->cmd);
#ifdef WMV_TRANSACTIONS
            wmv_peer *peer=NULL;
            if(acknowledge && !(peer=new_request(b,m))) { reset_rx(b,0); return; }
#else
            if (deferred) {
                uint8_t i,index=b->rx_head;
                /* Retries of an interlocked command share its existing queue
                 * entry. Never ACK one before the foreground can apply it. */
                for(i=0;i<b->rx_count;++i) {
                    if(!memcmp(m,&b->rx[index],sizeof *m)) { reset_rx(b,0); return; }
                    index=next(index,BUS_RX_QUEUE_SIZE);
                }
            }
#endif
            /* Reserve delivery AND response storage before acknowledging. */
            if (b->rx_count == BUS_RX_QUEUE_SIZE) INC(b->stats.rx_full);
            else if (acknowledge && !deferred && b->reply_count == WMV_REPLY_CAPACITY) INC(b->stats.reply_full);
            else {
                uint8_t slot=tail(b->rx_head,b->rx_count,BUS_RX_QUEUE_SIZE);
                b->rx[slot]=*m;
#ifdef WMV_TRANSACTIONS
                /* Require a fresh attempt if PTT outlasts two slot rounds.
                 * The sender retries after five. Never commit an expired
                 * request or advance its sequence while it waits. */
                b->rx_ttl[slot]=deferred ? 3 : 0;
#endif
                ++b->rx_count;
                if (acknowledge && !deferred) {
#ifdef WMV_TRANSACTIONS
                    remember(peer,m);
#endif
                    add_reply(b,m,WMV_ACK);
                }
            }
        }
    }
#endif
    reset_rx(b, 0);
}
uint8_t wmv_rx_byte(wmv_bus *b, uint8_t byte)
{
    uint8_t pos, rephase = 0;
    if (!b || !b->address) return 0;
    b->idle_ticks = 0; b->occupied = 1;
#ifdef OPENASC_WMV_V2
    if(!b->receiving) {
        if(b->preamble && byte==0xfc) {
            reset_rx(b,1); b->receiving=1; b->checksum=0xffffu;
        } else b->preamble=byte==0xfe;
        return 0;
    }
    if(b->receiving==RX_DISCARD) {
        if(!--b->discard) reset_rx(b,byte!=0xfd);
        return 0;
    }
    pos=++b->position;
    switch(pos) {
    case 1: b->incoming.from_addr=byte; break;
    case 2: b->incoming.to_addr=byte; break;
    case 3: b->incoming.flags=byte; break;
    case 4: b->incoming.cmd=byte; break;
    case 5:
        if(byte>WMV_PAYLOAD_MAX) {
            INC(b->stats.malformed);
            b->receiving=RX_DISCARD; b->discard=(uint16_t)byte+3u;
            return 0;
        }
        b->incoming.length=byte;
        break;
    default:
        if(pos<=5+b->incoming.length) b->incoming.data[pos-6]=byte;
        else if(pos==6+b->incoming.length) { b->incoming.checksum=byte; return 0; }
        else if(pos==7+b->incoming.length) {
            const wmv_message *m=&b->incoming;
            b->incoming.checksum|=(uint16_t)byte<<8;
            /* Prequalify one character early. The ISR can now use a fixed,
             * short path from reading FD to resetting the slot clock. */
            b->sync_ready=b->checksum==m->checksum && sync_candidate(m) &&
                m->from_addr<m->data[0] && (!b->master ||
                (m->from_addr==b->address && m->data[0]==b->device_count));
#ifdef WMV_DRIVER_BOOT
            /* The AVR adapter rephases before parsing FD. Reject a stale
             * copy even if it matches our address, count and checksum. */
            if(b->master && b->active_command!=WMV_SYNC) b->sync_ready=0;
#endif
            return 0;
        }
        else {
            const wmv_message *m=&b->incoming;
            /* No response to untrusted addresses. Rephase only at a verified
             * end of SYNC, including the master's own physical echo. */
            if(byte!=0xfd) {
                INC(b->stats.malformed); reset_rx(b,1); b->preamble=byte==0xfe;
            } else if(b->checksum!=m->checksum) {
                INC(b->stats.bad_checksum); reset_rx(b,0);
            } else {
                if(sync_candidate(m)) {
                    if(!b->sync_ready) {
                        INC(b->stats.malformed); reset_rx(b,0); return 0;
                    }
                    b->phase=b->slot_active=0; rephase=1;
                }
                accept_frame(b);
            }
            return rephase;
        }
        break;
    }
    b->checksum=wmv_crc_byte(b->checksum,byte);
    return 0;
#else
    if (!b->receiving) {
        if (b->preamble && byte == 0xfe) { reset_rx(b, 1); b->receiving = 1; }
        else b->preamble = byte == 0xfe;
        return 0;
    }
    if(b->receiving==RX_DISCARD) {
        if(b->position) --b->position;
        else { reset_rx(b,byte!=0xfd); b->preamble=byte==0xfe; }
        return 0;
    }
    pos = ++b->position;
    if (pos >= 7 && pos == (uint8_t)(7 + b->incoming.length)) {
        if (byte == 0xfd) accept_frame(b);
        else { INC(b->stats.malformed); reset_rx(b, 1); b->preamble = byte == 0xfe; }
        return 0;
    }
    switch (pos) {
    case 1: b->incoming.from_addr = byte; break;
    case 2: b->incoming.to_addr = byte; break;
    case 3: b->incoming.checksum = byte; return 0;
    case 4: b->incoming.flags = byte; break;
    case 5: b->incoming.cmd = byte; break;
    case 6:
        /* Keep the declared payload opaque after rejecting its length. In
         * particular, embedded SYNC bytes must not rephase this node. */
        if (byte > WMV_PAYLOAD_MAX) {
            INC(b->stats.malformed); b->receiving=RX_DISCARD; b->position=byte; return 0;
        }
        b->incoming.length = byte;
        break;
    default:
        b->incoming.data[pos - 7] = byte;
        if (pos == 7 && sync_candidate(&b->incoming)) {
            /* Legacy nodes phase-lock at this byte, one byte before FD. */
            b->phase = 0; b->slot_active = 0; rephase = 1;
        }
        break;
    }
    b->checksum = (uint8_t)(b->checksum + byte);
    return rephase;
#endif
}
void wmv_rx_error(wmv_bus *b)
{
    if (!b) return;
    INC(b->stats.uart_errors); b->idle_ticks = 0; reset_rx(b, 1);
}
void wmv_tick(wmv_bus *b)
{
    uint16_t lower;
    if (!b || !b->address) return;
#ifdef OPENASC_GATEWAY
    if(b->update_gap) --b->update_gap;
#endif
    if (b->idle_ticks < 5) ++b->idle_ticks;
    if (b->idle_ticks == 5 && b->occupied) reset_rx(b, 0);
#ifdef OPENASC_WMV_BOOT
#ifdef WMV_DRIVER_BOOT
    if(b->master && !b->transmitting && b->active_command==WMV_SYNC && !--b->tx_ticks)
        reset_rx(b,1);
#endif
    if((b->transmitting && ++b->tx_ticks>=100) ||
       (++b->sync_age>=48000u && (!b->master || (!b->transmitting && b->active_command!=WMV_SYNC)))) {
        b->synchronized=b->transmitting=b->tx_count=b->rx_count=0;
        b->sync_age=0;
#ifdef WMV_DRIVER_BOOT
        if(b->master) {
            b->faults|=WMV_FAULT_SYNC;
            b->active_command=b->idle_ticks=0;
            b->sync_pending=b->force_sync=1;
            reset_rx(b,1);
        }
#endif
    }
#else
    if (b->transmitting && ++b->tx_ticks >= 100) wmv_tx_abort(b);
    if (++b->divider == 8) { b->divider = 0; if (b->sync_age < 6000) ++b->sync_age; }
    if (b->sync_age >= 6000 && !b->transmitting) unsynchronize(b);
#endif
#if !defined(OPENASC_WMV_BOOT) || defined(WMV_DRIVER_BOOT)
    if (b->master) {
        if (b->master_age < 32008U) ++b->master_age;
        if (b->master_age >= WMV_SYNC_TICKS) b->sync_pending = 1;
        if (b->master_age >= 32008U) b->force_sync = 1;
#ifdef WMV_DRIVER_BOOT
        /* A missed echo leaves us without a trusted slot. Retry on an
         * idle bus at the normal cadence instead of flooding the wire. */
        if (!b->synchronized && b->sync_pending) b->force_sync=1;
#endif
    }
#endif
    lower = (uint16_t)b->address * 4U + 1U;
    b->slot_active = b->device_count && b->phase >= lower && b->phase < lower + 2U;
    if (b->device_count) {
        /* The legacy wrap tick is part of the on-wire timing contract. */
        if (b->phase >= (uint16_t)b->device_count * 4U) {
            b->phase = 0;
            if (b->waiting_ack && b->wraps < 5 && ++b->wraps == 5) b->retry_due = 1;
#ifdef WMV_TRANSACTIONS
            if(b->defer_critical_ack && b->rx_count) {
                uint8_t i=b->rx_head,n=b->rx_count;
                /* Age all slots, including commands behind a busy head.
                 * Discard only at the head so Timer2 never copies frames. */
                while(n--) {
                    if(b->rx_ttl[i]>1) --b->rx_ttl[i];
                    i=next(i,BUS_RX_QUEUE_SIZE);
                }
                if(b->rx_ttl[b->rx_head]==1) {
                    b->rx_head=next(b->rx_head,BUS_RX_QUEUE_SIZE);
                    --b->rx_count;
                }
            }
#endif
        } else ++b->phase;
    }
}
uint8_t wmv_next_tx(wmv_bus *b, uint8_t out[WMV_FRAME_MAX])
{
    wmv_message control;
    const wmv_message *message;
    uint8_t allowed, length;
    if (!b || !out || !b->address || b->transmitting) return 0;
    if (b->occupied) return 0;
    /* A reply can straddle the timeout tick. Listen until a retry actually
     * starts, and never exhaust the last attempt in the middle of a frame. */
    if (b->retry_due && b->attempts >= 8) {
        failed_ack(b);
        /* The new head must pass its own application policy check before TX. */
        return 0;
    }
    allowed = b->synchronized && b->slot_active && b->address < b->device_count;
    memset(&control, 0, sizeof control);
    control.from_addr = b->address;
    message = &control;
    if (b->master && b->sync_pending && (allowed || b->force_sync)) {
        control.cmd = WMV_SYNC; control.length = 1; control.data[0] = b->device_count;
        b->sync_pending = b->force_sync = 0; b->master_age = 0; b->tx_kind = TX_SYNC;
    } else if (allowed && b->reply_count) {
        const wmv_reply *reply = &b->replies[b->reply_head];
        control.to_addr = reply->peer; control.cmd = reply->command;
#ifdef OPENASC_WMV_V2
        control.flags=reply->sequence;
        control.length=reply->command==WMV_NACK ? 3 : 2;
        control.data[0]=reply->request_crc; control.data[1]=reply->request_crc>>8; control.data[2]=reply->error;
#else
        control.length = reply->command == WMV_NACK; control.data[0] = reply->error;
#endif
        b->reply_head = next(b->reply_head, WMV_REPLY_CAPACITY); --b->reply_count;
        b->tx_kind = TX_REPLY;
    } else if (allowed && b->tx_count && (!b->waiting_ack || b->retry_due)) {
        message = &b->tx[b->tx_head];
        if (b->attempts++) INC(b->stats.retries);
        b->retry_due = b->wraps = 0;
        b->waiting_ack = message->to_addr && (message->flags & WMV_ACK_REQUEST);
        b->tx_kind = b->waiting_ack ? TX_RELIABLE : TX_UNRELIABLE;
#ifdef WMV_TRANSACTIONS
        if(b->waiting_ack) {
            if(b->attempts==1) {
                const wmv_peer *peer=peer_for(b,message->to_addr,0);
                if(!peer) { failed_ack(b); return 0; }
                b->opening=!(peer->tx&1u);
            }
            if(b->opening) {
                control.to_addr=message->to_addr;
                control.cmd=WMV_SEQUENCE_OPEN;
                control.flags=message->flags&WMV_SEQUENCE_MASK;
                message=&control;
            }
        }
#endif
    } else return 0;
    /* A queued message is immutable. Keep its CRC loop out of the timer ISR. */
    length = message==&control ? wmv_encode(message,out) :
        encode_frame(message,out,message->checksum);
    if (!length) return 0;
#ifdef WMV_TRANSACTIONS
    if(message->cmd==WMV_SEQUENCE_OPEN) b->open_crc=out[7]|((uint16_t)out[8]<<8);
#endif
    b->active_address=message->to_addr; b->active_command=message->cmd;
#ifdef OPENASC_GATEWAY
    if(message->cmd>=WMV_FRAGMENT && message->cmd<=WMV_RELEASED)
        b->update_gap=2u*(4u*b->device_count+1u);
#endif
    b->transmitting = 1; b->tx_ticks = 0; INC(b->stats.tx_frames);
    return length;
}
void wmv_tx_complete(wmv_bus *b)
{
    if (!b || !b->transmitting) return;
    b->transmitting = 0;
#ifdef WMV_DRIVER_BOOT
    if(b->master && b->active_command==WMV_SYNC) {
        /* A delayed receive edge can trail TXC. Permit only the CRC and
         * FD of an echo already in progress, for at most five slot ticks.
         * The foreground and reply mailbox remain blocked meanwhile. */
        const wmv_message *m=&b->incoming;
        if(b->receiving==1 && b->position>=6 && sync_candidate(m) &&
           m->from_addr==b->address && m->data[0]==b->device_count) b->tx_ticks=5;
        else reset_rx(b,1);
    }
#endif
    if (b->tx_kind == TX_UNRELIABLE) drop_tx(b);
    b->tx_kind = 0;
}
void wmv_tx_abort(wmv_bus *b)
{
    if (!b) return;
    if(b->transmitting) wmv_record_failure(b,WMV_FAILURE_TX,b->active_address,b->active_command,
        b->tx_kind==TX_RELIABLE || b->tx_kind==TX_UNRELIABLE ? b->attempts : 1u);
    INC(b->stats.tx_aborts); b->faults |= WMV_FAULT_TX;
    b->transmitting = b->tx_kind = 0;
    unsynchronize(b); reset_rx(b, 1); b->idle_ticks = 0;
}
uint8_t wmv_is_critical(uint8_t command)
{
    return relay_command_is_critical(command);
}
uint8_t wmv_critical_pending(const wmv_bus *b)
{
    uint8_t index = b->tx_head, count;
    if(b->critical_failed) return 1;
    for (count = 0; count < b->tx_count; ++count) {
        if (wmv_is_critical(b->tx[index].cmd)) return 1;
        index = next(index, BUS_TX_QUEUE_SIZE);
    }
    return 0;
}
