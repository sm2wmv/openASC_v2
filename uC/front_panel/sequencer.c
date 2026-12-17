/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2008 Mikael Larsmark, SM2WMV.
 */
#include <string.h>
#include "sequencer.h"
#include "ptt_engine.h"
#include "radio_interface.h"
#include "eeprom.h"
#include "main.h"
#include "../event_queue.h"
static struct_ptt configuration;
static ptt_engine engine;
static uint8_t applied;
static void apply(void)
{
    uint8_t changed = applied ^ engine.outputs;
    applied = engine.outputs;
    /* TX-active precedes radio/amp activation. Radio/amp release precedes TX. */
    if ((changed & 8u) && (applied & 8u)) radio_tx_active();
    /* For equal release deadlines, remove radio drive before amplifier PTT. */
    if ((changed & 1u) && !(applied & 1u)) radio_ptt_deactive();
    if (changed & 2u) { if (applied & 2u) radio_amp_ptt_active(); else radio_amp_ptt_deactive(); }
    if ((changed & 1u) && (applied & 1u)) radio_ptt_active();
    if (changed & 4u) {
        uint8_t high = (applied & 4u) ? !!(configuration.ptt_input & (1u<<PTT_INPUT_INHIBIT_POLARITY)) :
                                      !(configuration.ptt_input & (1u<<PTT_INPUT_INHIBIT_POLARITY));
        if (high) radio_inhibit_high(); else radio_inhibit_low();
    }
    if ((changed & 8u) && !(applied & 8u)) radio_tx_deactive();
}
void sequencer_poll(void)
{
    /* RADIO_TX is the expected state while active. A genuine inhibit (e.g.
     * amplifier no longer ready) cancels pending activation and releases PTT. */
    if(main_get_inhibit_state()==INHIBIT_NOT_OK_TO_SEND) ptt_engine_lock(&engine,event_queue_time());
    ptt_engine_poll(&engine, &configuration, main_get_inhibit_state() == INHIBIT_OK_TO_SEND, event_queue_time());
    apply();
}
static void input(uint8_t source, uint8_t pressed)
{
    if (pressed) main_update_critical_list();
    ptt_engine_input(&engine, source, pressed);
    sequencer_poll();
}
void sequencer_load_eeprom(void)
{
    eeprom_get_ptt_data(&configuration);
    memset(&engine, 0, sizeof engine); applied = 0;
    /* Establish the configured idle polarity before accepting any PTT input. */
    if(configuration.ptt_input & (1u<<PTT_INPUT_INHIBIT_POLARITY)) radio_inhibit_low();
    else radio_inhibit_high();
}
struct_ptt *sequencer_get_ptt_ptr(void) { return &configuration; }
unsigned char sequencer_get_ptt_active(void)
{ return engine.phase == PTT_TRANSMITTING ? engine.held & (uint8_t)~engine.suppressed : 0; }
unsigned char sequencer_ptt_active(void) { return sequencer_get_ptt_active(); }
unsigned char sequencer_inputs_held(void)
{
    uint8_t enabled=0;
    if(configuration.ptt_input&(1u<<PTT_INPUT_FOOTSWITCH)) enabled|=(1u<<PTT_ACTIVE_FOOTSWITCH)|(1u<<PTT_ACTIVE_REMOTE);
    if(configuration.ptt_input&(1u<<PTT_INPUT_COMPUTER_RTS)) enabled|=1u<<PTT_ACTIVE_COMPUTER_RTS;
    return engine.held&enabled;
}
void sequencer_footsw_pressed(void) { input(PTT_ACTIVE_FOOTSWITCH,1); }
void sequencer_footsw_released(void) { input(PTT_ACTIVE_FOOTSWITCH,0); }
void sequencer_remote_ptt(unsigned char pressed) { input(PTT_ACTIVE_REMOTE,pressed!=0); }
void sequencer_computer_rts_activated(void) { input(PTT_ACTIVE_COMPUTER_RTS,1); }
void sequencer_computer_rts_deactivated(void) { input(PTT_ACTIVE_COMPUTER_RTS,0); }
/* These inputs were never implemented in the legacy firmware. Preserve that
 * behavior until radio-sense timing/feedback wiring is specified and tested. */
void sequencer_radio_sense_activated(void) {}
void sequencer_radio_sense_deactivated(void) {}
unsigned char sequencer_get_rts_polarity(void)
{ return !(configuration.ptt_input & (1u<<PTT_INPUT_INVERTED_COMPUTER_RTS)); }
unsigned char sequencer_get_sense_polarity(void)
{ return !!(configuration.ptt_input & (1u<<PTT_INPUT_INVERTED_RADIO_SENSE)); }
unsigned char sequencer_get_radio_sense(void)
{ return !!(configuration.ptt_input & (1u<<PTT_INPUT_RADIO_SENSE_UP)); }
void sequencer_lock_all(void)
{ ptt_engine_lock(&engine, event_queue_time()); sequencer_poll(); }
#ifdef OPENASC_GATEWAY
uint8_t sequencer_maintenance_idle(void)
{ return engine.phase==PTT_IDLE && !engine.outputs && !engine.pending && !sequencer_inputs_held(); }
#endif
