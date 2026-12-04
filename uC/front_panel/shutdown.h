/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_SHUTDOWN_H
#define OPENASC_SHUTDOWN_H
void shutdown_request(void);
void shutdown_poll(void);
void restart_request(void);
unsigned char restart_requested(void);
/* Hardware endpoint, called only after the controlled restart has drained. */
void main_restart_now(void);
#endif
