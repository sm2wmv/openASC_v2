/* Exercise the public bus adapter's failure reporting, not only the parser. */
#include "wmv_bus/bus.h"
#include "wmv_bus/bus_port.h"
#include "wmv_bus/bus_commands.h"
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
#ifdef WMV_TRANSACTIONS
static void check_tracking(void)
{
    uint8_t seq,second,i,n,wire[WMV_FRAME_MAX];
    wmv_message ack={3,7,0,0,WMV_ACK,2,{0}};
    reset(1);
    assert(bus_add_tx_message_tracked(7,3,1,BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS,
                                      1,(uint8_t[]){0},&seq)==WMV_OK && seq==2);
    assert(bus_add_tx_message_tracked(7,3,1,0x80,0,NULL,&second)==WMV_OK && second==4);
    assert(bus_tx_request_unsent(3,seq) && bus_tx_request_unsent(3,second));
    assert(!bus_tx_request_unsent(4,seq));
    bus_instance.slot_active=1;
    assert(bus_next_tx(wire) && wire[5]==WMV_SEQUENCE_OPEN);
    wmv_tx_complete(&bus_instance);
    assert(bus_tx_request_unsent(3,seq));
    ack.data[0]=wire[7]; ack.data[1]=wire[8];
    n=wmv_encode(&ack,wire);
    for(i=0;i<n;++i) wmv_rx_byte(&bus_instance,wire[i]);
    assert(bus_tx_request_unsent(3,seq));
    assert(bus_next_tx(wire) && wire[5]==BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS);
    assert(wire[4]==(seq|WMV_ACK_REQUEST));
    wmv_tx_complete(&bus_instance);
    assert(!bus_tx_request_unsent(3,seq) && bus_tx_request_unsent(3,second));
    /* A lost request ACK must not change its number or require another OPEN. */
    while(!bus_instance.retry_due) wmv_tick(&bus_instance);
    bus_instance.slot_active=1;
    assert(bus_next_tx(wire) && wire[4]==(seq|WMV_ACK_REQUEST));
    wmv_tx_complete(&bus_instance);
    assert(!bus_tx_request_unsent(3,seq));
    reset(1);
    for(i=0;i<128;++i) {
        assert(bus_add_tx_message_tracked(7,3,1,0x80,0,NULL,&seq)==WMV_OK);
        assert(seq==2u*(1u+i%127u) && bus_tx_request_unsent(3,seq));
        assert(wmv_cancel_tx_head(&bus_instance));
    }
}
#endif
int main(void)
{
    wmv_failure failure;
    uint8_t i,seq=0xff;
#ifdef WMV_TRANSACTIONS
    check_tracking();
#endif
    reset(1);
    assert(bus_add_tx_message_tracked(7,0,1,0x80,0,NULL,&seq)==WMV_OK && !seq);
    reset(1); assert(!bus_get_failure(&failure) && !bus_get_failure(NULL));
#ifdef WMV_UPDATE_PROTOTYPE
    {
        const wmv_update_scope hold={141,7,3};
        assert(wmv_hold_begin(&bus_instance,hold));
#ifdef WMV_TRANSACTIONS
        {
            wmv_message report={3,7,0,3,BUS_CMD_AMPLIFIER_GET_STATUS,7,{0,3,1,5,0,1,2}};
            assert(wmv_hold_permitted(&bus_instance,&report));
            report.length=1;
            assert(!wmv_hold_permitted(&bus_instance,&report));
        }
#endif
        assert(bus_add_tx_message(7,3,1,0x62,1,(uint8_t[]){0})==WMV_BLOCKED);
        assert(bus_add_rx_message(3,7,0,0x80,1,(uint8_t[]){'x'})==WMV_BLOCKED);
        bus_set_is_master(0,0);
        assert(bus_instance.hold.session==hold.session);
        reset(1);
        assert(wmv_hold_end(&bus_instance,hold));
    }
#endif
    for(i=0;i<BUS_TX_QUEUE_SIZE;++i) assert(bus_add_tx_message(7,3,1,0x80,0,NULL)==WMV_OK);
    seq=0xfe;
    assert(bus_add_tx_message_tracked(7,3,1,0x80,0,NULL,&seq)==WMV_FULL && !seq);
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
