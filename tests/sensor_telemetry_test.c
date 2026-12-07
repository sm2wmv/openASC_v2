#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "powermeter/sensor_unit/main.h"
#include "powermeter/telemetry.h"
static uint8_t ready=1,capacity=1,received[7];
static unsigned sent;
static bus_result result=WMV_OK;
uint8_t bus_allowed_to_send(void) { return ready; }
uint8_t bus_tx_available(void) { return capacity; }
uint8_t bus_get_address(void) { return 16; }
bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t length,const uint8_t *data)
{
    assert(from==16 && to==BUS_BROADCAST_ADDR && !flags && cmd==BUS_CMD_POWERMETER_STATUS && length==7);
    if(result==WMV_OK) { ++sent; memcpy(received,data,7); }
    return result;
}
static void send(MeterTelemetry *s) { meter_telemetry_send(s,PICKUP_TYPE_3000W,1500,15,1.22); }
int main(void)
{
    MeterTelemetry s={0,0,0,0};
    unsigned i;
    meter_telemetry_tick(&s,2000); send(&s); assert(!sent); /* No fabricated startup reading. */
    meter_telemetry_sample(&s,0); send(&s); assert(sent==1 && s.sleeping);
    meter_telemetry_tick(&s,1999); send(&s); assert(sent==1);
    meter_telemetry_tick(&s,1); send(&s); assert(sent==2);
    meter_telemetry_sample(&s,1500); send(&s); assert(sent==3 && !s.sleeping);
    assert(received[1]==5 && received[2]==220 && received[3]==0 && received[4]==15 && received[6]==122);
    for(i=0;i<1000;++i) send(&s);
    assert(sent==3);
    meter_telemetry_tick(&s,200); ready=0; send(&s); assert(sent==3);
    ready=1; capacity=0; send(&s); assert(sent==3);
    capacity=1; result=WMV_FULL; send(&s); assert(sent==3 && s.transmit_ms==200);
    result=WMV_OK; send(&s); assert(sent==4 && s.transmit_ms==0);
    meter_telemetry_tick(&s,800); assert(s.sleeping); send(&s); assert(sent==4);
    meter_telemetry_tick(&s,1200); send(&s); assert(sent==5);
    puts("Power telemetry: active/idle rate, immediate wakeup, bounded traffic and queue retry passed");
    return 0;
}
