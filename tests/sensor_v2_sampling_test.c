/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "sensor_v2_fixture.h"
#include "powermeter/sensor_unit_v2/sampling.h"
#include "front_panel/twi_master.h"
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_commands.h"

/* Timer 1 runs at 14.7456 MHz / 64. One Timer 0 period is 240
 * of these ticks. Keep the simulation clock wide for long sweeps,
 * but return the actual 16-bit counter to the production code. */
static uint64_t ticks=65000, last_ms=65000/240, conversion_start;
static uint16_t source[2], latched;
static unsigned envelope_hz, peak_vswr, extra_ticks;
static double reflection, phase_offset;
static uint64_t epoch;
static unsigned channel, starts, samples, polls, sent, previous_sent, status_reads;
static uint8_t wrong, fail, stuck, capacity=1, full, payload[9];
uint16_t sensor_ticks(void) { return (uint16_t)ticks; }
uint8_t twi_transfer(uint8_t address,const uint8_t *prefix,uint8_t pn,
                     const uint8_t *tx,uint8_t tn,uint8_t *rx,uint8_t rn)
{
    assert(address==0x48);
    if(fail) return TWI_TIMEOUT;
    if(tn) {
        assert(!pn && !rn && tn==3 && tx[0]==1 && tx[2]==0xe3);
        ticks+=22; /* 36 SCL clocks at 388 kHz. */
        channel=(tx[1]>>4)&1; latched=source[channel];
        if(envelope_hz) {
            /* The actual impedance stays constant. Only the envelope at
             * the instant each channel is acquired changes. */
            double t=((ticks-epoch)%230400UL)/230400.0;
            double power=500*(1-0.95*cos(6.28318530718*(envelope_hz*t+phase_offset)));
            latched=code((uint8_t)channel,channel ? power : power*reflection);
        }
        conversion_start=ticks; ++starts;
        return TWI_OK;
    }
    assert(pn==1 && rn==2);
    if(*prefix==1) {
        assert(ticks-conversion_start>=311);
        ++status_reads;
        /* Deliberately return BUSY for the first poll at startup. */
        rx[0]=(uint8_t)(0x43|((channel^wrong)<<4)|
                        ((!stuck && status_reads>1 && ticks-conversion_start>=300) ? 128 : 0));
        rx[1]=0xe3;
    } else {
        assert(*prefix==0 && !stuck && !wrong && ticks-conversion_start>=300);
        rx[0]=latched>>8; rx[1]=(uint8_t)latched; ++samples;
    }
    ticks+=27+extra_ticks; /* 45 SCL clocks plus variable service time. */
    return TWI_OK;
}
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_available(void) { return capacity; }
uint8_t bus_get_address(void) { return 12; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t n,const uint8_t *bytes)
{
    assert(from==12 && !to && !flags && cmd==BUS_CMD_POWERMETER_STATUS && n==sizeof payload);
    if(full) return WMV_FULL;
    memcpy(payload,bytes,sizeof payload);
    assert(payload[7]*256u+payload[8]>=payload[1]*256u+payload[2]);
    ++sent; previous_sent=ticks/240;
    {
        unsigned vswr=payload[5]*256u+payload[6];
        if(vswr>peak_vswr) peak_vswr=vswr;
    }
    return WMV_OK;
}
static uint16_t word(unsigned i) { return (uint16_t)(payload[i]*256u+payload[i+1]); }
static void signal_watts(double forward,double reflected)
{
    source[ADS1115_FWD]=code(ADS1115_FWD,forward);
    source[ADS1115_REF]=code(ADS1115_REF,reflected);
}
static void run_until(uint64_t until)
{
    do {
        uint64_t now=ticks/240;
        sensor_poll((uint16_t)(now-last_ms));
        last_ms=now;
        ++polls;
        ticks+=12;
    } while(ticks<until);
}
/* These are 960 Hz Timer 0 periods, not milliseconds. */
static void run_ticks(unsigned duration)
{
    run_until(ticks+duration*240u);
}
static void sweep(double reflected_fraction, unsigned limit)
{
    unsigned hz,first,worst=0,weakest=65535;
    reflection=reflected_fraction;
    for(hz=1;hz<=limit;hz++) {
        envelope_hz=hz;
        first=sent; peak_vswr=0;
        status.curr_band^=1; /* Independent history, including ADC and timer wrap. */
        run_ticks(1600);
        assert(sent-first>=15 && sent-first<=17);
        if(peak_vswr>worst) worst=peak_vswr;
        if(peak_vswr<weakest) weakest=peak_vswr;
        if(hz==250 || hz==500 || hz==limit) {
            printf("1..%u Hz, 95%% modulation, delay +%u ticks, reflected fraction %.2f: peak VSWR x100 range %u..%u\n",
                   hz,extra_ticks*2,reflected_fraction,weakest,worst);
            /* Regression bounds for the synthetic waveform only. */
            if(reflected_fraction<0.1) assert(worst<(hz<=500 ? 200u : 250u));
            else assert(weakest>=250);
        }
    }
}

