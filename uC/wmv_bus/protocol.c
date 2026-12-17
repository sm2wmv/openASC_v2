/* SPDX-License-Identifier: GPL-3.0-or-later
 * Derived from the WMV wire contract by Mikael Larsmark, SM2WMV.
 * Fixed storage, explicit parser states, no heap, hardware, waits or callbacks.
 */
#include "protocol.h"
#include "../relay_commands.h"
#include <string.h>
enum { RX_DISCARD = 2 };

#if BUS_TX_QUEUE_SIZE < 1 || BUS_TX_QUEUE_SIZE > 127 || BUS_RX_QUEUE_SIZE < 1 || BUS_RX_QUEUE_SIZE > 127
#error WMV queue capacities must be between 1 and 127
#endif
#define INC(value) do { if ((value) != UINT16_MAX) ++(value); } while (0)
enum { TX_SYNC = 1, TX_REPLY, TX_RELIABLE, TX_UNRELIABLE };
static void add_reply(wmv_bus *b, uint8_t peer, uint8_t command);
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
    switch (m->cmd) {
    case WMV_SYNC: return !m->to_addr && !m->flags && m->length == 1 && m->data[0];
    case WMV_ACK: return m->to_addr && !m->flags && m->length == 0;
    case WMV_NACK: return m->to_addr && !m->flags && m->length == 1;
    case 0x02: return m->length != 0; /* PING needs a device type. */
    default: return 1;
    }
}
uint8_t wmv_checksum(const wmv_message *m)
{
    uint8_t result, i;
    if (!m || m->length > WMV_PAYLOAD_MAX) return 0;
    result = (uint8_t)(m->from_addr + m->to_addr + m->flags + m->cmd + m->length);
    for (i = 0; i < m->length; ++i) result = (uint8_t)(result + m->data[i]);
    return result;
}
uint8_t wmv_encode(const wmv_message *m, uint8_t out[WMV_FRAME_MAX])
{
    if (!out || !valid(m)) return 0;
    out[0] = out[1] = 0xfe;
    out[2] = m->from_addr; out[3] = m->to_addr; out[4] = wmv_checksum(m);
    out[5] = m->flags; out[6] = m->cmd; out[7] = m->length;
    memcpy(out + 8, m->data, m->length);
    out[8 + m->length] = 0xfd;
    return (uint8_t)(9 + m->length);
}
static void reset_rx(wmv_bus *b, uint8_t busy)
{
    b->position = b->preamble = b->checksum = b->receiving = 0;
    b->occupied = busy;
    memset(&b->incoming, 0, sizeof b->incoming);
}
static void drop_tx(wmv_bus *b)
{
    if (b->tx_count) {
        b->tx_head = next(b->tx_head, BUS_TX_QUEUE_SIZE);
        --b->tx_count;
    }
    b->waiting_ack = b->retry_due = b->attempts = b->wraps = 0;
}
uint8_t wmv_cancel_tx_head(wmv_bus *b)
{
    if(!b || b->transmitting || !b->tx_count) return 0;
    drop_tx(b);
    return 1;
}
static void unsynchronize(wmv_bus *b)
{
    if (b->synchronized) {
        INC(b->stats.sync_losses);
        b->faults |= WMV_FAULT_SYNC;
    }
    if (wmv_critical_pending(b)) b->critical_failed=1;
    if (b->tx_count) {
        const wmv_message *m=&b->tx[b->tx_head];
        wmv_record_failure(b,WMV_FAILURE_UNSYNCHRONIZED,m->to_addr,m->cmd,b->attempts);
        b->faults |= WMV_FAULT_DELIVERY;
    }
    b->synchronized = b->slot_active = 0;
    b->tx_count = b->rx_count = b->reply_count = 0;
    b->waiting_ack = b->retry_due = b->attempts = b->wraps = 0;
    b->sync_age = 0;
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
wmv_result wmv_send(wmv_bus *b, const wmv_message *m)
{
    wmv_message *entry;
    if (!b || !valid(m) || m->from_addr != b->address) return WMV_INVALID;
    if (m->cmd == WMV_SYNC) {
        if (!b->master || m->data[0] != b->device_count) return WMV_INVALID;
        b->sync_pending = 1;
        return WMV_OK;
    }
    if (!b->synchronized || b->address >= b->device_count) return WMV_UNSYNCHRONIZED;
    if (b->tx_count == BUS_TX_QUEUE_SIZE) return WMV_FULL;
    entry = &b->tx[tail(b->tx_head, b->tx_count, BUS_TX_QUEUE_SIZE)];
    *entry = *m;
    if (!entry->to_addr) entry->flags &= (uint8_t)~WMV_ACK_REQUEST;
    entry->checksum = wmv_checksum(entry);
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
        add_reply(b,m->from_addr,WMV_ACK);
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
static void add_reply(wmv_bus *b, uint8_t peer, uint8_t command)
{
    wmv_reply *reply;
    if (b->reply_count == WMV_REPLY_CAPACITY) { INC(b->stats.reply_full); return; }
    reply = &b->replies[tail(b->reply_head, b->reply_count, WMV_REPLY_CAPACITY)];
    reply->peer = peer; reply->command = command; reply->error = 0;
    ++b->reply_count;
}
static void accept_frame(wmv_bus *b)
{
    const wmv_message *m = &b->incoming;
    uint8_t addressed = !b->transmitting && m->from_addr && m->from_addr != b->address &&
        (!m->to_addr || m->to_addr == b->address);
    if (b->checksum != m->checksum) {
        INC(b->stats.bad_checksum);
        if (addressed && m->to_addr && m->cmd != WMV_SYNC) add_reply(b, m->from_addr, WMV_NACK);
    } else if (!valid(m)) {
        INC(b->stats.malformed);
    } else if (sync_candidate(m)) {
        /* Even the master must receive its own physical echo. */
        b->device_count = m->data[0]; b->synchronized = 1; b->sync_age = 0;
        INC(b->stats.rx_frames);
    } else if (addressed) {
        INC(b->stats.rx_frames);
        if (m->cmd == WMV_ACK || m->cmd == WMV_NACK) {
            if (b->waiting_ack && b->tx_count && b->tx[b->tx_head].to_addr == m->from_addr) {
                if (m->cmd == WMV_ACK) drop_tx(b);
                else b->retry_due = 1;
            }
        } else {
            uint8_t acknowledge = m->to_addr && (m->flags & WMV_ACK_REQUEST);
            uint8_t deferred = acknowledge && b->defer_critical_ack && wmv_is_critical(m->cmd);
            if (deferred) {
                uint8_t i,index=b->rx_head;
                /* Retries of an interlocked command share its existing queue
                 * entry. Never ACK one before the foreground can apply it. */
                for(i=0;i<b->rx_count;++i) {
                    if(!memcmp(m,&b->rx[index],sizeof *m)) { reset_rx(b,0); return; }
                    index=next(index,BUS_RX_QUEUE_SIZE);
                }
            }
            /* Reserve delivery AND response storage before acknowledging. */
            if (b->rx_count == BUS_RX_QUEUE_SIZE) INC(b->stats.rx_full);
            else if (acknowledge && !deferred && b->reply_count == WMV_REPLY_CAPACITY) INC(b->stats.reply_full);
            else {
                b->rx[tail(b->rx_head, b->rx_count, BUS_RX_QUEUE_SIZE)] = *m;
                ++b->rx_count;
                if (acknowledge && !deferred) add_reply(b, m->from_addr, WMV_ACK);
            }
        }
    }
    reset_rx(b, 0);
}
uint8_t wmv_rx_byte(wmv_bus *b, uint8_t byte)
{
    uint8_t pos, rephase = 0;
    if (!b || !b->address) return 0;
    b->idle_ticks = 0; b->occupied = 1;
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
    if (b->idle_ticks < 5) ++b->idle_ticks;
    if (b->idle_ticks == 5 && b->occupied) reset_rx(b, 0);
    if (b->transmitting && ++b->tx_ticks >= 100) wmv_tx_abort(b);
    if (++b->divider == 8) { b->divider = 0; if (b->sync_age < 6000) ++b->sync_age; }
    if (b->sync_age >= 6000 && !b->transmitting) unsynchronize(b);
    if (b->master) {
        if (b->master_age < 32008U) ++b->master_age;
        if (b->master_age >= WMV_SYNC_TICKS) b->sync_pending = 1;
        if (b->master_age >= 32008U) b->force_sync = 1;
    }
    lower = (uint16_t)b->address * 4U + 1U;
    b->slot_active = b->device_count && b->phase >= lower && b->phase < lower + 2U;
    if (b->device_count) {
        /* The legacy wrap tick is part of the on-wire timing contract. */
        if (b->phase >= (uint16_t)b->device_count * 4U) {
            b->phase = 0;
            if (b->waiting_ack && b->wraps < 5 && ++b->wraps == 5) b->retry_due = 1;
        } else ++b->phase;
    }
}
uint8_t wmv_next_tx(wmv_bus *b, uint8_t out[WMV_FRAME_MAX])
{
    wmv_message control;
    const wmv_message *message;
    uint8_t allowed, length;
    if (!b || !out || !b->address || b->transmitting) return 0;
    if (b->retry_due) {
        b->waiting_ack = b->retry_due = b->wraps = 0;
        if (b->attempts >= 8) {
            if(b->tx_count) wmv_record_failure(b,WMV_FAILURE_ACK,
                b->tx[b->tx_head].to_addr,b->tx[b->tx_head].cmd,b->attempts);
            if(b->tx_count && wmv_is_critical(b->tx[b->tx_head].cmd)) b->critical_failed=1;
            INC(b->stats.exhausted); b->faults |= WMV_FAULT_DELIVERY; drop_tx(b);
        }
    }
    if (b->occupied) return 0;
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
        control.length = reply->command == WMV_NACK; control.data[0] = reply->error;
        b->reply_head = next(b->reply_head, WMV_REPLY_CAPACITY); --b->reply_count;
        b->tx_kind = TX_REPLY;
    } else if (allowed && b->tx_count && !b->waiting_ack) {
        message = &b->tx[b->tx_head];
        if (b->attempts++) INC(b->stats.retries);
        b->wraps = 0;
        b->waiting_ack = message->to_addr && (message->flags & WMV_ACK_REQUEST);
        b->tx_kind = b->waiting_ack ? TX_RELIABLE : TX_UNRELIABLE;
    } else return 0;
    length = wmv_encode(message, out);
    if (!length) return 0;
    b->active_address=message->to_addr; b->active_command=message->cmd;
    b->transmitting = 1; b->tx_ticks = 0; INC(b->stats.tx_frames);
    return length;
}
void wmv_tx_complete(wmv_bus *b)
{
    if (!b || !b->transmitting) return;
    b->transmitting = 0;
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
