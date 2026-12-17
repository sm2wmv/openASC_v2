/* SPDX-License-Identifier: GPL-3.0-or-later
 * Bounded W5100 dual-socket service. Each poll transfers at most 64 payload
 * bytes and never waits for a remote peer, command completion or buffer space.
 */
#include "net_engine.h"
#include "../remote_commands.h"
#include "../panel_protocol.h"
#include "../controller_protocol.h"
#include <string.h>
#define MR 0x0000
#define GAR 0x0001
#define SUBR 0x0005
#define SHAR 0x0009
#define SIPR 0x000f
#define RMSR 0x001a
#define TMSR 0x001b
#define S_MR 0x0400
#define S_CR 0x0401
#define S_IR 0x0402
#define S_SR 0x0403
#define S_PORT 0x0404
#define S_TX_FREE 0x0420
#define S_TX_WR 0x0424
#define S_RX_SIZE 0x0426
#define S_RX_RD 0x0428
#define TX_BASE 0x4000
#define RX_BASE 0x6000
#define RING_MASK 0x07ff
enum { RESET_WAIT, SERVICE, RECOVER_WAIT };
enum { COPY_NONE, COPY_PACKET, COPY_DISPLAY };

static uint16_t read16(net_engine *n, uint16_t address)
{
    uint16_t value = (uint16_t)n->port.read(address) << 8;
    return value | n->port.read(address + 1u);
}
static void write16(net_engine *n, uint16_t address, uint16_t value)
{ n->port.write(address, value >> 8); n->port.write(address + 1u, (uint8_t)value); }
static uint16_t stable_size(net_engine *n, uint16_t address)
{
    uint16_t previous = read16(n, address);
    uint8_t attempt;
    for (attempt = 0; attempt < 3; ++attempt) {
        uint16_t value = read16(n, address);
        if (value == previous) return value <= 2048 ? value : 0;
        previous = value;
    }
    return 0;
}
static void count(uint16_t *value) { if (*value != UINT16_MAX) ++*value; }
static void command(net_engine *device, net_socket *n, uint8_t value, uint32_t now)
{
    device->port.write(S_CR + (uint16_t)n->index*0x100u, value); n->command_pending = 1; n->command_time = now;
}
static uint8_t disconnect(net_socket *n)
{
    uint8_t event = n->connected ? NET_EVENT_DISCONNECTED : 0;
    n->connected = n->count = n->head = n->sending = n->copying = n->rx.phase = 0;
    n->command_pending=n->close_requested=n->prefer_tx=n->waiting_space=0;
    n->delivered_frame = n->desired_frame - 1u;
    return event;
}
static uint8_t recover(net_engine *device, net_socket *n, uint32_t now)
{
    uint8_t event = disconnect(n);
    n->phase = RECOVER_WAIT; n->phase_time = now; n->command_pending = 0;
    count(&n->timeouts);
    command(device,n,0x10,now); /* CLOSE this socket, never reset its sibling. */
    return event;
}
static void reset_chip(net_engine *n, uint32_t now)
{
    n->port.reset_io(); n->port.write(MR, 0x80);
    n->phase = RESET_WAIT; n->phase_time = now;
}
static uint8_t recover_device(net_engine *n,uint32_t now)
{
    uint8_t i,event=0;
    for(i=0;i<NET_SOCKET_COUNT;++i) {
        event|=disconnect(&n->sockets[i])<<(2u*i);
        count(&n->sockets[i].timeouts);
    }
    n->phase=RECOVER_WAIT; n->phase_time=now;
    return event;
}
void net_init(net_engine *n, const net_port *port, const net_config *config, uint32_t now)
{
    uint8_t i;
    memset(n, 0, sizeof *n); n->port = *port; n->config = *config;
    for(i=0;i<NET_SOCKET_COUNT;++i) { n->sockets[i].index=i; n->sockets[i].delivered_frame=UINT16_MAX; }
    reset_chip(n, now);
}
uint8_t net_has_room(const net_engine *n,uint8_t socket)
{ return socket<NET_SOCKET_COUNT && n->sockets[socket].connected && n->sockets[socket].count<NET_QUEUE_CAPACITY; }

