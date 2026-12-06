/* SPDX-License-Identifier: GPL-3.0-or-later
 * A band-entry transaction, not a continuous power limiter. Only its own
 * pending/failed state inhibits PTT; no other transmit guard is ever cleared.
 */
#include "cat_power.h"
#include "cat_preamp.h"
#include "radio_interface.h"
#include "usart.h"
#include "eeprom.h"
#include "main.h"
#include "../event_queue.h"
enum { CONTEXT=1, K3_IC, WRITE, VERIFY_CONTEXT, FINISHED };
#define RETRY_DELAY_MS 5000u
static uint8_t model,enabled,band,watts,state,phase,waiting,epoch,attempts;
static uint32_t started,sent_at;
uint8_t cat_power_supported(uint8_t m) { return m==RADIO_MODEL_FTDX101 || m==RADIO_MODEL_ELECRAFT_K3; }
uint8_t cat_power_enabled(void) { return enabled; }
uint8_t cat_power_status(void) { return state; }
uint8_t cat_power_busy(void) { return state==CAT_POWER_PENDING; }
uint8_t cat_power_inhibited(void) { return state==CAT_POWER_PENDING || state==CAT_POWER_FAILED; }
static void finish(uint8_t result)
{
    state=result; phase=FINISHED; waiting=0;
    if(result==CAT_POWER_FAILED) started=event_queue_time();
    main_update_ptt_status(); main_update_status_field();
}
void cat_power_init(uint8_t m,uint8_t setting)
{
    model=m; enabled=!!setting; band=watts=waiting=attempts=0;
    state=CAT_POWER_OFF; phase=FINISHED;
}
static void start_attempt(uint32_t now)
{
    waiting=attempts=0;
    if(!enabled || !band || !watts) { finish(CAT_POWER_OFF); return; }
    if(!radio_get_cat_enabled() || !cat_power_supported(model) ||
       (model==RADIO_MODEL_FTDX101 ? watts<5 || watts>200 : watts>110)) {
        finish(CAT_POWER_FAILED); return;
    }
    started=now; sent_at=started-250u; phase=CONTEXT; state=CAT_POWER_PENDING;
    main_update_ptt_status(); main_update_status_field();
}
void cat_power_band_changed(uint8_t selected)
{
    band=selected; watts=eeprom_get_band_power(band);
    start_attempt(event_queue_time());
}
void cat_power_set_enabled(uint8_t setting)
{
    if(radio_get_ptt_status()) return;
    eeprom_set_radio_power_enabled(setting); enabled=!!setting;
    cat_power_band_changed(status.selected_band);
}
void cat_power_lost(void)
{
    if(cat_power_busy()) finish(CAT_POWER_FAILED);
    /* Once confirmed, subsequent knob changes or a lost PC do not reapply a
     * power setting or inhibit transmission. A new band starts a new check. */
}
void cat_power_frequency(uint8_t observed_band)
{
    if(!cat_power_busy() || !waiting || (phase!=CONTEXT && phase!=VERIFY_CONTEXT)) return;
    waiting=0;
    if(observed_band!=band) {
        if(phase==VERIFY_CONTEXT || attempts>=3) finish(CAT_POWER_FAILED);
        return;
    }
    if(epoch!=usart_control_epoch()) { phase=CONTEXT; return; }
    if(phase==VERIFY_CONTEXT) { finish(CAT_POWER_CONFIRMED); return; }
    phase=model==RADIO_MODEL_ELECRAFT_K3 ? K3_IC : WRITE;
}
void cat_power_frame(const uint8_t *p,uint8_t n)
{
    uint8_t i;
    uint16_t value=0;
    if(!cat_power_busy() || !waiting || !p || !n) return;
    if(n==1 && p[0]=='?') { finish(CAT_POWER_FAILED); return; }
    if(epoch!=usart_control_epoch()) { waiting=0; phase=CONTEXT; return; }
    if(phase==K3_IC) {
        if(n!=7 || p[0]!='I' || p[1]!='C') return;
        for(i=2;i<n;++i) if(!(p[i]&128u)) return;
        /* Reject mW, TX TEST and BSET (its other flags may be invalid). */
        if(p[2]&0x70u) { finish(CAT_POWER_FAILED); return; }
        waiting=0; phase=WRITE; return;
    }
    if(phase!=WRITE) return;
    if((n!=5 && n!=6) || p[0]!='P' || p[1]!='C') return;
    for(i=2;i<5;++i) { if(p[i]<'0' || p[i]>'9') return; value=value*10u+p[i]-'0'; }
    if(n==6 && (model!=RADIO_MODEL_ELECRAFT_K3 || p[5]<'0' || p[5]>'1')) return;
    if(model==RADIO_MODEL_FTDX101 && n!=5) return;
    if(n==6 && p[5]=='0') {
        if(value!=10u*watts) { finish(CAT_POWER_FAILED); return; }
    } else if(value!=watts) { finish(CAT_POWER_FAILED); return; }
    waiting=0; phase=VERIFY_CONTEXT;
}
void cat_power_poll(uint8_t transmitting,uint32_t now)
{
    uint8_t operation,value=0,queued;
    if(state==CAT_POWER_FAILED) {
        /* Retain the inhibit and the band-entry target throughout recovery.
         * Menu edits still take effect on the next band entry. Start with new
         * TX context, without discarding ownership of any late UART replies. */
        if(transmitting) { started=now; return; }
        if((uint32_t)(now-started)<RETRY_DELAY_MS || cat_preamp_busy()) return;
        start_attempt(now);
    }
    if(!cat_power_busy()) return;
    if(transmitting) { started=sent_at=now; return; }
    if((uint32_t)(now-started)>=12000u || (waiting && (uint32_t)(now-sent_at)>=2000u)) {
        finish(CAT_POWER_FAILED); return;
    }
    if(waiting || cat_preamp_busy()) return;
    if(phase!=CONTEXT && epoch!=usart_control_epoch()) phase=CONTEXT;
    if(phase==CONTEXT || phase==VERIFY_CONTEXT) {
        if((uint32_t)(now-sent_at)<250u) return;
        queued=radio_control_tx_context();
        if(queued) { epoch=usart_control_epoch(); ++attempts; }
    } else {
        operation=phase==K3_IC ? CAT_CONTROL_IC : CAT_CONTROL_SET_POWER;
        /* Use only the basic watt SET, even when GET replies are extended.
         * The extended SET's fourth digit changes KPA3 bypass; the GET's
         * fourth digit reports a measurement range, not that bypass setting. */
        if(phase==WRITE) value=watts;
        queued=usart3_control(operation,value);
    }
    if(queued) { waiting=1; sent_at=now; }
}
