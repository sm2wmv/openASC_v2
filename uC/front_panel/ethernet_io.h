/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_ETHERNET_IO_H
#define OPENASC_ETHERNET_IO_H
#include "net_engine.h"
/* Bind the board SPI transport; the foreground service supplies receive(). */
void ethernet_io_port(net_port *port);
#endif
