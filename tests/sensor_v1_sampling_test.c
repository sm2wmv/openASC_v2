/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <avr/io.h>
#include "powermeter/sensor_unit/input.h"
#include "powermeter/sensor_unit/sampling.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"

uint8_t ADMUX, ADCSRA, TCNT0;
uint16_t TCNT1, ADC, ICR1;
uint8_t TIMSK, TIFR;
void TIMER1_CAPT_vect(void);
void ADC_vect(void);
static unsigned now, sent, last_send, scans, peak, envelope, lag;
static uint8_t band=3, blocked, failed, payload[9];
static double power, reflection;
static unsigned triplets, spike;

/* Feed the real capture interrupt, including Timer 1 wrap. */
static void capture_edges(unsigned n)
{
    static const uint16_t period[]={2051,1050,532,268,179,134};
    assert(TIMSK&(1u<<TICIE1));
    ICR1=65450;
    for(unsigned i=0;i<n;++i) {
        assert(TIMSK&(1u<<TICIE1));
        TIMER1_CAPT_vect();
        ICR1+=period[band];
    }
    if(n==4) assert(!(TIMSK&(1u<<TICIE1)));
}
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_available(void) { return !blocked; }
uint8_t bus_get_address(void) { return 17; }
static unsigned word(unsigned n) { return payload[n]*256u+payload[n+1]; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t n,const uint8_t *bytes)
{
    assert(from==17 && to==BUS_BROADCAST_ADDR && !flags && cmd==BUS_CMD_POWERMETER_STATUS && n==sizeof payload);
    if(failed) return WMV_FULL;
    memcpy(payload,bytes,sizeof payload);
    assert(word(7)>=word(1));
    assert(payload[0]==3);
    last_send=now;
    ++sent;
    if(word(5)>peak) peak=word(5);
    return WMV_OK;
}

static void configure(void)
{
    for(unsigned i=0;i<6;i++) {
        current_coupler.fwd_scale_value[i]=PICKUP_SCALE_FWD_VALUE_20M;
        current_coupler.ref_scale_value[i]=PICKUP_SCALE_REF_VALUE_20M;
        current_coupler.fwd_scale_constant[i]=PICKUP_SCALE_FWD_CONSTANT_20M;
        current_coupler.ref_scale_constant[i]=PICKUP_SCALE_REF_CONSTANT_20M;
    }
    current_coupler.pickup_type=3;
    status.curr_band=band;
    sensor_init();
}

/* Invert the v1 calibration. A full bit represents 2.5 mV. */
static uint16_t code(unsigned ref,double watts)
{
    if(!watts) return 0;
    double mv=ref ? PICKUP_REF_0DBM_CONST_VOLTAGE+PICKUP_SCALE_REF_VALUE_20M*
                     (10*log10(watts*1000/PICKUP_REF_SCALE_FACTOR)+PICKUP_SCALE_REF_CONSTANT_20M)
                  : PICKUP_FWD_0DBM_CONST_VOLTAGE+PICKUP_SCALE_FWD_VALUE_20M*
                     (10*log10(watts*1000/PICKUP_FWD_SCALE_FACTOR)+PICKUP_SCALE_FWD_CONSTANT_20M);
    assert(mv>=0 && mv<2558);
    return (uint16_t)(mv/2.5+0.5);
}

/* Execute the real ADC ISR. The first conversion after ADEN is discarded.
 * Normal conversion delivery includes variable interrupt latency. */
