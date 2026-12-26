/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sensor_v2_fixture.h"

static uint16_t tick;

static void begin(double forward)
{
    input_reset();
    tick=65000; /* The first bracket straddles the 16-bit timer wrap. */
    assert(input_sample(ADS1115_FWD,code(ADS1115_FWD,forward),tick)==INPUT_MORE);
}
static InputResult bracket(double reflected,double after,uint16_t left,uint16_t right)
{
    tick+=left;
    assert(input_sample(ADS1115_REF,code(ADS1115_REF,reflected),tick)==INPUT_MORE);
    tick+=right;
    return input_sample(ADS1115_FWD,code(ADS1115_FWD,after),tick);
}
static InputResult block(double forward,double reflected)
{
    unsigned i;
    InputResult result=INPUT_MORE;
    for(i=0;i<4;i++) result=bracket(reflected,forward,600,600);
    return result;
}
static void check_vswr(double wanted)
{
    assert(fabs(status.curr_vswr-wanted)<0.012);
}
static InputResult rapidly_changing(double ratio)
{
    unsigned i;
    InputResult result=INPUT_MORE;
    for(i=0;i<4;i++) result=bracket(260*ratio,i%2 ? 20 : 500,600,600);
    return result;
}
int main(void)
{
    unsigned i,j;
    configure();
    /* An initial rising edge can fall anywhere in the idle block.
     * The last REF reading may still be zero or already at full power. */
    for(i=0;i<4;i++) {
        begin(0);
        for(j=0;j<i;j++) assert(bracket(0,0,600,600)==INPUT_MORE);
        assert(bracket(i%2 ? 125 : 0,500,600,600)==INPUT_RISING);
        assert(block(500,125)==INPUT_UNCONFIRMED);
        assert(block(500,125)==INPUT_UNCONFIRMED); check_vswr(0);
        assert(block(500,125)==INPUT_READY);
        check_vswr(3);
    }
    /* Key down: the old FWD=20 / REF=20 comparison saturated the meter. */
    begin(20);
    assert(block(500,20)==INPUT_UNCONFIRMED);
    assert(block(500,20)==INPUT_UNCONFIRMED); check_vswr(0);
    assert(block(500,20)==INPUT_READY);
    check_vswr(1.5);
    assert(fabs(status.curr_fwd_power-500)<1 && fabs(status.curr_ref_power-20)<0.1);
    /* A single reflected impulse can fall anywhere in the group. */
    for(i=0;i<4;i++) {
        input_reported();
        for(j=0;j<4;j++) bracket(i==j ? 500 : 20,500,600,600);
        check_vswr(1.5);
    }
    /* A real fault must survive until the packet is accepted. */
    assert(block(500,125)==INPUT_READY); check_vswr(1.5);
    assert(block(500,125)==INPUT_READY); check_vswr(3);
    block(500,20); check_vswr(3);
    input_reported(); block(500,20); check_vswr(1.5);
    /* A falling envelope cannot keep a previous power peak on the bar. */
    block(100,4); block(100,4);
    assert(fabs(status.curr_fwd_power-100)<0.2 && fabs(status.curr_ref_power-4)<0.02);
    block(5,5); block(5,5); check_vswr(0);
    begin(100); block(100,105); block(100,105); block(100,105); check_vswr(655.35);
    begin(0); block(0,0); check_vswr(0);

    /* Each REF sample falls closer to the lower of the two FWD readings.
     * An unweighted midpoint would incorrectly use 440 W. */
    begin(400);
    for(i=0;i<12;i++) bracket(16.8,i%2 ? 400 : 480,i%2 ? 900 : 300,i%2 ? 300 : 900);
    assert(fabs(status.curr_fwd_power-420)<1); check_vswr(1.5);

    /* Continuous modulation: no accepted brackets. One outlying block
     * cannot trip the fallback; a sustained mismatch still gets through. */
    begin(20);
    assert(rapidly_changing(0.04)==INPUT_UNCONFIRMED);
    assert(rapidly_changing(0.90)==INPUT_UNCONFIRMED); check_vswr(0);
    assert(rapidly_changing(0.04)==INPUT_READY); check_vswr(1.5);
    input_reported();
    begin(20);
    assert(rapidly_changing(0.25)==INPUT_UNCONFIRMED);
    assert(rapidly_changing(0.25)==INPUT_UNCONFIRMED); check_vswr(0);
    assert(rapidly_changing(0.25)==INPUT_READY); check_vswr(3);

    /* No blending of partial triplets, unreported faults, or calibration bands. */
    status.curr_band=4;
    assert(input_sample(ADS1115_REF,100,100)==INPUT_INVALID); check_vswr(0);
    assert(status.curr_fwd_power==0);
    begin(100);
    assert(input_sample(ADS1115_FWD,100,100)==INPUT_INVALID);
    begin(100);
    assert(bracket(10,100,0,600)==INPUT_INVALID);
    current_coupler.fwd_scale_value[4]=0;
    assert(input_sample(ADS1115_FWD,100,0)==INPUT_INVALID);
    status.curr_band=255;
    assert(input_sample(ADS1115_FWD,100,0)==INPUT_INVALID);
    puts("Sensor v2: aligned watts, live bar, VSWR median, modulation fallback, valid faults and resets passed");
    return 0;
}
