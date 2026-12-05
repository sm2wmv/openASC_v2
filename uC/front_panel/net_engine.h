/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_NET_ENGINE_H
#define OPENASC_NET_ENGINE_H
#include <stdint.h>
#include "remote_stream.h"
#define NET_QUEUE_CAPACITY 4
#define NET_POLL_BYTES 128
typedef struct {
    uint8_t mac[6], ip[4], subnet[4], gateway[4];
    uint16_t port;
} net_config;
typedef struct {
    uint8_t (*read)(uint16_t address);
    void (*write)(uint16_t address, uint8_t value);
    uint8_t (*healthy)(void);
    void (*reset_io)(void);
    void (*receive)(uint8_t command, uint8_t length, const uint8_t *data);
} net_port;
typedef struct { uint8_t command, length, data[REMOTE_PAYLOAD_MAX]; } net_packet;
typedef struct {
    net_port port;
    net_config config;
    remote_stream rx;
    net_packet tx[NET_QUEUE_CAPACITY];
    const uint8_t *display;
    uint32_t phase_time, command_time, send_time, display_time;
    uint16_t desired_frame, delivered_frame, copying_frame, display_length;
    uint16_t write_pointer, copy_position, copy_size;
    uint16_t timeouts, overflows, displays_sent, cancelled_frames;
    uint8_t phase, connected, head, count, command_pending, sending, copying, close_requested, prefer_tx;
    uint8_t detected; /* Latched after successful chip readback; survives TCP/recovery. */
} net_engine;
enum { NET_EVENT_CONNECTED = 1, NET_EVENT_DISCONNECTED = 2 };
void net_init(net_engine *net, const net_port *port, const net_config *config, uint32_t now);
uint8_t net_poll(net_engine *net, uint32_t now);
uint8_t net_send(net_engine *net, uint8_t command, uint8_t length, const uint8_t *data);
void net_display(net_engine *net, const uint8_t *frame, uint16_t length);
void net_hide_display(net_engine *net);
uint8_t net_has_room(const net_engine *net);
#endif
