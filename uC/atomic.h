/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_ATOMIC_H
#define OPENASC_ATOMIC_H
#ifdef __AVR__
#include <util/atomic.h>
#define OPENASC_ATOMIC ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
#else
/* Host tests are single-threaded. Firmware always uses the AVR definition. */
#define OPENASC_ATOMIC for (unsigned char atomic_once = 1; atomic_once; atomic_once = 0)
#endif
#endif
