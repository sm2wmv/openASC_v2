/* Exercise the public bus adapter's failure reporting, not only the parser. */
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_port.h"
#include <assert.h>
#include <stdio.h>
static uint8_t reported;
void bus_port_init(void) {}
void bus_port_poll(void) {}
void bus_ping_init(void) {}
void bus_application_faults(uint8_t faults) { reported=faults; }
static void reset(uint8_t synchronized)
{
    uint8_t wire[WMV_FRAME_MAX],n,i;
    const wmv_message sync={1,0,0,0,WMV_SYNC,1,{25}};
    bus_set_address(7); bus_init(); reported=0;
    if(synchronized) {
        n=wmv_encode(&sync,wire);
        for(i=0;i<n;++i) wmv_rx_byte(&bus_instance,wire[i]);
    }
}
int main(void)
{
    wmv_failure failure;
    uint8_t i;
    reset(1); assert(!bus_get_failure(&failure) && !bus_get_failure(NULL));
    for(i=0;i<BUS_TX_QUEUE_SIZE;++i) assert(bus_add_tx_message(7,3,1,0x80,0,NULL)==WMV_OK);
    assert(bus_add_tx_message(7,5,1,0x18,1,(uint8_t[]){9})==WMV_FULL);
    assert(bus_get_failure(&failure) && failure.reason==WMV_FAILURE_FULL &&
           failure.address==5 && failure.command==0x18 && !failure.attempts);
    bus_check_tx_status(); assert(reported&WMV_FAULT_DELIVERY);
    assert(bus_check_critical_cmd_state());
    assert(bus_add_tx_message(0,4,1,0x16,0,NULL)==WMV_INVALID);
    assert(bus_get_failure(&failure) && failure.address==5); /* First fault retained. */
    reset(0);
    assert(bus_add_tx_message(7,4,1,0x16,0,NULL)==WMV_UNSYNCHRONIZED);
    assert(bus_get_failure(&failure) && failure.reason==WMV_FAILURE_UNSYNCHRONIZED && failure.address==4);
    reset(1);
    assert(bus_add_tx_message(0,4,1,0x16,0,NULL)==WMV_INVALID);
    assert(bus_get_failure(&failure) && failure.reason==WMV_FAILURE_INVALID && failure.command==0x16);
    reset(1);
    assert(bus_add_tx_message(7,11,1,0x1a,1,(uint8_t[]){1})==WMV_OK);
    assert(!bus_check_critical_cmd_state());
    assert(bus_add_tx_message(7,4,1,0x14,1,(uint8_t[]){1})==WMV_OK);
    assert(bus_check_critical_cmd_state()); /* RX combination shares the TX path. */
    puts("Bus API: original failed destination/command, queue rejection reasons, initialization and RX-only PTT classification passed");
    return 0;
}
