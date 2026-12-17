/* SPDX-License-Identifier: GPL-2.0-or-later
 * KS0108 driver, originally Copyright (C) 2001-2003 Pascal Stang,
 * modified by Mikael Larsmark. AVR port-interface implementation.
 */
#include <avr/io.h>
#include "ks0108.h"
#include "glcd.h"
#include <util/delay.h>

#ifndef GLCD_PORT_INTERFACE
#error This board requires the KS0108 GPIO interface
#endif

GrLcdStateType GrLcdState;
static u08 fault;

/* A disconnected/stuck LCD must not stop relay, input or communications work. */
#define LCD_BUSY_POLLS 1024u
static void settle(void)
{
    __asm__ __volatile__("nop\n\tnop\n\tnop\n\tnop\n\tnop\n\tnop\n\tnop\n\tnop");
}

void glcd_controller_select(u08 controller)
{
    GLCD_CTRL_PORT &= (u08)~((1u << GLCD_CTRL_CS0) | (1u << GLCD_CTRL_CS1));
    if (controller == 0) sbi(GLCD_CTRL_PORT, GLCD_CTRL_CS0);
    else if (controller == 1) sbi(GLCD_CTRL_PORT, GLCD_CTRL_CS1);
}

void glcd_busy_wait(u08 controller)
{
    unsigned int remaining = LCD_BUSY_POLLS;
    if (fault) return;
    if (controller >= GLCD_NUM_CONTROLLERS) { fault = 1; return; }
    glcd_controller_select(controller);
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_RS);
    GLCD_DATA_DDR = 0;
    GLCD_DATA_PORT = 0xff;
    sbi(GLCD_CTRL_PORT, GLCD_CTRL_RW);
    while (remaining--) {
        sbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
        settle();
        if (!(GLCD_DATA_PIN & GLCD_STATUS_BUSY)) {
            cbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
            break;
        }
        cbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
        settle();
        if (!remaining) fault = 1;
    }
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_RW);
    GLCD_DATA_DDR = 0xff;
}

u08 glcd_is_ready(void) { return !fault; }

void glcd_control_write(u08 controller, u08 data)
{
    glcd_busy_wait(controller);
    if (fault) return;
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_RS);
    GLCD_DATA_PORT = data;
    sbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
    settle();
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
}

static u08 read_register(u08 controller, u08 data_register)
{
    u08 data;
    glcd_busy_wait(controller);
    if (fault) return 0;
    if (data_register) sbi(GLCD_CTRL_PORT, GLCD_CTRL_RS);
    else cbi(GLCD_CTRL_PORT, GLCD_CTRL_RS);
    GLCD_DATA_DDR = 0;
    sbi(GLCD_CTRL_PORT, GLCD_CTRL_RW);
    sbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
    settle();
    data = GLCD_DATA_PIN;
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_RW);
    GLCD_DATA_DDR = 0xff;
    return data;
}

u08 glcd_control_read(u08 controller) { return read_register(controller, 0); }

static void advance_address(void)
{
    if (++GrLcdState.lcdXAddr == GLCD_XPIXELS)
        glcd_set_address(0, (GrLcdState.lcdYAddr + 1u) & 7u);
}

void glcd_data_write(u08 data)
{
    u08 controller = GrLcdState.lcdXAddr / 64u;
    glcd_busy_wait(controller);
    if (fault) return;
    sbi(GLCD_CTRL_PORT, GLCD_CTRL_RS);
    GLCD_DATA_PORT = data;
    sbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
    settle();
    cbi(GLCD_CTRL_PORT, GLCD_CTRL_E);
    advance_address();
}

u08 glcd_data_read(void)
{
    u08 data = read_register(GrLcdState.lcdXAddr / 64u, 1);
    if (!fault) advance_address();
    return data;
}

void glcd_set_x_address(u08 x)
{
    u08 controller;
    if (x >= GLCD_XPIXELS) return;
    GrLcdState.lcdXAddr = x;
    for (controller = 0; controller < GLCD_NUM_CONTROLLERS; ++controller) {
        u08 local_x = (x / 64u == controller) ? x % 64u : 0;
        glcd_control_write(controller, GLCD_SET_Y_ADDR | local_x);
        GrLcdState.ctrlr[controller].xAddr = local_x;
    }
}

void glcd_set_y_address(u08 page)
{
    u08 controller;
    if (page >= 8) return;
    GrLcdState.lcdYAddr = page;
    for (controller = 0; controller < GLCD_NUM_CONTROLLERS; ++controller)
        glcd_control_write(controller, GLCD_SET_PAGE | page);
}

u08 glcd_get_x_address(void) { return GrLcdState.lcdXAddr; }
u08 glcd_get_y_address(void) { return GrLcdState.lcdYAddr; }
void glcd_set_address(u08 x, u08 page) { glcd_set_y_address(page); glcd_set_x_address(x); }
void glcd_start_line(u08 start)
{
    glcd_control_write(0, GLCD_START_LINE | (start & 63u));
    glcd_control_write(1, GLCD_START_LINE | (start & 63u));
}
void glcd_home(void) { glcd_start_line(0); glcd_set_address(0, 0); }
void glcd_goto_char(u08 line, u08 col) { if (col < 22) glcd_set_address(col * 6u, line); }
void glcd_clear_screen(void) { glcd_clear(); }
void glcd_reset(u08 active)
{
    if (active) cbi(GLCD_CTRL_PORT, GLCD_CTRL_RESET);
    else sbi(GLCD_CTRL_PORT, GLCD_CTRL_RESET);
}

void glcd_init_hw(void)
{
    /* Preserve PK6/PK7 (panel LEDs). This display has exactly two controllers. */
    GLCD_CTRL_PORT &= 0xc0;
    GLCD_CTRL_DDR |= 0x3f;
    GLCD_DATA_PORT = 0;
    GLCD_DATA_DDR = 0xff;
}

void glcd_recover(void)
{
    fault = 0;
    glcd_init_hw();
    glcd_reset(1);
    _delay_us(10);
    glcd_reset(0);
    _delay_us(10);
    glcd_control_write(0, GLCD_ON_CTRL | GLCD_ON_DISPLAY);
    glcd_control_write(1, GLCD_ON_CTRL | GLCD_ON_DISPLAY);
    glcd_home();
}

void glcd_init(void) { glcd_recover(); glcd_clear(); }
void glcd_delay(u16 count) { while (count--) _delay_us(6); }
