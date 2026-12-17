/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "glcd.h"
/* Kept as no-op hooks for the local GLCD driver. Ethernet no longer mirrors
 * pixels, including while a physical menu or screensaver is displayed. */
void glcd_ethernet_send_disp(void) {}
void glcd_mirror_poll(void) {}
