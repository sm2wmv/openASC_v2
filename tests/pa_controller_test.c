#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../uC/general_io/sk3w_power_amp_ctrl/pa.c"
#include "general_io/sk3w_power_amp_ctrl/controller.h"
Config cfg;
const Config eeprom_default_cfg={3,2,2};
static uint8_t mains[BAND_MAX+1],ptt[BAND_MAX+1];
void eeprom_read_config(void) { cfg=eeprom_default_cfg; }
void eeprom_write_config(void) {}
void eeprom_set_default_config(void) { cfg=eeprom_default_cfg; }
void pa_op_status_changed(uint8_t b) { (void)b; }
void pa_ctrlr_changed(uint8_t b) { (void)b; }
void bsp_set_pa_mains(uint8_t b,int on) { assert(b<=BAND_MAX); mains[b]=on!=0; }
void bsp_set_pa_ptt(uint8_t b,int on) { assert(b<=BAND_MAX); ptt[b]=on!=0; }
void Q_onAssert(const char *file,int line) { fprintf(stderr,"QPN assertion %s:%d\n",file,line); abort(); }
void QF_onStartup(void) {}
void QF_onIdle(void) { abort(); }
static void drain(void)
{
    unsigned i,limit=0,work;
    do {
        work=0;
        for(i=0;i<SM_COUNT;++i) {
            QActive *a=&pa_sm[i].super;
            if(a->nUsed) {
                assert(++limit<100);
                Q_SIG(a)=pa_queue[i][a->tail].sig; Q_PAR(a)=pa_queue[i][a->tail].par;
                if(!a->tail) a->tail=SM_QUEUE_LEN;
                --a->tail; --a->nUsed; QHsm_dispatch(&a->super); work=1;
            }
        }
    } while(work);
}
static void ticks(unsigned n) { while(n--) { QF_tickISR(); drain(); } }
int main(void)
{
    const Controller *controllers;
    unsigned i;
    pa_init(); controller_init(); QF_init();
    for(i=0;i<SM_COUNT;++i) { pa_sm[i].super.prio=i+1; QHsm_init(&pa_sm[i].super.super); }
    assert(!controller_set_band(0,1,BAND_80M)); drain();
    assert(!controller_set_band(1,2,BAND_40M)); drain();
    assert(controller_set_band(0,1,BAND_40M)==-1); drain();
    assert(controller_band(0)==BAND_80M && pa_controller(BAND_80M)==0);
    assert(!controller_set_band(0,3,BAND_80M)); controller_band_list(&controllers); assert(controllers[0].addr==3);
    assert(controller_set_band(6,1,BAND_80M)==-1 && controller_set_band(0,1,255)==-1);
    assert(!pa_mains_on(BAND_80M)); drain(); assert(mains[BAND_80M]);
    ticks(2); assert(pa_op_status(BAND_80M)==AMP_OP_STATUS_READY);
    controller_set_tx_active(0,1); drain(); assert(ptt[BAND_80M]);
    assert(pa_sm[band2sm[BAND_80M]].super.tickCtr==0);
    ticks(20); assert(mains[BAND_80M] && ptt[BAND_80M]);
    QActive_post(&pa_sm[band2sm[BAND_80M]].super,Q_TIMEOUT_SIG,0); drain();
    assert(mains[BAND_80M] && ptt[BAND_80M]); /* Already queued idle timeout. */
    assert(!pa_mains_off(BAND_80M)); drain(); assert(mains[BAND_80M] && ptt[BAND_80M]);
    controller_set_tx_active(0,0); drain(); assert(!ptt[BAND_80M]);
    ticks(3); assert(!mains[BAND_80M]); /* Original idle power-off feature retained. */
    cfg.unused_timeout=0;
    pa_mains_on(BAND_80M); drain(); ticks(2);
    pa_mains_off(BAND_80M); drain(); assert(pa_op_status(BAND_80M)==AMP_OP_STATUS_COOLDOWN);
    pa_mains_on(BAND_80M); drain(); assert(pa_op_status(BAND_80M)==AMP_OP_STATUS_READY);
    ticks(20); assert(mains[BAND_80M]); /* Cancelled cooldown cannot shut it down later. */
    assert(!controller_set_band(0,0,BAND_UNDEFINED)); drain(); assert(controllers[0].addr==0);
#ifdef WMV_UPDATE_PROTOTYPE
    assert(!controller_set_band(0,1,BAND_80M)); drain();
    controller_set_tx_active(0,1); drain(); assert(ptt[BAND_80M]);
    pa_mains_on(BAND_40M); pa_hold_begin(); drain();
    assert(!ptt[BAND_80M] && !mains[BAND_40M] && pa_hold_ready(0) && !pa_hold_ready(1));
    assert(pa_toggle_mains(BAND_80M)<0 && controller_set_band(0,1,BAND_10M)<0);
    controller_set_tx_active(0,1); drain(); assert(!ptt[BAND_80M]);
    pa_hold_end(); assert(!pa_mains_off(BAND_80M)); drain();
    pa_hold_begin(); assert(!pa_hold_ready(1));
    ticks(2); assert(pa_hold_ready(1) && !mains[BAND_80M]);
    pa_hold_end();
#endif
    puts("SK3W PA controller: ownership rejection, idle timer during TX, stale timeout and cancelled cooldown passed");
    return 0;
}