/* Start every waveform at a known phase relative to the ADC. In the
 * previous schedule the 951 Hz case could report 3.94 on a 1.5 load. */
static void phase_sweep(double fraction)
{
    unsigned phase,hz,first,worst=0,weakest=65535,worst951=0;
    reflection=fraction;
    for(phase=0;phase<4;phase++) {
        phase_offset=phase*0.25;
        for(hz=1;hz<=1000;hz++) {
            epoch=ticks; status.curr_band^=1; envelope_hz=hz;
            first=sent; peak_vswr=0;
            run_ticks(960);
            assert(sent-first>=9 && sent-first<=11);
            if(peak_vswr>worst) worst=peak_vswr;
            if(peak_vswr<weakest) weakest=peak_vswr;
            if(hz==951 && peak_vswr>worst951) worst951=peak_vswr;
        }
    }
    printf("Four phases, delay +%u ticks, fraction %.2f: 1 s peak VSWR x100 %u..%u, 951 Hz max %u\n",
           extra_ticks*2,fraction,weakest,worst,worst951);
    /* 2.5 is a test reference only. The sensor has no trip setting. */
    if(fraction<0.1) assert(worst<250);
    else assert(weakest>=250);
}

static void keying(void)
{
    unsigned ms,i;
    for(ms=40;ms<=60;ms+=20) {
        unsigned captured=0;
        for(i=0;i<100;i++) {
            signal_watts(0,0); run_ticks(1400+(i*37)%95);
            signal_watts(500,125); peak_vswr=0;
            run_until(ticks+ms*230400UL/1000);
            signal_watts(0,0); run_ticks(250);
            if(peak_vswr>=250) ++captured;
        }
        printf("From idle, delay +%u ticks, %u ms carrier: %u/100 mismatches reported\n",
               extra_ticks*2,ms,captured);
        /* Shorter bursts can end before the third block is complete. */
        if(ms>=60) assert(captured==100);
    }
}

