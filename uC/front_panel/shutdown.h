/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SHUTDOWN_H
#define OPENASC_SHUTDOWN_H
void shutdown_request(void);
void shutdown_poll(void);
void restart_request(void);
unsigned char restart_requested(void);
void setup_request(void);
unsigned char setup_requested(void);
/* Live setup endpoint returns zero until the CAT UARTs have drained. */
unsigned char main_enter_setup_now(void);
/* Hardware endpoint, called only after the controlled restart has drained. */
void main_restart_now(void);
#endif
