#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "powermeter/sensor_unit/main.h"
#include "powermeter/telemetry.h"
static uint8_t ready=1,capacity=1,received[9];
static unsigned sent;
static bus_result result=WMV_OK;
uint8_t bus_allowed_to_send(void) { return ready; }
uint8_t bus_tx_available(void) { return capacity; }
uint8_t bus_get_address(void) { return 16; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    assert(from==16 && to==BUS_BROADCAST_ADDR && !flags && cmd==BUS_CMD_POWERMETER_STATUS && length==sizeof received);
    if(result==WMV_OK) { ++sent; memcpy(received,data,sizeof received); }
    return result;
}
static struct_status sample={.curr_fwd_power=1500,.curr_ref_power=15,.curr_vswr=1.22};
static void send(MeterTelemetry *s) { meter_telemetry_send(s,PICKUP_TYPE_3000W,&sample); }
static unsigned peak(void) { return received[7]*256u+received[8]; }
int main(void)
{
    MeterTelemetry s={0,0,0,0};
    unsigned i;
    meter_telemetry_tick(&s,2000); send(&s); assert(!sent); /* No fabricated startup reading. */
    meter_telemetry_sample(&s,0,0); send(&s); assert(sent==1 && s.sleeping);
    meter_telemetry_sample(&s,0,0);
    meter_telemetry_tick(&s,1999); send(&s); assert(sent==1);
    meter_telemetry_tick(&s,1); send(&s); assert(sent==2);
    meter_telemetry_sample(&s,1500,sample.peak_fwd_power); send(&s); assert(sent==3 && !s.sleeping);
    assert(received[1]==5 && received[2]==220 && received[3]==0 && received[4]==15 && received[5]==0 && received[6]==122);
    /* 960 timer events = one second. Send exactly every 96 ticks. */
    for(i=1;i<=960;++i) {
        meter_telemetry_tick(&s,1);
        if(i%24==0) meter_telemetry_sample(&s,1500,sample.peak_fwd_power);
        send(&s); assert(sent==3+i/96);
    }
    meter_telemetry_tick(&s,96); send(&s); assert(sent==13); /* No stale repeat. */
    meter_telemetry_sample(&s,1500,sample.peak_fwd_power);
    sample.peak_fwd_power=2500;
    ready=0; send(&s); assert(sent==13 && sample.peak_fwd_power==2500);
    capacity=0; ready=1; meter_telemetry_tick(&s,215); send(&s); assert(sent==13);
    capacity=1; result=WMV_FULL; send(&s); assert(sent==13 && s.transmit_ticks==311);
    assert(sample.peak_fwd_power==2500);
    result=WMV_OK; send(&s); assert(sent==14 && !s.transmit_ticks);
    assert(peak()==2500 && sample.peak_fwd_power==0);
    meter_telemetry_sample(&s,0,0);
    for(i=0;i<1000;++i) send(&s);
    assert(sent==14);
    meter_telemetry_tick(&s,785); assert(s.sleeping); send(&s); assert(sent==14);
    meter_telemetry_tick(&s,1215); send(&s); assert(sent==15);
    assert(peak()==1500); /* The interval peak cannot be below the live reading. */
    sample.curr_fwd_power=sample.curr_ref_power=sample.curr_vswr=0;
    sample.peak_fwd_power=1450;
    meter_telemetry_sample(&s,0,sample.peak_fwd_power); send(&s);
    assert(sent==16 && !s.sleeping && !received[1] && !received[2] && peak()==1450);
    meter_telemetry_tick(&s,96); meter_telemetry_sample(&s,0,0); send(&s);
    assert(sent==17 && !peak());
    meter_telemetry_tick(&s,96); sample.peak_fwd_power=70000;
    meter_telemetry_sample(&s,0,sample.peak_fwd_power); send(&s); assert(peak()==65535);
    puts("Power telemetry: active/idle rate, immediate wakeup, bounded traffic and queue retry passed");
    return 0;
}