int main(int argc, char **argv)
{
    unsigned before, first;
    configure(); signal_watts(500,20);
    if(argc==2 && !strcmp(argv[1],"--stress")) {
        for(extra_ticks=0;extra_ticks<=60;extra_ticks+=10) sweep(0.04,1000);
        for(extra_ticks=0;extra_ticks<=60;extra_ticks+=10) sweep(0.25,1000);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--phases")) {
        for(extra_ticks=0;extra_ticks<=60;extra_ticks+=10) phase_sweep(0.04);
        for(extra_ticks=0;extra_ticks<=60;extra_ticks+=10) phase_sweep(0.25);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--keying")) {
        for(extra_ticks=0;extra_ticks<=60;extra_ticks+=10) keying();
        return 0;
    }
    assert(argc==1);
    run_ticks(650);
    assert(sent==6 && previous_sent>=846 && previous_sent<=850);
    assert(payload[0]==3 && word(1)>=498 && word(1)<=501 && word(3)>=19 && word(3)<=20);
    assert(word(5)>=149 && word(5)<=151);
    assert(samples>285 && samples<350 && status_reads>samples && polls>samples*4);
    assert(starts==samples+1); /* Ready checks never restart a busy converter. */

    /* Queuing delays preserve the peak and VSWR while the live power changes. */
    before=sent; capacity=0; signal_watts(500,125); run_ticks(115);
    signal_watts(100,4); run_ticks(160);
    assert(sent==before && status.curr_fwd_power<101);
    full=1; capacity=1; run_ticks(20); assert(sent==before);
    full=0; run_ticks(2);
    assert(sent==before+1 && word(1)>=99 && word(1)<=100 && word(5)>=298 && word(5)<=301);
    assert(word(7)>=498 && word(7)<=501 && status.peak_fwd_power==0);
    run_ticks(90); assert(sent==before+1);
    run_ticks(10); assert(sent==before+2 && word(5)>=149 && word(5)<=151);

    assert(word(7)>=99 && word(7)<=100);

    /* A band change interrupts even a pending report or partial triplet. */
    before=sent; capacity=0; signal_watts(500,125); run_ticks(225);
    assert(status.curr_vswr>2.9);
    status.curr_band=4; signal_watts(100,4); capacity=1; run_ticks(8);
    assert(sent==before && status.curr_fwd_power==0);
    run_ticks(70); assert(sent==before+1 && word(5)>=149 && word(5)<=151 && word(7)<=100);

    /* Wrong MUX, I2C errors and no conversion-ready must not send old data. */
    before=sent; first=starts;
    wrong=1; run_ticks(300); wrong=0;
    fail=1; run_ticks(100); fail=0;
    stuck=1; run_ticks(300); stuck=0;
    assert(sent==before && starts-first<20 && status.curr_fwd_power==0);
    run_ticks(125); assert(sent==before+1 && word(5)>=149 && word(5)<=151);
    /* A foreground stall is a gap, never an interpolation across old RF. */
    ticks+=2400; run_ticks(5); assert(status.curr_fwd_power==0);
    signal_watts(0,0); run_ticks(1400); before=sent;
    run_ticks(1300); assert(sent==before);
    run_ticks(800); assert(sent==before+1 && !word(1) && !word(5));
    signal_watts(500,20); run_ticks(105);
    assert(sent==before+2 && word(5)>=149 && word(5)<=151);
    /* Give the ADC a 10 ms crest inside a 100 ms reporting interval. */
    signal_watts(100,4); before=sent;
    for(unsigned i=0;i<100 && sent==before;i++) run_ticks(1);
    assert(sent==before+1);
    run_ticks(15); signal_watts(500,20); run_ticks(10); signal_watts(100,4); run_ticks(73);
    assert(sent==before+2 && word(1)>=99 && word(1)<=100 && word(7)>=498 && word(7)<=501);
    run_ticks(96);
    assert(sent==before+3 && word(7)>=99 && word(7)<=100);
    sweep(0.04,250); /* 1.5:1, including the former fixed pair rate. */
    sweep(0.25,250); /* A sustained 3:1 mismatch must still be detected. */
    /* Extra I2C overhead used to make both channels sample the wrong
     * part of the envelope repeatedly, giving >2.5:1 on a 1.5:1 load. */
    extra_ticks=60;
    sweep(0.04,250);
    sweep(0.25,250);
    envelope_hz=extra_ticks=0;
    /* Exercise first reports across different delays after returning to idle. */
    for(unsigned phase=0;phase<50;phase++) {
        signal_watts(0,0); run_ticks(1150+phase);
        before=sent;
        signal_watts(500,125); run_ticks(90);
        assert(sent==before+1 && word(1)>=498 && word(1)<=501);
        assert(word(5)>=298 && word(5)<=301);
    }
    puts("Sensor v2: ADC timing, busy/retry, interleaving, 9-byte reports, queue pressure, idle and wakeup passed");
    return 0;
}
