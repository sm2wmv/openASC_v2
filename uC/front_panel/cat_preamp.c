/* SPDX-License-Identifier: GPL-3.0-or-later
 * MAIN RX preamp override. One bounded transaction, no allocation or EEPROM
 * writes at run time. Snapshots belong to a radio band and (K3) RX ANT path,
 * never to the selected TX VFO or openASC's manually chosen band.
 */
#include <string.h>
#include "cat_preamp.h"
#include "radio_interface.h"
#include "usart.h"
#include "../band_plan.h"
enum { IDLE, FREQ, PATH, PREAMP, OPTIONS, CHECK_FREQ, CHECK_PATH, WRITE };
#define SAVED 16u
static uint8_t model,mode,phase,waiting,wanted,last_wanted,last_band;
static uint8_t band,path,current,target,epoch,epoch_valid,dirty;
static uint8_t saved[2*BAND_MAX],saved_count;
static uint32_t started,sent_at;
static uint8_t slot(void) { return path*BAND_MAX+band-1u; }
static uint8_t snapshot(uint8_t b)
{ return b && b<=BAND_MAX && ((saved[b-1u]|saved[BAND_MAX+b-1u])&SAVED); }
static void finish(void) { phase=IDLE; waiting=0; }
static void restart(void) { phase=FREQ; waiting=epoch_valid=dirty=0; }
static void begin(uint32_t now) { restart(); started=now; }
uint8_t cat_preamp_supported(uint8_t m)
{ return m==RADIO_MODEL_FTDX101 || m==RADIO_MODEL_ELECRAFT_K3; }
void cat_preamp_init(uint8_t radio_model,uint8_t setting)
{
    model=radio_model; mode=setting<=3 ? setting : 0;
    if(!cat_preamp_supported(model)) mode=0;
    phase=waiting=wanted=last_wanted=last_band=saved_count=dirty=0;
    memset(saved,0,sizeof saved);
}
void cat_preamp_set_mode(uint8_t setting)
{
    if(setting>3 || !cat_preamp_supported(model) || setting==mode) return;
    mode=setting; dirty=1;
    /* Finish/drain any old request before starting the new choice. Never
     * reinitialise here: it would lose the radio's original preamp setting. */
}
uint8_t cat_preamp_busy(void) { return phase!=IDLE; }
uint8_t cat_preamp_active(void) { return mode || saved_count || phase; }
void cat_preamp_release(uint32_t now)
{
    wanted=last_wanted=0;
    if(phase) dirty=1;
    else if(saved_count) begin(now);
}
static void forget(void)
{
    if(saved[slot()]&SAVED) { saved[slot()]=0; --saved_count; }
}
static void remember(void)
{
    if(!(saved[slot()]&SAVED)) { saved[slot()]=SAVED|current|(target<<2); ++saved_count; }
}
static void choose_target(void)
{
    uint8_t record=saved[slot()];
    if(!wanted) {
        if(!(record&SAVED)) { finish(); return; }
        target=record&3u;
    } else {
        target=mode-1u;
        if(model==RADIO_MODEL_ELECRAFT_K3 && target==2) {
            if(band==BAND_12M || band==BAND_10M || band==BAND_6M) { phase=OPTIONS; return; }
            target=1; /* No preamp 2 on the K3's lower bands. */
        }
    }
    if(current==target) { if(wanted) remember(); else forget(); finish(); }
    else phase=CHECK_FREQ;
}
void cat_preamp_frame(const uint8_t *p,uint8_t n,uint32_t now)
{
    uint8_t value;
    (void)now;
    if(!phase || !waiting || !p || !n) return;
    if(n==1 && p[0]=='?') { finish(); return; }
    if(phase==FREQ || phase==CHECK_FREQ) {
        uint32_t hz=0;
        uint8_t i,b;
        if(n!=(model==RADIO_MODEL_FTDX101 ? 11 : 13) || p[0]!='F' || p[1]!='A') return;
        for(i=2;i<n;++i) {
            if(p[i]<'0' || p[i]>'9' || hz>(UINT32_MAX-(p[i]-'0'))/10u) return;
            hz=hz*10u+p[i]-'0';
        }
        b=hz/1000u<=UINT16_MAX ? radio_freq_to_band((uint16_t)(hz/1000u)) : 0;
        waiting=0;
        if(!b || b>BAND_MAX) { finish(); return; }
        if(phase==CHECK_FREQ) {
            if(b!=band) { restart(); return; }
            phase=model==RADIO_MODEL_ELECRAFT_K3 ? CHECK_PATH : WRITE;
        } else {
            band=b; path=0;
            if(!wanted && !snapshot(b)) { finish(); return; }
            phase=model==RADIO_MODEL_ELECRAFT_K3 ? PATH : PREAMP;
        }
    } else if(phase==PATH || phase==CHECK_PATH) {
        if(n!=3 || p[0]!='A' || p[1]!='R' || p[2]<'0' || p[2]>'1') return;
        value=p[2]-'0'; waiting=0;
        if(phase==CHECK_PATH) {
            if(value!=path) { restart(); return; }
            phase=WRITE;
        } else { path=value; phase=PREAMP; }
    } else if(phase==PREAMP || phase==WRITE) {
        if(p[0]!='P' || n<3 || p[1]!='A') return;
        if(model==RADIO_MODEL_FTDX101 ? (n!=4 || p[2]!='0') : n!=3) return;
        value=p[n-1]; if(value<'0' || value>'2') return;
        current=value-'0'; waiting=0;
        if(phase==WRITE) {
            if(!wanted && current==(saved[slot()]&3u)) forget();
            finish(); /* A rejected write is not retried indefinitely. */
        } else choose_target();
    } else if(phase==OPTIONS) {
        if(n!=15 || p[0]!='O' || p[1]!='M' || p[2]!=' ') return;
        /* Fixed OM position 7 is the LNA available on this radio band. */
        if(p[10]!='L' && p[10]!='-') return;
        target=p[10]=='L' ? 2 : 1; waiting=0;
        if(current==target) { remember(); finish(); } else phase=CHECK_FREQ;
    }
}
void cat_preamp_poll(uint8_t rx_wanted,uint8_t main_band,uint8_t transmitting,uint32_t now)
{
    uint8_t operation,changed;
    wanted=mode && rx_wanted;
    changed=wanted!=last_wanted || main_band!=last_band;
    /* A reply to our own FA read may establish a previously unknown band.
     * If it is the band this transaction just verified, keep that progress. */
    if(phase && (wanted!=last_wanted ||
       (main_band!=last_band && (phase==FREQ || main_band!=band)))) dirty=1;
    last_wanted=wanted; last_band=main_band;
    if(transmitting) {
        /* No reads or writes during TX. A pending action gets its response
         * allowance after release, without blocking antenna routing or PTT. */
        if(phase) { started=sent_at=now; }
        if(changed && !phase && (wanted || saved_count)) begin(now);
        return;
    }
    if((changed || dirty) && !phase && (wanted || snapshot(main_band))) begin(now);
    if(!phase) return;
    /* A new user choice made during an unanswered request gets its own bounded
     * attempt. Ordinary timeouts have dirty==0 and do not loop or retry. */
    if((uint32_t)(now-started)>=8000u || (waiting && (uint32_t)(now-sent_at)>=2000u)) { finish(); return; }
    if(waiting) return;
    if(dirty || (epoch_valid && epoch!=usart_control_epoch())) { restart(); return; }
    if(phase==WRITE) {
        uint8_t record=saved[slot()];
        /* RX ANT may have changed while reading. Recompute the operation before
         * any write; never save an overridden value as the original. */
        if(!wanted) {
            if(!(record&SAVED)) { finish(); return; }
            target=record&3u;
        }
        if(usart3_control(CAT_CONTROL_SET_PREAMP,target)) {
            if(wanted) remember();
            waiting=1; sent_at=now;
        }
        return;
    }
    operation=(phase==FREQ || phase==CHECK_FREQ) ? CAT_CONTROL_FREQ :
        (phase==PATH || phase==CHECK_PATH) ? CAT_CONTROL_RX_PATH :
        phase==OPTIONS ? CAT_CONTROL_OPTIONS : CAT_CONTROL_PREAMP;
    if(usart3_control(operation,0)) {
        if(!epoch_valid) { epoch=usart_control_epoch(); epoch_valid=1; }
        waiting=1; sent_at=now;
    }
}
