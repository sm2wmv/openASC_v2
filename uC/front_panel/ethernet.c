/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2012 Mikael Larsmark, SM2WMV.
 * Board adapter for the bounded W5100 engine. All work runs in the foreground.
 */
#include <avr/io.h>
#include <string.h>
#include "ethernet.h"
#include "net_engine.h"
#include "main.h"
#include "glcd.h"
#include "antenna_ctrl.h"
#include "remote_control.h"
#include "display_handler.h"
#include "../event_queue.h"
#include "../remote_commands.h"
#include "../wmv_bus/bus.h"

static net_engine network;
static uint8_t io_fault, initialized, startup_step, startup_antenna;
static uint32_t last_poll,last_status;

static uint8_t spi_byte(uint8_t value)
{
    uint16_t left = 1024;
    if (io_fault) return 0;
    SPDR = value;
    while (!(SPSR & (1u << SPIF))) if (!--left) { io_fault = 1; return 0; }
    return SPDR;
}
static uint8_t read_register(uint16_t address)
{
    uint8_t data;
    if (io_fault) return 0;
    PORTG &= (uint8_t)~(1u << 4);
    spi_byte(0x0f); spi_byte(address >> 8); spi_byte((uint8_t)address); data = spi_byte(0);
    PORTG |= (1u << 4);
    return data;
}
static void write_register(uint16_t address, uint8_t value)
{
    if (io_fault) return;
    PORTG &= (uint8_t)~(1u << 4);
    spi_byte(0xf0); spi_byte(address >> 8); spi_byte((uint8_t)address); spi_byte(value);
    PORTG |= (1u << 4);
}
static uint8_t healthy(void) { return !io_fault; }
static void reset_io(void)
{
    io_fault = 0;
    PORTG |= (1u << 4); DDRG |= (1u << 4);
    /* SS remains an output so SPI cannot unexpectedly fall back to slave mode. */
    DDRB |= (1u << 0) | (1u << 1) | (1u << 2);
    DDRB &= (uint8_t)~(1u << 3);
    PORTB |= (1u << 0);
    SPCR = (1u << SPE) | (1u << MSTR); SPSR = (1u << SPI2X);
}
static void receive(uint8_t command, uint8_t length, const uint8_t *data)
{ remote_control_parse_command(command, length, (char *)data); }

void ethernet_init(void)
{
    struct_setting *settings = main_get_settings_ptr();
    net_config config;
    net_port port = { read_register, write_register, healthy, reset_io, receive };
    const uint8_t prefix[5] = { 0x00, 0x1c, 0x25, 0x70, 0xcd };
    remote_control_reset_connection();
    memcpy(config.mac, prefix, 5); config.mac[5] = bus_get_address();
    memcpy(config.ip, settings->ethernet_ip_addr, 4);
    memcpy(config.subnet, settings->ethernet_submask, 4);
    memcpy(config.gateway, settings->ethernet_gateway, 4);
    config.port = settings->ethernet_port;
    last_poll = event_queue_time();
    net_init(&network, &port, &config, last_poll);
    initialized = 1; startup_step = 0;
}

static void send_initial_state(void)
{
    if (!net_has_room(&network)) return;
    if (startup_step == 1) {
        net_send(&network, REMOTE_COMMAND_CONNECTED, 0, 0);
        startup_step = 2; startup_antenna = 0;
    } else if (startup_step == 2) {
        while (startup_antenna < RX_ANT_MAX_COUNT && !antenna_ctrl_rx_exists(startup_antenna+1u)) ++startup_antenna;
        if (startup_antenna < RX_ANT_MAX_COUNT) {
            uint8_t data[RX_ANTENNA_NAME_LENGTH + 1], size = 0;
            const char *name = antenna_ctrl_get_rx_antenna_name(startup_antenna);
            data[0] = startup_antenna;
            while (size < RX_ANTENNA_NAME_LENGTH && name[size]) { data[size + 1] = name[size]; ++size; }
            if (net_send(&network, REMOTE_COMMAND_RX_ANT_INFO, size + 1, data)) ++startup_antenna;
        } else startup_step = 3;
    } else if (startup_step == 3) {
        remote_control_send_status(); startup_step = 0;
        if (!main_get_ethernet_local_mode()) glcd_ethernet_send_disp();
    }
}
void ethernet_process(void)
{
    uint32_t now = event_queue_time();
    uint8_t events, detected;
    if (!initialized || now == last_poll) return;
    last_poll = now;
    if (main_get_ethernet_local_mode()) {
        /* Local mode only suppresses LCD frames. Keep commands and status live. */
        net_hide_display(&network);
    }
    detected = network.detected;
    events = net_poll(&network, now);
    if (!detected && network.detected) display_handler_repaint();
    if (events & NET_EVENT_CONNECTED) { startup_step = 1; last_status = now; }
    if (events & NET_EVENT_DISCONNECTED) { startup_step=0; remote_control_reset_connection(); }
    if (network.connected) {
        send_initial_state();
        /* Existing status packets also probe a quiet connection. This releases
         * a dead client's socket through SEND_OK timeout even with a static
         * logo and no working WMV peers; it does not repaint the LCD. */
        if (!startup_step && net_has_room(&network) && (uint32_t)(now-last_status)>=5000u) {
            remote_control_send_status(); last_status=now;
        }
    }
}
unsigned char ethernet_is_active(void) { return initialized && network.connected; }
unsigned char ethernet_get_chip_enabled(void) { return initialized && network.detected; }
void ethernet_send_data(unsigned char socket, unsigned char command, unsigned char length, unsigned char *data)
{ if (!socket) net_send(&network, command, length, data); }
unsigned int ethernet_send_display_data(unsigned char socket, unsigned char *frame, unsigned int length)
{
    if (socket || !network.connected || !frame || !length || length > 2042) return 0;
    /* The GLCD framebuffer has static lifetime. Changes invalidate any unfinished
     * SPI copy; a torn image is never committed to the W5100 transmit pointer. */
    net_display(&network, frame, length);
    return 1;
}
unsigned int ethernet_send(unsigned char socket, const unsigned char *frame, unsigned int length)
{
    /* Compatibility entry point for callers with an already framed message. */
    if (socket || !frame || length < 6 || frame[0] != 0xfe || frame[1] != 0xfe ||
        frame[3] || frame[4] != length - 6u || frame[length - 1] != 0xfd) return 0;
    return net_send(&network, frame[2], frame[4], frame + 5);
}
