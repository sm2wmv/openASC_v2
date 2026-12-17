/* SPDX-License-Identifier: GPL-3.0-or-later
 * Existing internal/PC framing: FE FE SUM CMD LEN DATA FD.
 * One outstanding reliable command. ACK/NACK carry no payload or sequence ID.
 */
#include "serial_link.h"
#include "relay_commands.h"
#include <string.h>
enum { RX_DISCARD = 2 };
static uint8_t slot(uint8_t head, uint8_t count, uint8_t capacity)
{ return (uint8_t)(((unsigned)head + count) % capacity); }
static uint8_t relay_command(uint8_t command)
{ return relay_command_is_critical(command); }
static uint8_t relay_pending(const serial_link *s)
{
    uint8_t i;
    for(i=0;i<s->tx_count;++i)
        if(relay_command(s->tx[slot(s->tx_head,i,s->tx_capacity)].cmd)) return 1;
    return 0;
}
static void reset_rx(serial_link *s)
{
    s->position = s->preamble = s->receiving = s->checksum = s->rx_age = 0;
    memset(&s->incoming, 0, sizeof s->incoming);
}
static void drop_tx(serial_link *s)
{
    if (s->tx_count) { s->tx_head = slot(s->tx_head, 1, s->tx_capacity); --s->tx_count; }
    s->waiting_ack = s->retry_due = s->attempts = s->tx_age = 0;
}
void sl_init(serial_link *s, sl_message *tx, uint8_t tc, sl_message *rx, uint8_t rc, uint8_t max, uint8_t retry, uint8_t attempts)
{
    memset(s, 0, sizeof *s);
    s->tx = tx; s->rx = rx; s->tx_capacity = tc; s->rx_capacity = rc;
    s->max_payload = max <= SL_PAYLOAD_MAX ? max : SL_PAYLOAD_MAX;
    s->retry_ms = retry; s->max_attempts = attempts;
}
uint8_t sl_send(serial_link *s, uint8_t command, uint8_t length, const char *data)
{
    sl_message *m;
    uint8_t i;
    if (!s || !s->tx || !s->tx_capacity || length > s->max_payload || (length && !data)) return 0;
    if (command == 0xfa || command == 0xfb) return 0;
    if (s->tx_count == s->tx_capacity) { s->faults |= SL_FAULT_TX_FULL; return 0; }
    m = &s->tx[slot(s->tx_head, s->tx_count, s->tx_capacity)];
    memset(m, 0, sizeof *m); m->cmd = command; m->length = length;
    m->checksum = (uint8_t)(command + length);
    for (i = 0; i < length; ++i) { m->data[i] = data[i]; m->checksum = (uint8_t)(m->checksum + (uint8_t)data[i]); }
    ++s->tx_count;
    return 1;
}
uint8_t sl_receive(serial_link *s, sl_message *m)
{
    if (!s || !m || !s->rx_count) return 0;
    *m = s->rx[s->rx_head]; s->rx_head = slot(s->rx_head, 1, s->rx_capacity); --s->rx_count;
    return 1;
}
static void accept(serial_link *s)
{
    sl_message *m = &s->incoming;
    uint8_t reply_space=s->reply_count<s->rx_capacity && s->reply_count<32;
    if (s->checksum != m->checksum) {
        /* Never answer a damaged ACK/NACK, which can create reply loops. */
        if(m->cmd!=0xfa && m->cmd!=0xfb && reply_space) {
            s->replies|=UINT32_C(1)<<s->reply_count++;
        }
    }
    else if (m->cmd == 0xfa || m->cmd == 0xfb) {
        if (!m->length && s->waiting_ack && s->tx_count) {
            if (m->cmd == 0xfa) drop_tx(s); else s->retry_due = 1;
        }
    } else if (s->rx_count < s->rx_capacity && reply_space) {
        s->rx[slot(s->rx_head, s->rx_count, s->rx_capacity)] = *m;
        ++s->rx_count; ++s->reply_count;
    } else s->faults |= SL_FAULT_RX_FULL;
    reset_rx(s);
}
void sl_rx_byte(serial_link *s, uint8_t byte)
{
    uint8_t position;
    s->rx_age = 0;
    if (!s->receiving) {
        if (s->preamble && byte == 0xfe) { reset_rx(s); s->receiving = 1; }
        else s->preamble = byte == 0xfe;
        return;
    }
    if(s->receiving==RX_DISCARD) {
        if(s->position) --s->position;
        else { reset_rx(s); s->preamble=byte==0xfe; }
        return;
    }
    position = s->position++;
    if (position >= 3 && position == (uint8_t)(3 + s->incoming.length)) {
        if (byte == 0xfd) accept(s);
        else { reset_rx(s); s->preamble = byte == 0xfe; }
        return;
    }
    if (!position) s->incoming.checksum = byte;
    else {
        if (position == 1) s->incoming.cmd = byte;
        else if (position == 2) {
            /* A rejected payload must not be reinterpreted as relay commands
             * or ACKs. Reuse position as the remaining-byte discard count. */
            if (byte > s->max_payload) { s->receiving=RX_DISCARD; s->position=byte; return; }
            s->incoming.length = byte;
        } else s->incoming.data[position - 3] = (char)byte;
        s->checksum = (uint8_t)(s->checksum + byte);
    }
}
void sl_rx_error(serial_link *s) { reset_rx(s); }
void sl_tick(serial_link *s)
{
    if ((s->receiving || s->preamble) && ++s->rx_age >= 10) reset_rx(s);
    if (s->transmitting) {
        if (++s->tx_age_physical >= 100) {
            if(relay_pending(s)) s->critical_failed=1;
            s->transmitting = 0; s->faults |= SL_FAULT_DELIVERY;
            s->reply_count = 0; s->replies = 0; s->tx_count = 0; drop_tx(s);
        }
    } else if (s->waiting_ack && s->tx_age < s->retry_ms && ++s->tx_age >= s->retry_ms)
        s->retry_due = 1;
}
uint8_t sl_next_tx(serial_link *s, uint8_t frame[SL_FRAME_MAX])
{
    sl_message response;
    const sl_message *m;
    if (s->transmitting) return 0;
    if (s->retry_due) {
        s->waiting_ack = s->retry_due = s->tx_age = 0;
        if (s->attempts >= s->max_attempts) {
            if(s->tx_count && relay_command(s->tx[s->tx_head].cmd)) s->critical_failed=1;
            s->faults |= SL_FAULT_DELIVERY; drop_tx(s);
        }
    }
    memset(&response, 0, sizeof response);
    m = &response;
    if (s->reply_count) {
        response.cmd = response.checksum = (s->replies & 1u) ? 0xfb : 0xfa;
        s->replies>>=1; --s->reply_count;
    }
    else if (s->tx_count && !s->waiting_ack) {
        m = &s->tx[s->tx_head]; s->waiting_ack = 1; ++s->attempts; s->tx_age = 0;
    } else return 0;
    frame[0] = frame[1] = 0xfe; frame[2] = m->checksum; frame[3] = m->cmd; frame[4] = m->length;
    memcpy(frame + 5, m->data, m->length); frame[5 + m->length] = 0xfd;
    s->transmitting = 1; s->tx_age_physical = 0;
    return (uint8_t)(6 + m->length);
}
void sl_tx_complete(serial_link *s) { s->transmitting = 0; }
uint8_t sl_critical_pending(const serial_link *s)
{
    return s->critical_failed || relay_pending(s) || (s->faults & (SL_FAULT_DELIVERY | SL_FAULT_TX_FULL));
}
