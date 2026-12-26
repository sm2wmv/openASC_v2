/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ROTATOR_RS232_PROTOCOL_H
#define ROTATOR_RS232_PROTOCOL_H
#include <stdint.h>
#define ROTOR_SPID 0
#define ROTOR_PROSISTEL 1
#define ROTOR_GREEN_HERON 2
#define ROTOR_FRAME_MAX 13
typedef enum { ROTOR_QUERY, ROTOR_STOP, ROTOR_HEADING } RotorCommand;
typedef struct { uint8_t bytes[11], count; } RotorParser;
/* Return frame length, or zero for an unsupported heading/protocol. */
uint8_t rotor_encode(uint8_t kind, RotorCommand command, uint16_t heading,
                     uint16_t offset, uint8_t frame[ROTOR_FRAME_MAX]);
/* SPID returns the physical position (0..450) so reaching the target can
 * be checked before translating to compass degrees. Other units give 0..359.
 * busy is 0/1 when supplied by Prosistel, or -1 for heading-only replies. */
uint8_t rotor_receive(RotorParser *parser, uint8_t kind, uint16_t offset,
                      uint8_t byte, uint16_t *heading, int8_t *busy);
#endif
