/* SPDX-License-Identifier: GPL-3.0-or-later
 * Supply independent wire vectors from the production WMV encoder.
 */
#include <stdio.h>
#include <string.h>
#include "wmv_bus/protocol.h"

int main(void)
{
    unsigned int length, value, i;
    for (length = 0; length <= WMV_PAYLOAD_MAX; ++length) {
        for (value = 0; value < 256; ++value) {
            wmv_message message;
            uint8_t bytes[WMV_FRAME_MAX], count;
            memset(&message, 0, sizeof message);
            message.from_addr = 3;
            message.to_addr = 5;
            message.flags = WMV_ACK_REQUEST;
#ifdef OPENASC_WMV_V2
            message.flags |= (uint8_t)(((value % 127) + 1) << 1);
#endif
            message.cmd = 0x80;
            message.length = (uint8_t)length;
            memset(message.data, (int)value, length);
            count = wmv_encode(&message, bytes);
            if (!count) return 1;
            for (i = 0; i < count; ++i) printf("%02X", bytes[i]);
            putchar('\n');
        }
    }
    return 0;
}
