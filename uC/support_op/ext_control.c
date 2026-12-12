#include "ext_control.h"

#include <avr/io.h>

/* Bit positions in the original RUN/INBAND antenna routing tables. */
enum {
    INBAND_FOOTSWITCH = 0, RUN_FOOTSWITCH, INBAND_RX_RUN_ANT,
    INBAND_RX_RX_ANT, RUN_RX_RX_ANT, INBAND_TX_RUN_ANT
};
enum { K4_K12 = 6, K11, K10, K9, K8, K5_K6, K3 };

uint8_t ext_control_read_inputs(void)
{
    const uint8_t port_a = PINA;
    const uint8_t port_b = PINB;
    const uint8_t port_d = PIND;
    const uint8_t port_f = PINF;
    uint8_t switches = 0;

    if (!(port_f & _BV(PF4))) switches |= _BV(INBAND_FOOTSWITCH);
    if (!(port_d & _BV(PD7))) switches |= _BV(RUN_FOOTSWITCH);
    if (!(port_b & _BV(PB5))) switches |= _BV(RUN_RX_RX_ANT);
    if (!(port_f & _BV(PF2))) switches |= _BV(INBAND_TX_RUN_ANT);

    /* With PA3 low, the three-position INBAND RX switch selects its TX antenna. */
    if (port_a & _BV(PA3)) {
        switches |= (port_f & _BV(PF3)) ? _BV(INBAND_RX_RUN_ANT) : _BV(INBAND_RX_RX_ANT);
    }
    return switches;
}

uint8_t ext_control_get_priority_state(void)
{
    const uint8_t priority = (PIND >> PD5) & 3;
    /* 1 = RUN wins, 2 = INBAND wins, both other positions = first wins. */
    return priority == 3 ? 0 : priority;
}

uint8_t ext_control_get_openasc_ptt_in(void)
{
    return !(PIND & _BV(PD4));
}

void ext_control_run_ptt_asc_set(void)
{
    PORTB &= ~_BV(PB4);
}

void ext_control_run_ptt_asc_clr(void)
{
    PORTB |= _BV(PB4);
}

void ext_control_run_ptt_radio_set(void)
{
    PORTG |= _BV(PG3) | _BV(PG0);  /* RUN radio and local indicator */
    PORTF |= _BV(PF5);             /* Indicator on the other box */
}

void ext_control_run_ptt_radio_clr(void)
{
    PORTG &= ~(_BV(PG3) | _BV(PG0));
    PORTF &= ~_BV(PF5);
}

void ext_control_inband_ptt_radio_set(void)
{
    PORTF |= _BV(PF1) | _BV(PF6);  /* INBAND radio and local indicator */
    PORTG |= _BV(PG1);             /* Indicator on the other box */
}

void ext_control_inband_ptt_radio_clr(void)
{
    PORTF &= ~(_BV(PF1) | _BV(PF6));
    PORTG &= ~_BV(PG1);
}

void ext_control_run_ptt_amp_set(void)
{
    PORTB |= _BV(PB7);
}

void ext_control_run_ptt_amp_clr(void)
{
    PORTB &= ~_BV(PB7);
}

void ext_control_inband_ptt_amp_set(void)
{
    PORTF |= _BV(PF0);
}

void ext_control_inband_ptt_amp_clr(void)
{
    PORTF &= ~_BV(PF0);
}

void ext_control_apply_relays(uint16_t output)
{
    uint8_t port_e_relays = 0;
    if (output & _BV(K3))    port_e_relays |= _BV(PE2);
    if (output & _BV(K10))   port_e_relays |= _BV(PE3);
    if (output & _BV(K11))   port_e_relays |= _BV(PE4);
    if (output & _BV(K9))    port_e_relays |= _BV(PE5);
    if (output & _BV(K8))    port_e_relays |= _BV(PE6);
    if (output & _BV(K5_K6)) port_e_relays |= _BV(PE7);
    PORTE = (PORTE & (_BV(PE0) | _BV(PE1))) | port_e_relays;

    if (output & _BV(K4_K12)) {
        PORTB |= _BV(PB0);
        PORTA |= _BV(PA6);
    } else {
        PORTB &= ~_BV(PB0);
        PORTA &= ~_BV(PA6);
    }
}

void ext_control_relay_transfer_set(void)
{
    PORTA = (PORTA & ~_BV(PA5)) | _BV(PA4);
}

void ext_control_relay_transfer_clr(void)
{
    PORTA = (PORTA & ~_BV(PA4)) | _BV(PA5);
}

void ext_control_relay_transfer_clear_all(void)
{
    PORTA &= ~(_BV(PA4) | _BV(PA5));
}

void ext_control_heartbeat_toggle(void)
{
    PORTA ^= _BV(PA0);
}
