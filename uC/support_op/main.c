#include <avr/interrupt.h>
#include "controller.h"
#include "init.h"

ISR(TIMER0_COMP_vect)
{
    support_op_tick();
}

int main(void)
{
    cli();
    init_ports();
    support_op_init();
    init_timer_0();
    sei();
    for (;;) {
        /* Timer0 owns the GPIO and all sequence deadlines. */
    }
}
