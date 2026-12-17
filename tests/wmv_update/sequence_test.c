/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise both ends of stop-and-wait, including retries driven by Timer2.
 * Delivery to the foreground is the execution boundary for this test.
 */
#include "wmv_bus/protocol.h"
#include "wmv_bus/bus_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t bytes[WMV_FRAME_MAX],n; } frame;
static wmv_bus panel,unit,other;
static const uint8_t toggle=BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS;
#ifdef WMV_UPDATE_PROTOTYPE
static const wmv_update_scope hold={1,4,12};
#endif

static void receive(wmv_bus *b,frame f)
{
    uint8_t i;
    for(i=0;i<f.n;i++) wmv_rx_byte(b,f.bytes[i]);
}
static frame encode(wmv_message m)
{
    frame f={{0},0};
    f.n=wmv_encode(&m,f.bytes);
    assert(f.n);
    return f;
}
static void synchronize(wmv_bus *b,uint8_t count)
{
    const wmv_message sync={1,0,0,0,WMV_SYNC,1,{count}};
    receive(b,encode(sync));
}
static void start(wmv_bus *b,uint8_t address)
{
    assert(wmv_init(b,address,0,0));
    synchronize(b,255);
    assert(b->synchronized);
}
static frame transmit(wmv_bus *b,uint8_t cmd)
{
    frame f={{0},0};
    b->slot_active=1;
    f.n=wmv_next_tx(b,f.bytes);
    assert(f.n && f.bytes[5]==cmd);
    wmv_tx_complete(b);
    return f;
}
static void queue(wmv_bus *from,wmv_bus *to,uint8_t command)
{
    wmv_message msg={from->address,to->address,0,WMV_ACK_REQUEST,command,1,{1}};
    assert(wmv_send(from,&msg)==WMV_OK);
}
static void establish(wmv_bus *from,wmv_bus *to)
{
    frame f=transmit(from,WMV_SEQUENCE_OPEN);
    assert(f.n==10 && !(f.bytes[4]&WMV_ACK_REQUEST));
    receive(to,f);
    f=transmit(to,WMV_ACK);
    assert(!f.bytes[4] && f.n==12);
    receive(from,f);
    assert(from->tx_count && !from->waiting_ack && !from->opening);
}
static frame retry(wmv_bus *from,frame original)
{
    unsigned ticks=0;
    frame again;
    while(!from->retry_due) { wmv_tick(from); assert(++ticks<5200); }
    again=transmit(from,original.bytes[5]);
    assert(original.n==again.n && !memcmp(original.bytes,again.bytes,again.n));
    return again;
}
static void lost_ack(void)
{
    wmv_message rx;
    frame open,action,ack,second;
    unsigned executions=0;
    start(&panel,4); start(&unit,234);
    queue(&panel,&unit,toggle);
    queue(&panel,&unit,toggle); /* Identical second operator action. */
    open=transmit(&panel,WMV_SEQUENCE_OPEN);
    receive(&unit,open);
    transmit(&unit,WMV_ACK); /* Lose even the first OPEN acknowledgement. */
    receive(&unit,retry(&panel,open));
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(!unit.rx_count && panel.tx_count==2);
    action=transmit(&panel,toggle);
    receive(&unit,action);
    ack=transmit(&unit,WMV_ACK); /* Lost after the actuator executed. */
    if(wmv_receive(&unit,&rx)) ++executions;
    assert(executions==1 && rx.cmd==toggle);
    receive(&unit,retry(&panel,action));
    if(wmv_receive(&unit,&rx)) ++executions;
    assert(executions==1 && unit.reply_count==1);
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(panel.tx_count==1 && !panel.waiting_ack);
    second=transmit(&panel,toggle);
    assert(action.bytes[4]!=second.bytes[4] && action.n==second.n);
    receive(&panel,ack); /* A delayed acknowledgement for the first click. */
    assert(panel.waiting_ack);
    {
        wmv_message wrong={unit.address,panel.address,0,ack.bytes[4],WMV_ACK,2,{0}};
        wrong.data[0]=second.bytes[8]; wrong.data[1]=second.bytes[9];
        receive(&panel,encode(wrong)); /* Right peer and CRC, wrong number. */
        assert(panel.waiting_ack);
    }
    receive(&unit,second);
    if(wmv_receive(&unit,&rx)) ++executions;
    assert(executions==2);
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(!panel.tx_count);
    receive(&unit,action); /* Out of order after a newer action. */
    assert(!unit.rx_count);
}
static void interlock(void)
{
    wmv_message rx;
    frame command;
    start(&panel,4); start(&unit,12);
    unit.defer_critical_ack=1;
    queue(&panel,&unit,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    establish(&panel,&unit);
    command=transmit(&panel,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    receive(&unit,command);
    receive(&unit,retry(&panel,command));
    assert(unit.rx_count==1 && !unit.reply_count && wmv_peek(&unit,&rx));
    rx.data[0]=2;
    receive(&unit,encode(rx)); /* Same sequence, conflicting data while held. */
    assert(unit.rx_count==1 && !unit.reply_count);
    assert(wmv_peek(&unit,&rx) && rx.data[0]==1);
    unit.reply_count=WMV_REPLY_CAPACITY;
    assert(!wmv_consume(&unit,&rx) && unit.rx_count==1);
    unit.reply_count=0;
    assert(wmv_consume(&unit,&rx)); /* PTT now released. */
    transmit(&unit,WMV_ACK);
    rx.data[0]=2;
    receive(&unit,encode(rx));
    assert(!unit.rx_count && !unit.reply_count);
    receive(&unit,retry(&panel,command));
    assert(!unit.rx_count && unit.reply_count==1);
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(!panel.tx_count && !wmv_critical_pending(&panel));
}
static void expired_interlock(void)
{
    wmv_message rx;
    frame request;
    unsigned i;
    start(&panel,4); start(&unit,12);
    unit.defer_critical_ack=1;
    queue(&panel,&unit,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    establish(&panel,&unit);
    request=transmit(&panel,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    receive(&unit,request);
    assert(wmv_peek(&unit,&rx));
    for(i=0;i<2*(255*4+1);i++) wmv_tick(&unit);
    assert(!wmv_consume(&unit,&rx) && !unit.rx_count && !unit.reply_count);
    /* A fresh retry is still the expected sequence. */
    receive(&unit,retry(&panel,request));
    assert(wmv_receive(&unit,&rx));
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(!panel.tx_count);

    /* Expiration applies to requests behind a stalled head as well. */
    receive(&unit,encode((wmv_message){7,0,0,0,2,1,{1}}));
    queue(&panel,&unit,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    request=transmit(&panel,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    receive(&unit,request);
    for(i=0;i<2*(255*4+1);i++) wmv_tick(&unit);
    assert(wmv_receive(&unit,&rx) && rx.from_addr==7);
    assert(!wmv_receive(&unit,&rx) && !unit.reply_count);
    for(i=0;i<255*4+1;i++) wmv_tick(&unit);
    assert(!unit.rx_count);
}
static void restart(void)
{
    wmv_message rx;
    frame command;
    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    establish(&panel,&unit);
    command=transmit(&panel,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    receive(&unit,command);
    assert(wmv_receive(&unit,&rx));
    start(&unit,12); /* Output already changed, but the reply and RAM were lost. */
    receive(&unit,retry(&panel,command));
    assert(!unit.rx_count);
    receive(&panel,transmit(&unit,WMV_NACK));
    assert(!panel.tx_count && panel.critical_failed && (panel.faults&WMV_FAULT_DELIVERY));
    start(&panel,4);
    queue(&panel,&unit,toggle);
    establish(&panel,&unit);
    start(&unit,12); /* Reset BEFORE the first data attempt can be recovered. */
    receive(&unit,transmit(&panel,toggle));
    receive(&panel,transmit(&unit,WMV_NACK));
    establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle));
    assert(wmv_receive(&unit,&rx));
    receive(&panel,transmit(&unit,WMV_ACK));
    start(&panel,4); /* Restarting the sender with the same address and payload. */
    queue(&panel,&unit,toggle);
    establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle));
    assert(wmv_receive(&unit,&rx));
}
static void peers_and_wrap(void)
{
    unsigned i;
    wmv_message rx;
    frame f;
    start(&panel,4); start(&unit,12); start(&other,254);
    for(i=0;i<270;i++) {
        wmv_bus *from=(i&1) ? &panel : &other;
        queue(from,&unit,toggle);
        if(i<2) establish(from,&unit);
        f=transmit(from,toggle);
        assert(f.bytes[4]==2*((i/2)%127+1)+1);
        receive(&unit,f);
        assert(wmv_receive(&unit,&rx) && rx.from_addr==from->address);
        if(i>=252 && i<258) {
            transmit(&unit,WMV_ACK);
            receive(&unit,retry(from,f));
            assert(!unit.rx_count);
        }
        receive(from,transmit(&unit,WMV_ACK));
        assert(!from->tx_count);
    }
    queue(&panel,&other,toggle);
    establish(&panel,&other);
    f=transmit(&panel,toggle);
    assert(f.bytes[4]==3); /* Independent sequence for the second destination. */
    receive(&other,f);
    receive(&panel,transmit(&other,WMV_ACK));
    assert(wmv_receive(&other,&rx));
    rx.flags=WMV_ACK_REQUEST; rx.to_addr=0;
    assert(wmv_send(&panel,&rx)==WMV_OK);
    f=transmit(&panel,toggle);
    assert(!f.bytes[4]);
    receive(&other,f); receive(&other,f);
    assert(other.rx_count==2 && !other.reply_count); /* Broadcasts are unchanged. */
}
static void cancelled_and_exhausted(void)
{
    unsigned i;
    wmv_message rx;
    frame f;
    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle));
    assert(wmv_receive(&unit,&rx));
    receive(&panel,transmit(&unit,WMV_ACK));
    for(i=0;i<126;i++) {
        queue(&panel,&unit,toggle);
        assert(wmv_cancel_tx_head(&panel));
    }
    queue(&panel,&unit,toggle);
    establish(&panel,&unit);
    f=transmit(&panel,toggle);
    assert(f.bytes[4]==3);
    receive(&unit,f);
    assert(wmv_receive(&unit,&rx));
    transmit(&unit,WMV_ACK);
    for(i=1;i<8;i++) {
        receive(&unit,retry(&panel,f));
        assert(!unit.rx_count);
        transmit(&unit,WMV_ACK);
    }
    while(!panel.retry_due) wmv_tick(&panel);
    assert(!wmv_next_tx(&panel,f.bytes) && !panel.tx_count);
    assert(panel.stats.exhausted==1 && panel.failure.attempts==8);
}
static void pressure(void)
{
    wmv_message rx,report={3,0,0,0,2,1,{1}};
    frame command;
    uint8_t i;
    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    for(i=0;i<BUS_RX_QUEUE_SIZE;i++) receive(&unit,encode(report));
    command=transmit(&panel,toggle);
    receive(&unit,command);
    assert(unit.stats.rx_full==1 && !unit.reply_count);
    assert(wmv_receive(&unit,&rx) && rx.cmd==2);
    receive(&unit,retry(&panel,command));
    assert(unit.rx_count==BUS_RX_QUEUE_SIZE && unit.reply_count==1);
    transmit(&unit,WMV_ACK);
    receive(&unit,retry(&panel,command));
    assert(unit.rx_count==BUS_RX_QUEUE_SIZE && unit.reply_count==1);
    receive(&panel,transmit(&unit,WMV_ACK));
    for(i=1;i<BUS_RX_QUEUE_SIZE;i++) assert(wmv_receive(&unit,&rx) && rx.cmd==2);
    assert(wmv_receive(&unit,&rx) && rx.cmd==toggle && !unit.rx_count);
}
static void discarded_rx(uint8_t maintenance)
{
    unsigned consumed,i;
    wmv_message rx;
    frame action;
    for(consumed=0;consumed<2;consumed++) {
        start(&panel,4); start(&unit,12);
        queue(&panel,&unit,toggle); establish(&panel,&unit);
        action=transmit(&panel,toggle);
        receive(&unit,action);
        transmit(&unit,WMV_ACK); /* Lost. */
        if(consumed) assert(wmv_receive(&unit,&rx));
        if(maintenance) {
#ifdef WMV_UPDATE_PROTOTYPE
            assert(wmv_hold_begin(&unit,hold));
            assert(wmv_hold_end(&unit,hold));
#endif
        } else {
            for(i=0;i<48000u;i++) wmv_tick(&unit);
            assert(!unit.synchronized);
            synchronize(&unit,255);
        }
        receive(&unit,retry(&panel,action));
        assert(!unit.rx_count);
        receive(&panel,transmit(&unit,consumed ? WMV_ACK : WMV_NACK));
        assert(!panel.tx_count && panel.stats.exhausted==!consumed);
    }
}
#ifdef WMV_UPDATE_PROTOTYPE
static void held_releases(void)
{
    unsigned i;
    frame stop;
    wmv_message rx;
    /* A restarted sender can already have an OPEN for the same number
     * while its previous command is still waiting for the foreground. */
    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle));
    transmit(&unit,WMV_ACK);
    start(&panel,4);
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    assert(wmv_hold_begin(&unit,hold) && wmv_hold_end(&unit,hold));
    receive(&unit,transmit(&panel,toggle));
    assert(wmv_receive(&unit,&rx) && !unit.rx_count);
    receive(&panel,transmit(&unit,WMV_ACK));

    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle));
    assert(wmv_receive(&unit,&rx));
    receive(&panel,transmit(&unit,WMV_ACK));
    for(i=0;i<126;i++) {
        queue(&panel,&unit,toggle);
        assert(wmv_hold_begin(&panel,hold) && wmv_hold_end(&panel,hold));
    }
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle)); /* Same number, new action. */
    assert(wmv_receive(&unit,&rx));
    receive(&panel,transmit(&unit,WMV_ACK));

    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,BUS_CMD_ROTATOR_STOP);
    queue(&panel,&unit,toggle);
    queue(&panel,&unit,BUS_CMD_ROTATOR_STOP);
    receive(&unit,transmit(&panel,WMV_SEQUENCE_OPEN));
    assert(wmv_hold_begin(&panel,hold) && panel.tx_count==2);
    receive(&panel,transmit(&unit,WMV_ACK));
    stop=transmit(&panel,BUS_CMD_ROTATOR_STOP);
    receive(&unit,stop);
    assert(wmv_hold_begin(&unit,hold) && unit.rx_count==1 && !unit.reply_count);
    receive(&unit,retry(&panel,stop));
    assert(wmv_receive(&unit,&rx) && rx.cmd==BUS_CMD_ROTATOR_STOP && !unit.rx_count);
    receive(&panel,transmit(&unit,WMV_ACK));
    establish(&panel,&unit); /* Bridge the hole left by the cancelled toggle. */
    receive(&unit,transmit(&panel,BUS_CMD_ROTATOR_STOP));
    assert(wmv_receive(&unit,&rx) && rx.cmd==BUS_CMD_ROTATOR_STOP);
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(wmv_hold_end(&panel,hold) && wmv_hold_end(&unit,hold));

    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,BUS_CMD_ROTATOR_STOP); establish(&panel,&unit);
    stop=transmit(&panel,BUS_CMD_ROTATOR_STOP);
    receive(&unit,stop);
    assert(wmv_receive(&unit,&rx));
    start(&unit,12); /* Acted, reset, no ACK. A hold cannot erase attempt one. */
    assert(wmv_hold_begin(&panel,hold) && panel.waiting_ack);
    receive(&unit,retry(&panel,stop));
    receive(&panel,transmit(&unit,WMV_NACK));
    assert(!panel.tx_count && panel.failure.attempts==2 && !unit.rx_count);
}
#endif
static void lost_slot(void)
{
    frame action;
    wmv_message report={8,0,0,0,BUS_CMD_PING,1,{1}},rx;
    start(&panel,4); start(&unit,12);
    unit.defer_critical_ack=1;
    queue(&panel,&unit,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT); establish(&panel,&unit);
    action=transmit(&panel,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    receive(&unit,action);
    queue(&unit,&panel,toggle);
    assert(unit.rx_count && unit.tx_count);
    synchronize(&unit,12); /* Address 12 no longer has a slot. */
    assert(!unit.synchronized && !unit.rx_count && !unit.tx_count && !unit.reply_count);
    synchronize(&unit,255);
    receive(&unit,retry(&panel,action));
    assert(!unit.rx_count);
    receive(&panel,transmit(&unit,WMV_NACK));
    assert(panel.critical_failed && !panel.tx_count);

    /* A still-active node must also retire traffic from and to lost peers.
     * Preserve the other node's report and STOP in their original order. */
    start(&panel,4); start(&unit,12); start(&other,8);
    queue(&unit,&panel,toggle); establish(&unit,&panel);
    queue(&panel,&unit,BUS_CMD_DRIVER_ACTIVATE_ANT_OUTPUT);
    queue(&panel,&other,BUS_CMD_ROTATOR_STOP);
    transmit(&panel,WMV_SEQUENCE_OPEN);
    action=transmit(&unit,toggle);
    receive(&panel,action);
    receive(&panel,encode(report));
    assert(panel.rx_count==2 && panel.reply_count==1 && panel.waiting_ack);
    synchronize(&panel,12);
    assert(panel.synchronized && panel.critical_failed && panel.tx_count==1);
    assert(!panel.waiting_ack && !panel.reply_count && panel.failure.address==12);
    assert(wmv_receive(&panel,&rx) && rx.from_addr==8 && !panel.rx_count);
    establish(&panel,&other);
    receive(&other,transmit(&panel,BUS_CMD_ROTATOR_STOP));
    receive(&panel,transmit(&other,WMV_ACK));
    assert(!panel.tx_count);
    synchronize(&panel,255);
    receive(&panel,retry(&unit,action));
    assert(!panel.rx_count);
    receive(&unit,transmit(&panel,WMV_NACK));
    assert(!unit.tx_count && unit.stats.exhausted==1);

#ifdef WMV_UPDATE_PROTOTYPE
    wmv_message request={4,0,0,0,WMV_HOLD_ALL,10,{1,12,1}};
    start(&panel,4);
    assert(wmv_hold_begin(&panel,hold) && wmv_send(&panel,&request)==WMV_OK);
    synchronize(&panel,4);
    assert(!panel.synchronized && !panel.tx_count && !wmv_hold_end(&panel,hold));
    synchronize(&panel,255);
    request.to_addr=12; request.cmd=WMV_IDENTIFY;
    assert(wmv_send(&panel,&request)==WMV_OK);
    synchronize(&panel,12);
    assert(panel.synchronized && !panel.tx_count && wmv_send(&panel,&request)==WMV_INVALID);
    synchronize(&panel,255);
    assert(wmv_same_update(panel.hold,hold) && wmv_hold_end(&panel,hold));
#endif
}
static void late_reply(void)
{
    unsigned i;
    wmv_message rx;
    frame action,ack;
    uint8_t wire[WMV_FRAME_MAX];
    start(&panel,4); start(&unit,12);
    queue(&panel,&unit,toggle); establish(&panel,&unit);
    receive(&unit,transmit(&panel,toggle));
    assert(wmv_receive(&unit,&rx));
    while(!panel.retry_due) wmv_tick(&panel);
    assert(!panel.slot_active && !wmv_next_tx(&panel,wire));
    receive(&panel,transmit(&unit,WMV_ACK));
    assert(!panel.tx_count && !panel.stats.retries);

    queue(&panel,&unit,toggle);
    action=transmit(&panel,toggle);
    receive(&unit,action);
    assert(wmv_receive(&unit,&rx));
    for(i=1;i<8;i++) {
        transmit(&unit,WMV_ACK);
        receive(&unit,retry(&panel,action));
    }
    ack=transmit(&unit,WMV_ACK);
    while(panel.wraps<4 || panel.phase<4u*panel.device_count) wmv_tick(&panel);
    for(i=0;i+1u<ack.n;i++) wmv_rx_byte(&panel,ack.bytes[i]);
    wmv_tick(&panel); /* Final deadline arrives during the ACK. */
    assert(panel.retry_due && !wmv_next_tx(&panel,wire) && panel.waiting_ack);
    wmv_rx_byte(&panel,ack.bytes[i]);
    assert(!panel.tx_count && !panel.stats.exhausted);
}
int main(void)
{
    lost_ack(); interlock(); restart(); peers_and_wrap(); pressure(); cancelled_and_exhausted();
    discarded_rx(0); lost_slot(); late_reply(); expired_interlock();
#ifdef WMV_UPDATE_PROTOTYPE
    discarded_rx(1); held_releases();
#endif
    puts("WMV2 sequence: ACK loss and timing, PTT, restart, wrap, peers, pressure and SYNC loss passed");
    return 0;
}