uint8_t net_send(net_engine *device,uint8_t socket,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    net_socket *n;
    if(socket>=NET_SOCKET_COUNT || (socket && cmd==REMOTE_COMMAND_DISPLAY_DATA)) return 0;
    n=&device->sockets[socket];
    net_packet *p;
    uint8_t i;
    if (!n->connected || length > REMOTE_PAYLOAD_MAX || (length && !data)) return 0;
    /* Status snapshots can replace an older unsent snapshot of the same kind.
     * Terminal data is a byte stream and must retain ordering. */
    if (cmd == PANEL_STATUS || cmd == CONTROLLER_STATUS || cmd == REMOTE_COMMAND_STATUS || cmd == REMOTE_COMMAND_BAND_INFO ||
        cmd == REMOTE_COMMAND_ROTATOR_SET_HEADING || cmd == REMOTE_COMMAND_RX_ANT_INFO) {
        for (i = (n->copying == COPY_PACKET || n->sending == COPY_PACKET) ? 1 : 0; i < n->count; ++i) {
            p = &n->tx[(n->head + i) % NET_QUEUE_CAPACITY];
            if (p->command == cmd && ((cmd != REMOTE_COMMAND_ROTATOR_SET_HEADING && cmd != REMOTE_COMMAND_RX_ANT_INFO) ||
                (length && p->length && p->data[0] == data[0]))) {
                p->length = length; if (length) memcpy(p->data, data, length); return 1;
            }
        }
    }
    if (n->count == NET_QUEUE_CAPACITY) {
        count(&n->overflows); n->close_requested = 1; return 0;
    }
    p = &n->tx[(n->head + n->count) % NET_QUEUE_CAPACITY];
    p->command = cmd; p->length = length;
    if (length) memcpy(p->data, data, length);
    ++n->count;
    return 1;
}
void net_display(net_engine *device, const uint8_t *frame, uint16_t length)
{
    net_socket *n=&device->sockets[0];
    if (!frame || !length || length > 2042) return;
    n->display = frame; n->display_length = length; ++n->desired_frame;
}
void net_hide_display(net_engine *device)
{
    net_socket *n=&device->sockets[0];
    n->display = 0;
    if (n->copying == COPY_DISPLAY) n->copying = COPY_NONE;
}
static uint8_t packet_byte(net_socket *n, uint16_t pos)
{
    net_packet *p = &n->tx[n->head];
    uint16_t length = n->copy_size - 6u;
    if (pos < 2) return 0xfe;
    if (pos == 2) return n->copying == COPY_DISPLAY ? REMOTE_COMMAND_DISPLAY_DATA : p->command;
    if (pos == 3) return length >> 8;
    if (pos == 4) return (uint8_t)length;
    if (pos == length + 5u) return 0xfd;
    return n->copying == COPY_DISPLAY ? n->display[pos - 5u] : p->data[pos - 5u];
}

