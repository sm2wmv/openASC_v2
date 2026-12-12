/* Exercise the inband board at its GPIO boundary in hardware timer ticks. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "support_op/controller.h"

uint8_t PINA, PINB, PIND, PINF;
uint8_t PORTA, PORTB, PORTE, PORTF, PORTG;

enum {
    run_switch = 1u << 7, inband_switch = 1u << 4, openasc_return = 1u << 4,
    openasc_request = 1u << 4, run_radio = 1u << 3, inband_radio = 1u << 1,
    run_amp = 1u << 7, inband_amp = 1u, use_run_antenna = 1u << 2,
    run_led_on_run = 1u << 0, run_led_on_inband = 1u << 5,
    inband_led_on_run = 1u << 1, inband_led_on_inband = 1u << 6,
    feedback_check = 60, last_feedback_tick = 90, radio_lead_time = 120
};

static unsigned run_keyed_ticks, inband_keyed_ticks;

static void tick(void)
{
    uint8_t run_keyed, inband_keyed;
    support_op_tick();
    run_keyed = (PORTG & run_radio) != 0;
    inband_keyed = (PORTF & inband_radio) != 0;
    assert(!(run_keyed && inband_keyed));
    assert(((PORTG & run_led_on_run) != 0) == run_keyed);
    assert(((PORTF & run_led_on_inband) != 0) == run_keyed);
    assert(((PORTG & inband_led_on_run) != 0) == inband_keyed);
    assert(((PORTF & inband_led_on_inband) != 0) == inband_keyed);
    run_keyed_ticks += run_keyed;
    inband_keyed_ticks += inband_keyed;
}

static void advance(unsigned ticks)
{
    while (ticks--) tick();
}

static void reset_board(void)
{
    PINB = PIND = PINF = UINT8_MAX;
    PINA = PORTA = PORTB = PORTE = PORTF = PORTG = 0;
    support_op_init();
    advance(80);
    assert((PORTB & openasc_request) && !(PORTB & run_amp));
    assert(!(PORTG & run_radio) && !(PORTF & (inband_radio | inband_amp)));
    run_keyed_ticks = inband_keyed_ticks = 0;
}

static void wait_for_request(uint8_t wanted)
{
    unsigned ticks = 0;
    while ((!(PORTB & openasc_request)) != wanted && ticks++ < 25) tick();
    assert((!(PORTB & openasc_request)) == wanted);
}

static void release_run(void)
{
    PIND |= run_switch;
    wait_for_request(0);
    PIND |= openasc_return;
    advance(180);
    assert(!(PORTG & run_radio) && !(PORTB & run_amp));
}

static void inband_to_run_handoff(unsigned gap)
{
    unsigned before;
    PINF &= (uint8_t)~inband_switch;
    advance(200);
    assert((PORTF & inband_radio) && (PORTF & inband_amp) && (PORTB & openasc_request));
    assert(!(PORTG & run_radio));
    PINF |= inband_switch;
    advance(gap);

    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    before = run_keyed_ticks;
    advance(3);
    PIND &= (uint8_t)~openasc_return;
    advance(radio_lead_time - 4);
    assert(before == run_keyed_ticks);
    advance(12);
    assert((PORTG & run_radio) && (PORTB & run_amp));
    assert(!(PORTF & inband_radio));
    release_run();
}

/* The first tick on which the return is sampled low is arrival. Check the
 * actual output on both sides of the expected keying edge. */
static void check_feedback_arrival(unsigned arrival)
{
    unsigned request_ticks = 0;
    unsigned key_tick = arrival <= feedback_check ? radio_lead_time : arrival + feedback_check;
    PIND &= (uint8_t)~run_switch;
    while ((PORTB & openasc_request) && request_ticks < 12) {
        tick();
        ++request_ticks;
    }
    assert(!(PORTB & openasc_request));
    advance(arrival - 1);
    PIND &= (uint8_t)~openasc_return;
    advance(key_tick - arrival);
    assert(!run_keyed_ticks && (PORTB & run_amp));
    tick();
    assert(run_keyed_ticks == 1 && (PORTG & run_radio));
    assert(request_ticks + key_tick <= 162);
}

