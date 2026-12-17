/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_YAESU_CAT_H
#define OPENASC_YAESU_CAT_H
#include <stdint.h>
/* FT-1000MP/Mark-V five-byte commands and unframed reply sizes. These are
 * internal observation tags, never additions to the openASC bus protocol. */
enum {
    YAESU_NONE, YAESU_FLAGS5, YAESU_FLAGS6, YAESU_CURRENT, YAESU_VFOS,
    YAESU_ALL, YAESU_CHANNEL, YAESU_MEMORY, YAESU_METER,
    YAESU_UNKNOWN=255
};
static inline uint16_t yaesu_reply_size(uint8_t kind)
{
    switch(kind) {
    case YAESU_FLAGS5: case YAESU_METER: return 5;
    case YAESU_FLAGS6: return 6;
    case YAESU_CURRENT: case YAESU_MEMORY: return 16;
    case YAESU_VFOS: return 32;
    case YAESU_ALL: return 1863;
    case YAESU_CHANNEL: return 1;
    default: return 0;
    }
}
static inline uint8_t yaesu_reply_kind(const uint8_t *command)
{
    switch(command[4]) {
    case 0x10:
        switch(command[3]) {
        case 0: return YAESU_ALL;
        case 1: return YAESU_CHANNEL;
        case 2: return YAESU_CURRENT;
        case 3: return YAESU_VFOS;
        case 4: return YAESU_MEMORY;
        default: return YAESU_UNKNOWN;
        }
    case 0xfa:
        return command[3]==0 ? YAESU_FLAGS5 : command[3]==1 ? YAESU_FLAGS6 : YAESU_UNKNOWN;
    case 0xf7: return YAESU_METER;
    /* Documented setters: no response. Unknown extensions must disable
     * polling, since their reply lengths cannot safely be guessed. */
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06:
    case 0x07: case 0x08: case 0x09: case 0x0a: case 0x0c: case 0x0e:
    case 0x0f: case 0x70: case 0x75: case 0x81: case 0x82: case 0x83:
    case 0x84: case 0x85: case 0x8a: case 0x8c: case 0x8d: case 0x8e:
    case 0x90: case 0xf9: return YAESU_NONE;
    default: return YAESU_UNKNOWN;
    }
}
static inline uint8_t yaesu_changes_frequency(uint8_t opcode)
{
    switch(opcode) {
    case 0x01: case 0x02: case 0x03: case 0x05: case 0x06: case 0x07:
    case 0x08: case 0x09: case 0x0a: case 0x0c: case 0x84: case 0x85:
    case 0x8a: case 0xf9: return 1;
    default: return 0;
    }
}
#endif
