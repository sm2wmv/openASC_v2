/* SPDX-License-Identifier: GPL-3.0-or-later
 * Four dedicated deadlines. PTT shutdown never competes for event-queue space.
 * The first source owns the timing profile until every source releases. A new
 * press during release waits for that release sequence to finish completely.
 */
#include "ptt_engine.h"
static uint8_t bit(uint8_t n) { return (uint8_t)(1u << n); }
static void release(ptt_engine *e, uint32_t now)
{
    if (e->phase != PTT_TRANSMITTING) return;
    e->phase = PTT_RELEASING;
    e->pending = e->outputs; /* Cancel delayed activations which never happened. */
    e->due[PTT_OUT_RADIO] = now + (uint16_t)e->profile.radio_post_delay * 10u;
    e->due[PTT_OUT_AMP] = now + (uint16_t)e->profile.amp_post_delay * 10u;
    e->due[PTT_OUT_INHIBIT] = now + (uint16_t)e->profile.inhibit_post_delay * 10u;
    e->due[PTT_OUT_TX] = now + (uint16_t)e->profile.antennas_post_delay * 10u;
    /* TX-active drives external antenna interlocks. Never release it while a
     * radio, amplifier or inhibit output is still in its configured tail. */
    for (uint8_t i=0;i<PTT_OUT_TX;++i)
        if ((e->outputs & bit(i)) && (int32_t)(e->due[i]-e->due[PTT_OUT_TX])>0)
            e->due[PTT_OUT_TX]=e->due[i];
}
void ptt_engine_input(ptt_engine *e, uint8_t source, uint8_t pressed)
{
    if (source != PTT_ACTIVE_FOOTSWITCH && source != PTT_ACTIVE_COMPUTER_RTS && source != PTT_ACTIVE_REMOTE) return;
    if (pressed) e->held |= bit(source);
    else { e->held &= (uint8_t)~bit(source); e->suppressed &= (uint8_t)~bit(source); }
}
void ptt_engine_lock(ptt_engine *e, uint32_t now)
{
    e->suppressed |= e->held; /* A held input must be released before rearming. */
    release(e, now);
}
void ptt_engine_poll(ptt_engine *e, const struct_ptt *config, uint8_t allowed, uint32_t now)
{
    uint8_t i, next=PTT_OUTPUTS, enabled = 0, requested;
    if (config->ptt_input & bit(PTT_INPUT_FOOTSWITCH)) enabled |= bit(PTT_ACTIVE_FOOTSWITCH)|bit(PTT_ACTIVE_REMOTE);
    if (config->ptt_input & bit(PTT_INPUT_COMPUTER_RTS)) enabled |= bit(PTT_ACTIVE_COMPUTER_RTS);
    requested = e->held & enabled & (uint8_t)~e->suppressed;
    if (e->phase == PTT_IDLE && requested && !allowed) {
        e->suppressed |= requested;
        requested = 0;
    }
    if (e->phase == PTT_TRANSMITTING && !requested) release(e, now);
    if (e->phase == PTT_IDLE && requested && allowed) {
        e->profile = (requested & (bit(PTT_ACTIVE_FOOTSWITCH)|bit(PTT_ACTIVE_REMOTE))) ? config->footswitch : config->computer;
        e->phase = PTT_TRANSMITTING;
        e->pending = (e->profile.active & 7u) | bit(PTT_OUT_TX);
        e->due[PTT_OUT_RADIO] = now + (uint16_t)e->profile.radio_pre_delay * 10u;
        e->due[PTT_OUT_AMP] = now + (uint16_t)e->profile.amp_pre_delay * 10u;
        e->due[PTT_OUT_INHIBIT] = now + (uint16_t)e->profile.inhibit_pre_delay * 10u;
        e->due[PTT_OUT_TX] = now;
    }
    /* Late foreground service must not collapse distinct relay/RF delays into
     * simultaneous GPIO changes. Service the earliest deadline, shifting the
     * remaining schedule by its lateness to preserve the configured gaps.
     * Outputs with equal deadlines still change together. */
    for(i=0;i<PTT_OUTPUTS;++i) if((e->pending&bit(i)) &&
        (next==PTT_OUTPUTS || (int32_t)(e->due[i]-e->due[next])<0)) next=i;
    if(next<PTT_OUTPUTS && (int32_t)(now-e->due[next])>=0) {
        uint32_t late=now-e->due[next];
        for(i=0;i<PTT_OUTPUTS;++i) if(e->pending&bit(i)) e->due[i]+=late;
    }
    for (i = 0; i < PTT_OUTPUTS; ++i) {
        if (!(e->pending & bit(i)) || (int32_t)(now - e->due[i]) < 0) continue;
        e->pending &= (uint8_t)~bit(i);
        if (e->phase == PTT_TRANSMITTING) e->outputs |= bit(i);
        else e->outputs &= (uint8_t)~bit(i);
    }
    if (e->phase == PTT_RELEASING && !e->pending) e->phase = PTT_IDLE;
}
