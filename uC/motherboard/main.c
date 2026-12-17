/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 * Foreground controller; interrupts only move bytes/bits and advance time.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>
#include "controller.h"
#include "keyboard.h"
#include "init.h"
#include "usart.h"
#include "../atomic.h"
#include "../internal_comm.h"
#include "../internal_comm_commands.h"
#include "../comm_interface.h"
#include "../millisecond_clock.h"
#ifdef OPENASC_UPDATES
#include "../bootloader/handoff.h"
#endif

static mb_controller controller;
static mb_power_button button;
static volatile uint32_t ticks;
static uint8_t bcd_pending;

static void apply_outputs(void)
{
    /* PA3 belongs to the PS/2 ISR. Preserve it atomically during relay updates. */
    OPENASC_ATOMIC {
        PORTC = (uint8_t)controller.outputs;
        PORTA = (PORTA & (1u << 3)) | mb_port_a(&controller);
        PORTF = (PORTF & (uint8_t)~0x30u) |
            ((controller.aux & (1u << 3)) ? (1u << 5) : 0) |
            ((controller.aux & (1u << 4)) ? (1u << 4) : 0);
        if (controller.power) PORTB |= (1u << 7);
        else PORTB &= (uint8_t)~(1u << 7);
    }
}

static void receive_internal(struct_comm_interface_msg message)
{
#ifdef OPENASC_UPDATES
    if(message.cmd==INT_COMM_FIRMWARE) {
        const uint8_t *hello=(const uint8_t *)message.data;
        if(fw_hello(hello,message.length) && hello[5]==FW_MOTHERBOARD &&
           controller.power && boot_installed(FW_MOTHERBOARD)) {
            /* A hardware reset could release the supply relay. Quiesce the
             * application and enter the installed boot reset vector directly. */
            cli();
            TIMSK=0; TCCR0=0; EIMSK=0; UCSR0B=0; UCSR1B=0;
            init_ports();
            boot_handoff(hello);
            __asm__ __volatile__("jmp 0x1e000");
        }
        return;
    }
#endif
    mb_result result = mb_command(&controller, message.cmd, message.length, (uint8_t *)message.data);
    if (result == MB_APPLIED) apply_outputs();
    else if (result == MB_READ_BCD) bcd_pending = 1;
    else if (result == MB_FORWARD_PC)
        comm_interface_add_tx_message(message.cmd, message.length, message.data);
}

int main(void)
{
    uint32_t last = 0;
    cli();
    init_ports();
    mb_init(&controller);
    apply_outputs();
    internal_comm_init(receive_internal, 0);
    /* The original motherboard ignores incoming application PC commands. */
    comm_interface_init(0, 0);
    usart0_init(15); /* 57600 8N1 */
    usart1_init(47); /* 19200 8N1 */
    keyboard_init();
    init_timer_0();
    sei();
    for (;;) {
        uint32_t now, elapsed;
        OPENASC_ATOMIC { now = ticks; }
        elapsed = now - last;
        last = now;
        if (elapsed) mb_power_tick(&button, (PINB & (1u << 6)) != 0,
                                   elapsed > UINT16_MAX ? UINT16_MAX : (uint16_t)elapsed);
        internal_comm_poll_rx_queue();
        internal_comm_poll_tx_queue();
        comm_interface_poll_rx_queue();
        comm_interface_poll_tx_queue();
        keyboard_poll(now);
        if (button.pending && internal_comm_add_tx_message(INT_COMM_TURN_DEVICE_OFF, 0, 0))
            button.pending = 0;
        if (bcd_pending) {
            char value = mb_bcd(PINF);
            if (internal_comm_add_tx_message(INT_COMM_GET_BAND_BCD_STATUS, 1, &value)) bcd_pending = 0;
        }
    }
}

ISR(TIMER0_COMP_vect)
{
    static uint8_t fraction=MILLISECOND_CLOCK_INITIAL_FRACTION;
    OCR0=millisecond_clock_next(&fraction);
    ++ticks;
    internal_comm_1ms_timer();
    comm_interface_1ms_tick();
}
