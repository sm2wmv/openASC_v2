/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2011 Mikael Larsmark, SM2WMV.
 */
#include <avr/io.h>
#include "ext_control.h"
static uint16_t inputs,previous_sample,sequence_start;
static uint8_t selected_band,previous_band,active_band,mains,hv,sequence;
enum { IDLE, PRE_TX, TX, WAIT_PTT_RELEASE, POST_TX };
uint8_t ext_control_remote_ptt_pressed(void) { return !(PINA&1u); }
static uint16_t sample_inputs(void)
{
    uint16_t value=0;
    if(!(PINA&(1u<<1))) value|=1u<<EXT_CONTROL_MODE_SW_BIT;
    if(ext_control_remote_ptt_pressed()) value|=1u<<EXT_CONTROL_DISPLAY_UP_BIT;
    if(!(PINK&(1u<<0))) value|=1u<<EXT_CONTROL_DISPLAY_DOWN_BIT;
    if(!(PINK&(1u<<1))) value|=1u<<EXT_CONTROL_SAVE_BIT;
    if(!(PINK&(1u<<2))) value|=1u<<EXT_CONTROL_RECALL_BIT;
    if(!(PINA&(1u<<7))) value|=1u<<EXT_CONTROL_TUNE_UP_BIT;
    if(!(PINA&(1u<<6))) value|=1u<<EXT_CONTROL_TUNE_DOWN_BIT;
    if(!(PINA&(1u<<5))) value|=1u<<EXT_CONTROL_LOAD_UP_BIT;
    if(!(PINA&(1u<<4))) value|=1u<<EXT_CONTROL_LOAD_DOWN_BIT;
    if(!(PINA&(1u<<3))) value|=1u<<EXT_CONTROL_SEGMENT_HIGH_BIT;
    if(!(PINA&(1u<<2))) value|=1u<<EXT_CONTROL_SEGMENT_LOW_BIT;
    return value;
}
static uint8_t sample_band(void)
{
    uint8_t bits=((uint8_t)~PINK>>3)&15u;
    bits|=((uint8_t)~PINE&12u)<<2;
    /* Neither contact, or overlapping contacts while turning, is not a band. */
    switch(bits) {
    case 1: return BAND_160M; case 2: return BAND_80M; case 4: return BAND_40M;
    case 8: return BAND_20M; case 16: return BAND_15M; case 32: return BAND_10M;
    default: return BAND_UNDEFINED;
    }
}
void ext_control_init(void)
{
    inputs=previous_sample=sample_inputs(); selected_band=previous_band=sample_band();
    active_band=0; mains=hv=sequence=0; sequence_start=0;
    PORTJ&=~((1u<<0)|(1u<<3)|(1u<<5)|(1u<<6)); PORTE&=~(1u<<6); PORTC&=3u;
}
uint16_t ext_control_poll_inputs(void)
{
    uint16_t sample=sample_inputs(),stable=(uint16_t)~(sample^previous_sample);
    uint16_t next=(inputs&~stable)|(sample&stable),changed=inputs^next;
    uint8_t band=sample_band();
    previous_sample=sample; inputs=next;
    if(band==previous_band && selected_band!=band) {
        selected_band=band; changed|=1u<<EXT_CONTROL_BAND_CHANGE_BIT;
    }
    previous_band=band; return changed;
}
uint16_t ext_control_get_curr_state(void) { return inputs; }
uint8_t ext_control_get_current_band_pos(void) { return selected_band; }
uint8_t ext_control_get_active_band(void) { return active_band; }
uint8_t ext_control_get_ptt_input_state(void) { return !(PING&(1u<<5)); }
uint8_t ext_control_get_ptt_status(void) { return sequence==PRE_TX || sequence==TX; }
uint8_t ext_control_switching_blocked(void) { return sequence!=IDLE || ext_control_get_ptt_input_state(); }
#ifdef OPENASC_FINNPA_HOLD
uint8_t ext_control_maintenance_idle(void)
{
    /* Check commanded outputs, not external contact feedback. Ignore the
     * maintained mode and segment switches. Include raw and sampled keys
     * so a last-moment press cannot turn into a jog after release. */
    const uint16_t buttons=(1u<<EXT_CONTROL_DISPLAY_UP_BIT)|
        (1u<<EXT_CONTROL_TUNE_UP_BIT)|(1u<<EXT_CONTROL_TUNE_DOWN_BIT)|
        (1u<<EXT_CONTROL_LOAD_UP_BIT)|(1u<<EXT_CONTROL_LOAD_DOWN_BIT)|
        (1u<<EXT_CONTROL_SAVE_BIT)|(1u<<EXT_CONTROL_RECALL_BIT);
    return !mains && !hv && !ext_control_switching_blocked() &&
        !(PORTJ&((1u<<0)|(1u<<3)|(1u<<5)|(1u<<6))) && !(PORTE&(1u<<6)) &&
        !((sample_inputs()|inputs|previous_sample)&buttons);
}
#endif
uint8_t ext_control_set_mains_on(void)
{
    if(ext_control_switching_blocked()) return 0;
    PORTJ&=~(1u<<6); hv=0; PORTJ|=1u<<5; mains=1; return 1;
}
uint8_t ext_control_set_mains_off(void)
{
    if(ext_control_switching_blocked()) return 0;
    PORTJ&=~((1u<<6)|(1u<<5)); mains=hv=0; return 1;
}
uint8_t ext_control_set_hv_on(void)
{
    if(!mains || ext_control_switching_blocked()) return 0;
    PORTJ|=1u<<6; hv=1; return 1;
}
uint8_t ext_control_set_hv_off(void)
{
    if(ext_control_switching_blocked()) return 0;
    PORTJ&=~(1u<<6); hv=0; return 1;
}
uint8_t ext_control_activate_band_relay(uint8_t band)
{
    uint8_t output;
    switch(band) {
    case BAND_160M: output=1u<<4; break; case BAND_80M: output=1u<<3; break;
    case BAND_40M: output=1u<<2; break; case BAND_20M: output=1u<<5; break;
    case BAND_15M: output=1u<<6; break; case BAND_10M: output=1u<<7; break;
    default: return 0;
    }
    if(ext_control_switching_blocked()) return 0;
    /* One write, with no unnecessary all-relays-off pulse on an unchanged band. */
    PORTC=(PORTC&3u)|output; active_band=band; return 1;
}
void ext_control_ptt_service(uint8_t requested,uint16_t now)
{
    requested=requested && mains && hv;
    if(requested) {
        if(sequence==IDLE || sequence==POST_TX) {
            PORTJ|=1u<<0; sequence_start=now; sequence=PRE_TX;
        }
        if(sequence==PRE_TX && (uint16_t)(now-sequence_start)>=INTERVAL_PRE_TIME_GRID) {
            PORTJ|=1u<<3; sequence=TX;
        }
        PORTE|=1u<<6;
    } else {
        PORTJ&=~(1u<<3); PORTE&=~(1u<<6);
        /* A fault removes grid immediately. Keep an already keyed TX/RX
         * relay closed until the external PTT drops, then start its tail. */
        if(sequence==PRE_TX || sequence==TX || sequence==WAIT_PTT_RELEASE) {
            if(ext_control_get_ptt_input_state()) { sequence=WAIT_PTT_RELEASE; return; }
            sequence=POST_TX; sequence_start=now;
        }
        if(sequence==POST_TX && (uint16_t)(now-sequence_start)>=INTERVAL_POST_TIME_TXRX) {
            PORTJ&=~(1u<<0); sequence=IDLE;
        }
    }
}
void ext_control_out_of_bounds_active(void) { PORTG|=1u<<2; }
void ext_control_out_of_bounds_deactive(void) { PORTG&=~(1u<<2); }
