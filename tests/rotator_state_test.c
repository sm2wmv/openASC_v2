/* Exercise the generated board state machine with the unchanged QPN runtime. */
#include <assert.h>
#include <stdio.h>
#include "../uC/rotator/rotator.c"
Config cfg;
const Config eeprom_default_cfg={{{-12000,0,12000,360,600,600}}};
static int moving, brake_released;
void eeprom_read_config(void) { cfg=eeprom_default_cfg; }
void eeprom_write_config(void) {}
void eeprom_set_default_config(void) { cfg=eeprom_default_cfg; }
void bus_ascii_cmd_send_P(unsigned char to,const char *str) { (void)to; (void)str; }
void rotator_error(uint8_t idx,RotatorError error) { (void)idx; (void)error; }
void rotator_direction_updated(uint8_t idx,int16_t dir) { (void)idx; (void)dir; }
void bsp_rotator_release_break(uint8_t idx) { assert(idx==0); brake_released=1; }
void bsp_rotator_apply_break(uint8_t idx) { assert(idx==0 && !moving); brake_released=0; }
void bsp_rotator_run_cw(uint8_t idx) { assert(idx==0 && brake_released); moving=1; }
void bsp_rotator_run_ccw(uint8_t idx) { assert(idx==0 && brake_released); moving=-1; }
void bsp_rotator_stop(uint8_t idx) { assert(idx==0); moving=0; }
int8_t bsp_rotator_is_running(uint8_t idx) { assert(idx==0); return moving!=0; }
#if defined(OPENASC_GENERAL_IO) && defined(DEVICE_TYPE_ROTATOR_UNIT)
static uint8_t latch_stuck;
uint8_t bsp_rotator_outputs_safe(void) { return !latch_stuck && !moving && !brake_released; }
#endif
void Q_onAssert(const char *file,int line) { fprintf(stderr,"QPN assertion %s:%d\n",file,line); abort(); }
void QF_onStartup(void) {}
void QF_onIdle(void) { abort(); }
static void drain(void)
{
    QActive *a=&rotator_sm[0].super;
    unsigned limit=0;
    while(a->nUsed) {
        assert(++limit<30);
        Q_SIG(a)=rotator_queue[0][a->tail].sig; Q_PAR(a)=rotator_queue[0][a->tail].par;
        if(!a->tail) a->tail=SM_QUEUE_LEN;
        --a->tail; --a->nUsed; QHsm_dispatch(&a->super);
    }
}
static void ticks(unsigned n) { while(n--) { QF_tickISR(); drain(); } }
int main(void)
{
    rotator_init(); QF_init(); rotator_sm[0].super.prio=1;
    QHsm_init(&rotator_sm[0].super.super); drain();
    assert(rotator_target_heading(0)==INT16_MAX);
    assert(!rotator_set_start_wait(0,60000) && !rotator_set_stop_wait(0,60000));
    assert(!rotator_rotate_cw(0)); drain(); assert(brake_released && !moving);
    ticks(599); assert(!moving); ticks(1); assert(moving==1);
    assert(!rotator_stop(0)); drain(); assert(!moving && brake_released);
    ticks(599); assert(brake_released); ticks(1); assert(!brake_released);
    rotator_rotate_ccw(0); drain(); ticks(1); rotator_stop(0); drain();
    ticks(700); assert(!moving && !brake_released); /* Cancel during brake release. */
#ifdef WMV_UPDATE_PROTOTYPE
    rotator_rotate_cw(0); drain(); ticks(600); assert(moving==1);
    rotator_rotate_ccw(0); /* Reversal and pending motion cannot survive HOLD. */
    rotator_hold_begin(); drain();
    assert(!moving && brake_released && !rotator_hold_end());
    assert(rotator_rotate_cw(0)<0 && rotator_rotate_ccw(0)<0);
    assert(rotator_cal_on(0)<0 && rotator_set_target_heading(0,200)<0);
    assert(!rotator_stop(0));
    ticks(599); rotator_hold_begin(); assert(!rotator_hold_ready());
    ticks(1); assert(!brake_released);
#if defined(OPENASC_GENERAL_IO) && defined(DEVICE_TYPE_ROTATOR_UNIT)
    latch_stuck=1; assert(!rotator_hold_end());
    latch_stuck=0;
#endif
    assert(rotator_hold_end());
    ticks(700); assert(!moving && !brake_released);
    rotator_rotate_cw(0); drain(); assert(brake_released);
    rotator_hold_begin(); ticks(600); assert(!moving && !brake_released && rotator_hold_end());
    rotator_rotate_ccw(0); rotator_rotate_cw(0); rotator_rotate_ccw(0);
    rotator_hold_begin(); drain(); assert(rotator_hold_end());
    ticks(700); assert(!moving && !brake_released);
    puts("WMV freeze: queued moves, motion, brake timing and start wait passed");
#endif
    puts("Rotator state machine: full 16-bit brake delays and Stop during startup passed");
    return 0;
}