static void conversions(void)
{
    unsigned count=0;
    unsigned offset=TCNT0*1024u;
    while(ADCSRA&(1u<<ADSC)) {
        unsigned ref=ADMUX&31;
        assert(count<3 && ref==(count==1));
        assert((ADMUX&0xe0)==0xc0 && (ADCSRA&0x8f)==0x8f);
        double value=power;
        if(envelope) {
            double t=(now%960)/960.0+offset/14745600.0;
            value=500*(1-0.95*cos(6.28318530718*envelope*t));
        }
        ADC=code(ref,ref ? (spike ? value : value*reflection) : value);
        if(ref) spike=0;
        unsigned delay=13*128+96+(count==1 ? lag : 0);
        offset+=delay; TCNT1+=delay;
        ADCSRA&=~((1u<<ADSC)|(1u<<ADIF));
        ADC_vect();
        ++count;
    }
    if(!count) return;
    if(count==3) {
        if(band<6) capture_edges(4);
        ++triplets;
    }
    else assert(count==1); /* discarded warm-up */
    scans+=count;
    sensor_poll(0);
}
static void run_ticks(unsigned n)
{
    for(unsigned i=0;i<n;++i) {
        ++now;
        for(TCNT0=0;TCNT0<15;TCNT0++) {
            TCNT1=(uint16_t)(now*15360u+65000u+TCNT0*1024u);
            sensor_poll(TCNT0==0);
            conversions();
        }
    }
}
static void sweep(double fraction)
{
    unsigned worst=0,weakest=65535;
    reflection=fraction;
    for(unsigned hz=1;hz<=1000;++hz) {
        envelope=hz;
        peak=0;
        band^=1;
        unsigned before=sent;
        run_ticks(960);
        assert(sent-before>=9 && sent-before<=10);
        if(peak>worst) worst=peak;
        if(peak<weakest) weakest=peak;
    }
    printf("V1 1..1000 Hz, delay +%u cycles, reflected fraction %.2f: peak VSWR x100 range %u..%u\n",
            lag,fraction,weakest,worst);
    if(fraction<0.1) assert(worst<200);
    else assert(weakest>=250);
}

int main(void)
{
    configure();
    power=500; reflection=0.04;
    run_ticks(1); assert(scans==1 && !triplets && !sent);
    run_ticks(959);
    assert(sent==10 && last_send==960 && triplets==160);
    assert(word(1)>=485 && word(1)<=515 && word(3)>=19 && word(3)<=21);
    assert(word(5)>=147 && word(5)<=153);

    spike=1; run_ticks(96);
    assert(sent==11 && word(5)<=153);
    /* Confirm a fault while blocked, then change live power. */
    blocked=1; reflection=0.25; run_ticks(125);
    power=100; reflection=0.04; run_ticks(150);
    assert(sent==11 && status.curr_vswr>2.9 && status.curr_fwd_power<103);
    failed=1; blocked=0; run_ticks(10); assert(sent==11);
    failed=0; run_ticks(1);
    assert(sent==12 && word(1)>=97 && word(1)<=103 && word(5)>290);
    assert(word(7)>=485 && word(7)<=515 && status.peak_fwd_power==0);
    run_ticks(95); assert(sent==12);
    run_ticks(1); assert(sent==13 && word(5)<=153);

    assert(word(7)>=97 && word(7)<=103);

    /* A band change clears a pending report. */
    blocked=1; power=500; reflection=0.25; run_ticks(120);
    assert(status.curr_vswr>2.9);
    band=4; power=100; reflection=0.04; run_ticks(10);
    blocked=0; run_ticks(15); assert(sent==13);
    run_ticks(45); assert(sent==14 && word(5)<=153 && word(7)<=103);
    /* A conversion that never completes cannot publish the old report. */
    for(unsigned i=0;i<125;i++) sensor_poll(1);
    assert(sent==14 && !status.curr_fwd_power);
    run_ticks(90); assert(sent==15 && word(5)<=153);
    power=0;
    run_ticks(1300);
    unsigned before=sent;
    run_ticks(1200); assert(sent==before);
    run_ticks(700); assert(sent==before+1 && !word(1) && !word(5));
    power=500; run_ticks(75);
    assert(sent==before+2 && word(5)>=147 && word(5)<=153);
    /* A short crest between ordinary reports must not hold up the fill. */
    power=100; run_ticks(96-(now-last_send)); before=sent;
    run_ticks(15); power=500; run_ticks(11); power=100; run_ticks(70);
    assert(sent==before+1 && word(1)>=97 && word(1)<=103 && word(7)>=485 && word(7)<=515);
    run_ticks(96);
    assert(sent==before+2 && word(7)>=97 && word(7)<=103);
    for(band=0;band<6;band++) {
        run_ticks(15);
        assert(status.curr_band==band);
    }
    /* No RF and incomplete edges leave the last valid band in place. */
    band=0; capture_edges(2); band=255; run_ticks(25);
    assert(status.curr_band==5);
    band=3;
    sweep(0.04); sweep(0.25);
    lag=320;
    sweep(0.04); sweep(0.25);
    puts("Sensor v1: ADC order, 10 Hz, spikes, queue retry, stall recovery, idle and wakeup passed");
    return 0;
}
