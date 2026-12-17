/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "controller.h"
#include <string.h>
void mb_init(mb_controller *c) { memset(c,0,sizeof *c); c->power=1; }
static uint8_t activate(uint8_t command)
{
    return command==0x16 || command==0x18 || command==0x1a || command==0x1e ||
        command==0x26 || command==0x29 || command==0x2c || command==0x2f;
}
static uint8_t deactivate(uint8_t command)
{
    return command==0x17 || command==0x19 || command==0x1b || command==0x1c ||
        command==0x27 || command==0x2a || command==0x2d || command==0x30;
}
mb_result mb_command(mb_controller *c, uint8_t command, uint8_t length, const uint8_t *data)
{
    uint8_t i, type=0;
    if (!c || length>15 || (length && !data)) return MB_INVALID;
    if (activate(command) || deactivate(command)) {
        /* Validate the whole command before changing any output. */
        for (i=0;i<length;++i) if (!data[i] || data[i]>MB_OUTPUT_COUNT) return MB_INVALID;
        for (i=0;i<length;++i) {
            uint8_t index=(uint8_t)(data[i]-1);
            uint16_t bit=(uint16_t)1U<<index;
            if (activate(command)) { c->outputs|=bit; c->types[index]=command; }
            else { c->outputs&=(uint16_t)~bit; c->types[index]=0; }
        }
        return MB_APPLIED;
    }
    switch (command) {
    case 0x21: type=255; break;
    case 0x22: type=0x16; break;
    case 0x23: type=0x18; break;
    case 0x24: type=0x1a; break;
    case 0x1d: type=0x1e; break;
    case 0x28: type=0x26; break;
    case 0x2b: type=0x29; break;
    case 0x2e: type=0x2c; break;
    case 0x31: type=0x2f; break;
    case 0xc1:
        if (length) return MB_INVALID;
        c->power=0; return MB_APPLIED;
    case 0xc2:
        if (length!=2 || data[0]>=5 || data[1]>1) return MB_INVALID;
        if (data[1]) c->aux|=(uint8_t)(1U<<data[0]);
        else c->aux&=(uint8_t)~(1U<<data[0]);
        return MB_APPLIED;
    case 0xc4: return length ? MB_INVALID : MB_READ_BCD;
    case 0xd1: return MB_FORWARD_PC;
    default: return MB_IGNORED;
    }
    if (length) return MB_INVALID;
    for (i=0;i<MB_OUTPUT_COUNT;++i) if (type==255 || c->types[i]==type) {
        c->outputs&=(uint16_t)~((uint16_t)1U<<i); c->types[i]=0;
    }
    return MB_APPLIED;
}
uint8_t mb_port_a(const mb_controller *c)
{
    uint8_t i, port=(uint8_t)(c->aux&7);
    for (i=0;i<4;++i) if (c->outputs&((uint16_t)1U<<(8+i))) port|=(uint8_t)(1U<<(7-i));
    return port;
}
uint8_t mb_bcd(uint8_t port)
{ return (uint8_t)(((port>>2)&3)|((port&3)<<2)); }
static uint16_t advance_to(uint16_t value, uint16_t elapsed, uint16_t limit)
{
    /* Compare before adding: AVR unsigned-int arithmetic is only 16 bits. */
    return elapsed >= limit-value ? limit : value+elapsed;
}
void mb_power_tick(mb_power_button *b, uint8_t level, uint16_t elapsed)
{
    level=level!=0;
    if (b->startup<5000) { b->startup=advance_to(b->startup,elapsed,5000); b->candidate=b->stable=level; return; }
    if (level!=b->candidate) { b->candidate=level; b->debounce=0; }
    else if (b->debounce<20) {
        b->debounce=(uint8_t)advance_to(b->debounce,elapsed,20);
        if (b->debounce==20 && b->stable!=level) {
            b->stable=level;
            if (level) b->pressed=1;
            else if (b->pressed) { b->pressed=0; b->waiting=1; b->delay=0; }
        }
    }
    if (b->waiting) {
        b->delay=advance_to(b->delay,elapsed,1000);
        if (b->delay>=1000) { b->pending=1; b->waiting=0; }
    }
}