static void timeout_requires_new_request(void)
{
    unsigned before = run_keyed_ticks;
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    advance(29);
    assert(!(PORTB & run_amp));
    tick();
    assert(PORTB & run_amp);
    advance(last_feedback_tick - 30);
    PIND &= (uint8_t)~openasc_return;
    advance(radio_lead_time + 30);
    assert(before == run_keyed_ticks);
    assert(!(PORTB & run_amp));
    release_run();

    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    advance(feedback_check - 1);
    PIND &= (uint8_t)~openasc_return;
    advance(radio_lead_time);
    assert(PORTG & run_radio);
    release_run();
}

static void release_while_waiting(uint8_t confirm)
{
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    advance(feedback_check + 2);
    if (confirm) PIND &= (uint8_t)~openasc_return;
    advance(4);
    PIND |= run_switch;
    wait_for_request(0);
    PIND |= openasc_return;
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    advance(last_feedback_tick - 1);
    PIND &= (uint8_t)~openasc_return;
    advance(feedback_check);
    assert(!run_keyed_ticks);
    tick();
    assert(run_keyed_ticks == 1);
}

static void handoff_while_waiting_for_feedback(void)
{
    unsigned elapsed;
    /* Select RUN priority and route the INBAND operator through the RUN amp.
     * Both operators consequently use the same physical FOOTSW request. */
    PIND &= (uint8_t)~(1u << 6);
    PINF &= (uint8_t)~use_run_antenna;
    advance(30);
    PINF &= (uint8_t)~inband_switch;
    wait_for_request(1);
    advance(feedback_check);
    PIND &= (uint8_t)~run_switch;
    advance(last_feedback_tick - feedback_check - 1);
    assert(!(PORTB & openasc_request));
    PIND &= (uint8_t)~openasc_return;
    /* The later RUN selection must also get its own full radio lead. */
    advance(feedback_check + radio_lead_time - last_feedback_tick);
    assert(!run_keyed_ticks && !inband_keyed_ticks);
    for (elapsed = 0; elapsed < 20 && !run_keyed_ticks; ++elapsed) tick();
    assert(run_keyed_ticks == 1 && !inband_keyed_ticks && (PORTB & run_amp));
}

static void late_feedback_lost_on_keying_tick(void)
{
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    advance(last_feedback_tick - 1);
    PIND &= (uint8_t)~openasc_return;
    advance(feedback_check);
    PIND |= openasc_return;
    tick();
    PIND &= (uint8_t)~openasc_return;
    advance(300);
    assert(!run_keyed_ticks && !(PORTB & run_amp));
}

static void feedback_loss_while_keyed(void)
{
    unsigned before;
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    PIND &= (uint8_t)~openasc_return;
    advance(160);
    assert(PORTG & run_radio);
    PIND |= openasc_return;
    advance(feedback_check + 50);
    assert(!(PORTG & run_radio) && !(PORTB & run_amp));
    before = run_keyed_ticks;
    PIND &= (uint8_t)~openasc_return;
    advance(180);
    assert(run_keyed_ticks == before);
    release_run();
}

static void feedback_loss_before_radio_keys(void)
{
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    PIND &= (uint8_t)~openasc_return;
    advance(feedback_check + 5);
    PIND |= openasc_return;
    advance(radio_lead_time);
    assert(run_keyed_ticks == 0 && !(PORTB & run_amp));
    release_run();
}

static void release_during_radio_delay(void)
{
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    PIND &= (uint8_t)~openasc_return;
    advance(45);
    assert((PORTB & run_amp) && !(PORTG & run_radio));
    release_run();
    assert(run_keyed_ticks == 0);
}

static void normal_release_order(void)
{
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    PIND &= (uint8_t)~openasc_return;
    advance(radio_lead_time + 2);
    assert((PORTB & run_amp) && (PORTG & run_radio));
    PIND |= run_switch;
    wait_for_request(0);
    PIND |= openasc_return;
    advance(8);
    assert((PORTB & run_amp) && (PORTG & run_radio));
    advance(4);
    assert((PORTB & run_amp) && !(PORTG & run_radio));
    advance(10);
    assert(!(PORTB & run_amp) && !(PORTG & run_radio));
}

