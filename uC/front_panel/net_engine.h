/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_NET_ENGINE_H
#define OPENASC_NET_ENGINE_H
#include <stdint.h>
#include "remote_stream.h"
#define NET_QUEUE_CAPACITY 4
#define NET_SOCKET_COUNT 2
/* One shared foreground budget, independent of the number of clients. */
#define NET_POLL_BYTES 64
typedef struct {
    uint8_t mac[6], ip[4], subnet[4], gateway[4];
    uint16_t port;
} net_config;
typedef struct {
    uint8_t (*read)(uint16_t address);
    void (*write)(uint16_t address, uint8_t value);
    uint8_t (*healthy)(void);
    void (*reset_io)(void);
    void (*receive)(uint8_t socket, uint8_t command, uint8_t length, const uint8_t *data);
} net_port;
typedef struct { uint8_t command, length, data[REMOTE_PAYLOAD_MAX]; } net_packet;
typedef struct {
    remote_stream rx;
    net_packet tx[NET_QUEUE_CAPACITY];
    const uint8_t *display;
    uint32_t phase_time, command_time, send_time, display_time;
    uint16_t desired_frame, delivered_frame, copying_frame, display_length;
    uint16_t write_pointer, copy_position, copy_size;
    uint16_t timeouts, overflows, displays_sent, cancelled_frames;
    uint8_t index, phase, connected, head, count, command_pending, sending, copying, close_requested, prefer_tx, waiting_space;
} net_socket;
typedef struct {
    net_port port;
    net_config config;
    net_socket sockets[NET_SOCKET_COUNT];
    uint32_t phase_time;
    uint8_t phase,next_socket;
    uint8_t detected; /* Latched after successful chip readback; survives TCP/recovery. */
} net_engine;
enum { NET_EVENT_CONNECTED = 1, NET_EVENT_DISCONNECTED = 2 };
/* Socket events occupy two bits each, starting at socket * 2. */
static inline uint16_t net_control_port(uint16_t primary)
{ return primary==UINT16_MAX ? UINT16_MAX-1u : primary+1u; }
void net_init(net_engine *net, const net_port *port, const net_config *config, uint32_t now);
uint8_t net_poll(net_engine *net, uint32_t now);
uint8_t net_send(net_engine *net, uint8_t socket, uint8_t command, uint8_t length, const uint8_t *data);
void net_display(net_engine *net, const uint8_t *frame, uint16_t length);
void net_hide_display(net_engine *net);
uint8_t net_has_room(const net_engine *net, uint8_t socket);
#endif