static uint8_t poll_socket(net_engine *device,net_socket *n,uint32_t now)
{
    uint8_t event=0,status,flags;
    uint16_t available,i,reg=(uint16_t)n->index*0x100u,ring=(uint16_t)n->index*2048u;
    if(n->phase==RECOVER_WAIT) {
        if((uint32_t)(now-n->phase_time)<1000u) return 0;
        n->phase=SERVICE; n->command_pending=0;
    }
    if (device->port.read((reg+S_CR))) {
        if (!n->command_pending) { n->command_pending = 1; n->command_time = now; }
        if ((uint32_t)(now - n->command_time) >= 1000) return recover(device,n,now);
        return 0;
    }
    n->command_pending = 0;
    status = device->port.read((reg+S_SR));
    if (n->close_requested || status == 0x1c || (status != 0x17 && n->connected)) {
        n->close_requested = 0; event = disconnect(n); command(device,n, 0x10, now); return event;
    }
    if (status == 0) {
        device->port.write((reg+S_MR), 1); write16(device, (reg+S_PORT), (n->index ? net_control_port(device->config.port) : device->config.port));
        device->port.write((reg+S_IR), 0xff); command(device,n, 1, now); return 0;
    }
    if (status == 0x13) { command(device,n, 2, now); return 0; }
    if (status != 0x17) return 0;
    if (!n->connected) { n->connected = 1; event |= NET_EVENT_CONNECTED; }
    flags = device->port.read((reg+S_IR));
    if (flags & 0x08) { device->port.write((reg+S_IR), 0x08); return event | recover(device,n,now); }
    /* A full hardware TX buffer can stall before SEND is issued. Bound that
     * wait too, including when the same peer continues sending requests. */
    if(n->waiting_space && (uint32_t)(now-n->send_time)>=5000u) return event | recover(device,n,now);
    if (n->sending) {
        if (flags & 0x10) {
            device->port.write((reg+S_IR), 0x10);
            if (n->sending == COPY_PACKET) { n->head = (n->head + 1u) % NET_QUEUE_CAPACITY; --n->count; }
            else { n->delivered_frame = n->copying_frame; count(&n->displays_sent); }
            n->sending = 0;
        } else if ((uint32_t)(now - n->send_time) >= 5000) return event | recover(device,n,now);
    }
    available = stable_size(device, (reg+S_RX_SIZE));
    if (available && (!n->prefer_tx || n->sending ||
        (!n->count && !n->copying && (!n->display || n->desired_frame == n->delivered_frame ||
        (uint32_t)(now - n->display_time) < 100u)))) {
        uint16_t ptr = read16(device, (reg+S_RX_RD));
        if (available > NET_POLL_BYTES) available = NET_POLL_BYTES;
        for (i = 0; i < available; ++i) {
            uint8_t byte = device->port.read(RX_BASE + ring + ((ptr+i) & RING_MASK));
            if (remote_stream_byte(&n->rx, byte, now)) {
                if(device->port.receive) device->port.receive(n->index,n->rx.command,n->rx.length,n->rx.data);
                ++i; break; /* At most one remote action per foreground work slice. */
            }
        }
        write16(device, (reg+S_RX_RD), ptr + i); command(device,n, 0x40, now);
        n->prefer_tx = 1;
        return event; /* Shared SPI failures are handled once by the device. */
    }
    n->prefer_tx = 0;
    if (n->sending) return event;
    if (n->copying == COPY_DISPLAY && (n->copying_frame != n->desired_frame || n->count)) {
        n->copying = COPY_NONE; count(&n->cancelled_frames);
    }
    if (!n->copying) {
        uint16_t size;
        uint8_t kind;
        if (n->count) { kind = COPY_PACKET; size = n->tx[n->head].length + 6u; }
        else if (n->display && n->desired_frame != n->delivered_frame && (uint32_t)(now - n->display_time) >= 100u) {
            kind = COPY_DISPLAY; size = n->display_length + 6u;
        } else return event;
        if (stable_size(device, (reg+S_TX_FREE)) < size) {
            if(!n->waiting_space) { n->waiting_space=1; n->send_time=now; }
            return event;
        }
        n->waiting_space=0;
        n->copying = kind; n->copy_size = size; n->copy_position = 0;
        n->write_pointer = read16(device, (reg+S_TX_WR));
        if (kind == COPY_DISPLAY) { n->copying_frame = n->desired_frame; n->display_time = now; }
    }
    for (i = 0; i < NET_POLL_BYTES && n->copy_position < n->copy_size; ++i) {
        uint16_t pos = n->copy_position++;
        device->port.write(TX_BASE + ring + ((n->write_pointer + pos) & RING_MASK), packet_byte(n, pos));
    }
    if (!device->port.healthy()) return event;
    if (n->copy_position == n->copy_size) {
        write16(device, (reg+S_TX_WR), n->write_pointer + n->copy_size);
        device->port.write((reg+S_IR), 0x10); command(device,n, 0x20, now);
        n->sending = n->copying; n->copying = COPY_NONE; n->send_time = now;
    }
    return event;
}

uint8_t net_poll(net_engine *n,uint32_t now)
{
    uint8_t i,event,index;
    if(n->phase==RECOVER_WAIT) {
        if((uint32_t)(now-n->phase_time)>=1000u) reset_chip(n,now);
        return 0;
    }
    if(!n->port.healthy()) return recover_device(n,now);
    if(n->phase==RESET_WAIT) {
        if((uint32_t)(now-n->phase_time)<250u) return 0;
        for(i=0;i<6;++i) n->port.write(SHAR+i,n->config.mac[i]);
        for(i=0;i<4;++i) {
            n->port.write(SIPR+i,n->config.ip[i]); n->port.write(SUBR+i,n->config.subnet[i]);
            n->port.write(GAR+i,n->config.gateway[i]);
        }
        /* Two independent 2 KiB rings; unused sockets receive no service. */
        n->port.write(RMSR,0x05); n->port.write(TMSR,0x05);
        if(n->port.read(TMSR)!=0x05 || !n->port.healthy()) return recover_device(n,now);
        n->detected=1; n->phase=SERVICE; n->next_socket=0;
        for(i=0;i<NET_SOCKET_COUNT;++i) {
            n->sockets[i].phase=SERVICE; n->sockets[i].command_pending=0;
        }
        return 0; /* Chip setup and a data transfer never share one work slice. */
    }
    index=n->next_socket; n->next_socket=(index+1u)%NET_SOCKET_COUNT;
    event=poll_socket(n,&n->sockets[index],now)<<(2u*index);
    if(!n->port.healthy()) event|=recover_device(n,now);
    return event;
}