static void overlapping_footswitches(void)
{
    PINF &= (uint8_t)~inband_switch;
    advance(160);
    PIND &= (uint8_t)~run_switch;
    advance(160);
    assert((PORTF & inband_radio) && (PORTB & openasc_request));
    /* A RUN RX-selector change must preserve the first operator's grant. */
    PINB &= (uint8_t)~(1u << 5);
    advance(160);
    assert((PORTF & inband_radio) && (PORTB & openasc_request));
    PINF |= inband_switch;
    wait_for_request(1);
    advance(3);
    PIND &= (uint8_t)~openasc_return;
    advance(radio_lead_time);
    assert((PORTG & run_radio) && !(PORTF & inband_radio));
    release_run();
}

static void rapid_rekey(void)
{
    unsigned before;
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    PIND &= (uint8_t)~openasc_return;
    advance(160);
    assert(PORTG & run_radio);
    PIND |= run_switch;
    wait_for_request(0);
    PIND |= openasc_return;
    /* Press again while the previous radio/amplifier release is pending. */
    PIND &= (uint8_t)~run_switch;
    wait_for_request(1);
    advance(3);
    PIND &= (uint8_t)~openasc_return;
    before = run_keyed_ticks;
    advance(radio_lead_time - 4);
    assert(run_keyed_ticks == before);
    advance(4);
    assert((PORTG & run_radio) && (PORTB & run_amp));
    release_run();
}

/* Inband can use the run antenna and run amp while transmitting on its own
 * radio. This routing also requires the openASC return. */
static void inband_on_run_path(void)
{
    unsigned before;
    PINF &= (uint8_t)~use_run_antenna;
    advance(80);
    PINF &= (uint8_t)~inband_switch;
    wait_for_request(1);
    before = inband_keyed_ticks;
    advance(180);
    assert(inband_keyed_ticks == before && !(PORTB & run_amp));
    PINF |= inband_switch;
    wait_for_request(0);
    advance(100);

    PINF &= (uint8_t)~inband_switch;
    wait_for_request(1);
    advance(last_feedback_tick - 1);
    PIND &= (uint8_t)~openasc_return;
    advance(feedback_check);
    assert(inband_keyed_ticks == before);
    tick();
    assert((PORTF & inband_radio) && (PORTB & run_amp));
    assert(!(PORTG & run_radio));
    PINF |= inband_switch;
    wait_for_request(0);
    PIND |= openasc_return;
    PINF |= use_run_antenna;
    advance(180);
}

static void independent_inband_timing(void)
{
    unsigned elapsed;
    PINF &= (uint8_t)~inband_switch;
    for (elapsed = 0; elapsed < 42 && !(PORTF & inband_amp); ++elapsed) tick();
    /* A stable key takes 11 or 12 ticks to recognize; its amp leads at +30. */
    assert(elapsed >= 41 && (PORTF & inband_amp));
    advance(89);
    assert(!inband_keyed_ticks);
    tick();
    assert(inband_keyed_ticks == 1 && (PORTB & openasc_request));
}

int main(void)
{
    unsigned gap, arrival, phase;
    /* The archived build loses calls in narrow, polling-phase-dependent gaps
     * despite receiving TX ACTIVE only three ticks after the request. */
    for (gap = 35; gap <= 140; ++gap) {
        reset_board();
        inband_to_run_handoff(gap);
    }
    for (phase = 0; phase < 256; ++phase) {
        for (arrival = 1; arrival <= last_feedback_tick; ++arrival) {
            reset_board();
            advance(phase);
            check_feedback_arrival(arrival);
        }
    }
    reset_board();
    timeout_requires_new_request();
    reset_board();
    release_while_waiting(0);
    reset_board();
    release_while_waiting(1);
    reset_board();
    handoff_while_waiting_for_feedback();
    reset_board();
    late_feedback_lost_on_keying_tick();
    reset_board();
    feedback_loss_while_keyed();
    reset_board();
    feedback_loss_before_radio_keys();
    reset_board();
    release_during_radio_delay();
    reset_board();
    normal_release_order();
    reset_board();
    overlapping_footswitches();
    reset_board();
    rapid_rekey();
    reset_board();
    inband_on_run_path();
    reset_board();
    independent_inband_timing();
    puts("Inband PTT: on-time and late keying, cutoff, lost feedback, rekey, clock wrap, and both radio routes passed");
    return 0;
}
