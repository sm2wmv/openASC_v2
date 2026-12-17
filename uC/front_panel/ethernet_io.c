/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2012 Mikael Larsmark, SM2WMV. Bounded W5100 board SPI adapter.
 */
#include <avr/io.h>
#include "ethernet_io.h"
static uint8_t io_fault;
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
void ethernet_io_port(net_port *port)
{
    port->read=read_register; port->write=write_register;
    port->healthy=healthy; port->reset_io=reset_io; port->receive=0;
}
