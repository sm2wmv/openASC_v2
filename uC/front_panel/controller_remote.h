/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_CONTROLLER_REMOTE_H
#define OPENASC_CONTROLLER_REMOTE_H
#include <stdint.h>
void controller_remote_reset(uint8_t socket);
/* Safety work must run independently of network TX queue space. */
void controller_remote_service(void);
uint8_t controller_remote_stop_all(void);
/* Requests retain a bounded reply per client. Poll only with a free TX slot. */
void controller_remote_receive(uint8_t socket,uint8_t command,uint8_t length,const uint8_t *data);
void controller_remote_poll(uint8_t socket,uint32_t now);
uint8_t controller_remote_active(uint8_t socket);
#endif
