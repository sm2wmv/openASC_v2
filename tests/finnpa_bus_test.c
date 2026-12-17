/* Run FinnPA's foreground policy against the real WMV2 queues and a second
 * transport. Advance one transmit opportunity per node, without AVR timing. */
#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/main.h"
#include "amplifiers/finnpa/ctrl_board/ext_control.h"
#include "wmv_bus/bus_port.h"
#include <stdio.h>

uint8_t PORTL,PORTD,PORTG,PORTJ,PORTC,PORTE,PINA,PINK,PINE,PING;
unsigned short a2dConvert10bit(unsigned char channel) { return channel ? 300 : 600; }
void bus_port_poll(void) {}
void bus_port_init(void) {}
static wmv_bus panel;
static unsigned presses,releases,broadcasts;

static void receive(wmv_bus *unit,const uint8_t *wire,uint8_t length)
{
    uint8_t i;
    for(i=0;i<length;++i) wmv_rx_byte(unit,wire[i]);
}
static void sync_slots(uint8_t count)
{
    wmv_message sync={2,0,0,0,WMV_SYNC,1,{count}};
    uint8_t wire[WMV_FRAME_MAX],n=wmv_encode(&sync,wire);
    receive(&bus_instance,wire,n); receive(&panel,wire,n);
}
static void start(uint8_t parent)
{
    wmv_message on={parent,BUS_ADDR,0,0,BUS_CMD_AMPLIFIER_TOGGLE_MAINS_STATUS,1,{0}};
    ee_legacy(); PINA=PINK=PINE=PING=255;
    controller_init(); bus_set_address(BUS_ADDR); bus_init();
    assert(wmv_init(&panel,parent,0,0)); sync_slots(25);
    bus_parse_message(&on); assert(main_status.parent_addr==parent);
    presses=releases=broadcasts=0;
}
static void button(uint8_t pressed)
{
    if(pressed) PINA&=~1u; else PINA|=1u;
    controller_poll(5,1); controller_poll(5,1);
}
static void exchange(void)
{
    uint8_t wire[WMV_FRAME_MAX],n;
    wmv_message message;
    bus_instance.slot_active=panel.slot_active=1;
    n=bus_next_tx(wire);
    if(n) { receive(&panel,wire,n); wmv_tx_complete(&bus_instance); }
    while(wmv_receive(&panel,&message)) {
        if(message.cmd==BUS_CMD_SET_PTT_STATUS) {
            assert(message.to_addr==panel.address && message.length==2);
            if(message.data[1]) ++presses; else ++releases;
        }
        if(message.cmd==BUS_CMD_AMPLIFIER_GET_STATUS && !message.to_addr) ++broadcasts;
    }
    n=wmv_next_tx(&panel,wire);
    if(n) { receive(&bus_instance,wire,n); wmv_tx_complete(&panel); }
}
static void drain(void)
{
    unsigned n;
    for(n=0;n<32 && (bus_instance.tx_count || panel.reply_count);++n) exchange();
    assert(bus_tx_idle() && !panel.reply_count);
    controller_poll(1,1);
}
static void prime(void)
{
    controller_poll(1,1); controller_poll(1,1); drain();
    assert(broadcasts==1);
}
static void toggle_ack(uint8_t sequence,uint8_t drop)
{
    uint8_t wire[WMV_FRAME_MAX],n=bus_next_tx(wire);
    assert(n && wire[5]==WMV_ACK && wire[4]==sequence);
    if(!drop) receive(&panel,wire,n);
    wmv_tx_complete(&bus_instance);
}
static uint8_t toggle(uint8_t flags)
{
    wmv_message request={panel.address,BUS_ADDR,0,flags,BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS,1,{0}};
    wmv_message rx;
    uint8_t wire[WMV_FRAME_MAX],n;
    assert(wmv_send(&panel,&request)==WMV_OK);
    bus_instance.slot_active=panel.slot_active=1;
    n=wmv_next_tx(&panel,wire);
    if(n && wire[5]==WMV_SEQUENCE_OPEN) {
        receive(&bus_instance,wire,n); wmv_tx_complete(&panel);
        assert(!bus_check_rx_status(&rx));
        toggle_ack(0,0);
        n=wmv_next_tx(&panel,wire);
    }
    assert(n && wire[5]==request.cmd);
    receive(&bus_instance,wire,n); wmv_tx_complete(&panel);
    assert(bus_check_rx_status(&rx) && rx.cmd==request.cmd && rx.flags==wire[4]);
    bus_parse_message(&rx);
    return rx.flags&WMV_SEQUENCE_MASK;
}
static void check_status(const wmv_message *m,uint8_t to,uint8_t sequence)
{
    assert(m->cmd==BUS_CMD_AMPLIFIER_GET_STATUS && m->from_addr==BUS_ADDR && m->to_addr==to);
    assert(to ? (m->flags&WMV_ACK_REQUEST) && (m->flags&WMV_SEQUENCE_MASK) : !m->flags);
    assert(m->length==(sequence ? 7 : 6) && (!sequence || m->data[6]==sequence));
    assert(!m->data[0] && m->data[1]==main_status.amp_flags && m->data[2]==main_status.amp_op_status);
    assert(m->data[3]==main_status.curr_band && m->data[4]==main_status.curr_segment &&
           m->data[5]==main_status.curr_ant_comb);
}
static void check_toggle(void)
{
    wmv_message tune={1,BUS_ADDR,0,0,BUS_CMD_AMPLIFIER_TUNE,4,{0,BAND_160M,0,3}},rx;
    uint8_t wire[WMV_FRAME_MAX],sequence,n;
    start(1);
    bus_parse_message(&tune);
    controller_poll(3,1); controller_poll(2,1); controller_poll(1,1); drain();
    sequence=toggle(WMV_ACK_REQUEST);
    assert(sequence && main_status.amp_op_status==AMP_OP_STATUS_READY && bus_instance.tx_count==1);
    toggle_ack(sequence,1); /* The status can arrive before an ACK for the toggle. */
    n=bus_next_tx(wire); assert(n);
    receive(&panel,wire,n); wmv_tx_complete(&bus_instance);
    assert(wmv_receive(&panel,&rx));
    check_status(&rx,1,sequence);
    assert((rx.flags&WMV_SEQUENCE_MASK)!=sequence); /* Independent reverse direction. */
    exchange(); assert(bus_tx_idle() && panel.waiting_ack);
    while(!panel.retry_due) wmv_tick(&panel);
    panel.slot_active=1;
    n=wmv_next_tx(&panel,wire);
    assert(n && wire[5]==BUS_CMD_AMPLIFIER_TOGGLE_OPERATE_STBY_STATUS);
    receive(&bus_instance,wire,n); wmv_tx_complete(&panel);
    assert(!bus_check_rx_status(&rx)); /* Duplicate gets only the transport ACK. */
    toggle_ack(sequence,0);
    assert(!panel.tx_count && bus_tx_idle() && main_status.amp_op_status==AMP_OP_STATUS_READY);
    controller_poll(1,1);
    assert(bus_instance.tx_count==1);
    check_status(&bus_instance.tx[bus_instance.tx_head],0,0);
    drain();

    /* A fresh command within the switching lockout is ACKed but rejected. */
    n=toggle(WMV_ACK_REQUEST); assert(n && n!=sequence);
    toggle_ack(n,0); controller_poll(1,1);
    assert(bus_tx_idle() && main_status.amp_op_status==AMP_OP_STATUS_READY);
    controller_poll(OPERATE_STBY_OPERATE_LIMIT,1); drain();
    sequence=toggle(WMV_ACK_REQUEST); toggle_ack(sequence,0);
    assert(sequence && main_status.amp_op_status==AMP_OP_STATUS_STDBY && bus_instance.tx_count==1);
    check_status(&bus_instance.tx[bus_instance.tx_head],1,sequence);
}
static void check_toggle_reporting(void)
{
    uint8_t sequence,type=DEVICE_ID_AMP_CTRL_BOARD;
    start(1); prime();
    /* A second requester gets the echo. The parent still gets its own report. */
    assert(wmv_init(&panel,4,0,0)); sync_slots(25);
    sequence=toggle(WMV_ACK_REQUEST); toggle_ack(sequence,0);
    assert(sequence && bus_instance.tx_count==1 && main_status.parent_addr==1);
    check_status(&bus_instance.tx[bus_instance.tx_head],4,sequence);
    controller_poll(1,1); controller_poll(1,1);
    assert(bus_instance.tx_count==3);
    check_status(&bus_instance.tx[(bus_instance.tx_head+1)%BUS_TX_QUEUE_SIZE],1,0);
    check_status(&bus_instance.tx[(bus_instance.tx_head+2)%BUS_TX_QUEUE_SIZE],0,0);

    start(1); prime();
    while(bus_tx_available())
        assert(bus_add_tx_message(BUS_ADDR,0,0,BUS_CMD_PING,1,&type)==WMV_OK);
    sequence=toggle(WMV_ACK_REQUEST); toggle_ack(sequence,0);
    assert(sequence && (main_status.amp_flags&(1u<<AMP_STATUS_OPR_STBY)));
    assert(bus_instance.tx_count==BUS_TX_QUEUE_SIZE);
    drain(); /* The first free slot gets a normal report without a stale tag. */
    assert(bus_instance.tx_count==1);
    check_status(&bus_instance.tx[bus_instance.tx_head],1,0);
    controller_poll(1,1); assert(bus_instance.tx_count==2);
    check_status(&bus_instance.tx[(bus_instance.tx_head+1)%BUS_TX_QUEUE_SIZE],0,0);

    start(1); prime();
    assert(!toggle(0) && bus_tx_idle()); /* Unnumbered request. */
    controller_poll(1,1); assert(bus_instance.tx_count==1);
    check_status(&bus_instance.tx[bus_instance.tx_head],1,0);
}
static void check_cancellation(void)
{
    uint8_t frame[WMV_FRAME_MAX];
    start(1);
    button(1); button(0);             /* ON behind status and OPEN. */
    drain(); assert(!presses && releases==1 && broadcasts==1);
    button(1); drain(); assert(presses==1);
    button(0); drain(); assert(releases==2);

    start(1); button(1);
    assert(wmv_cancel_tx_head(&bus_instance)); /* Leave ON to open the peer. */
    assert(bus_instance.tx[bus_instance.tx_head].cmd==BUS_CMD_SET_PTT_STATUS);
    bus_instance.slot_active=1;
    {
        uint8_t n=bus_next_tx(frame);
        assert(n && frame[5]==WMV_SEQUENCE_OPEN);
        receive(&panel,frame,n); wmv_tx_complete(&bus_instance);
        button(0);                  /* OPEN has not yet been acknowledged. */
    }
    drain(); assert(!presses && releases==1);

    start(1); prime();
    button(1);
    bus_instance.slot_active=1;
    assert(bus_next_tx(frame) && frame[5]==BUS_CMD_SET_PTT_STATUS && frame[8]==1);
    wmv_tx_complete(&bus_instance);   /* Drop the entire first ON. */
    while(!bus_instance.retry_due) wmv_tick(&bus_instance);
    PINA|=1u;                        /* Release before the next debounce poll. */
    bus_instance.slot_active=1;
    assert(!bus_next_tx(frame) && !bus_instance.tx_count);
    button(0); drain(); assert(!presses && releases==1);

    start(1); prime();
    button(1); bus_instance.slot_active=1;
    {
        uint8_t n=bus_next_tx(frame);
        assert(n && frame[5]==BUS_CMD_SET_PTT_STATUS);
        button(0);                    /* UART already owns the active frame. */
        receive(&panel,frame,n); wmv_tx_complete(&bus_instance);
    }
    drain(); assert(presses==1 && releases==1);

    start(1); button(1); button(0);
    bus_instance.slot_active=bus_instance.retry_due=1;
    bus_instance.attempts=8;          /* Status expires in the transmit slot. */
    assert(!bus_next_tx(frame) && bus_instance.stats.exhausted==1);
    drain(); assert(!presses && releases==1);
}
static void check_smaller_bus(void)
{
    /* The parent at 20 loses its slot, but the amplifier at 13 still has one. */
    start(20); sync_slots(16);
    assert(bus_allowed_to_send());
    controller_poll(1,1);
    assert(bus_instance.tx_count==1 && !bus_instance.tx[bus_instance.tx_head].to_addr);
    assert(wmv_init(&panel,1,0,0)); sync_slots(16); drain();
    controller_poll(BUS_DEVICE_STATUS_MESSAGE_INTERVAL,1); drain();
    assert(broadcasts==2);

    start(20); prime(); button(1); drain(); assert(presses==1);
    sync_slots(16); button(0);
    assert(wmv_init(&panel,1,0,0)); sync_slots(16);
    controller_poll(BUS_DEVICE_STATUS_MESSAGE_INTERVAL,1); drain();
    assert(broadcasts==2 && !releases);
    assert(wmv_init(&panel,20,0,0)); sync_slots(25);
    controller_poll(BUS_DEVICE_STATUS_MESSAGE_INTERVAL,1); drain();
    assert(presses==1 && releases==1);
}
int main(void)
{
    check_cancellation(); check_smaller_bus(); check_toggle(); check_toggle_reporting();
    puts("FinnPA WMV2 queued PTT, retries, SYNC shrink and toggle confirmations passed");
    return 0;
}
