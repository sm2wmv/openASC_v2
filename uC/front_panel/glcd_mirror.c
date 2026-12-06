/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "glcd.h"
#include "ethernet.h"
#include "main.h"
static unsigned char pending;

void glcd_ethernet_send_disp(void)
{
    pending = 1;
    /* Notify the transport immediately when the shared framebuffer changes.
     * This only records a revision; SPI copying occurs in ethernet_process. */
    glcd_mirror_poll();
}
void glcd_mirror_poll(void)
{
    if (pending && ethernet_socket_is_active(0) && !main_get_ethernet_local_mode())
        if (ethernet_send_display_data(0, (unsigned char *)glcd_framebuffer(), 1024)) pending = 0;
}
