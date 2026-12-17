/* SPDX-License-Identifier: GPL-3.0-or-later
 * Three independent boxes, two sharing the same driver. Their captures are
 * taken in turn using the real panel route worker and the register mock.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "front_panel/main.h"
#include "front_panel/output_routes.h"
#include "front_panel/rotator_commands.h"
#include "driver_unit_v2/main.h"
#include "wmv_bus/bus_commands.h"
#include "interlock.h"
#include "bootloader/protocol.h"

enum { DRIVER=12, BOXES=3 };
static const uint8_t addresses[BOXES]={4,6,9};
static const maintenance_id id={UINT32_C(0xfedf8123),4,DRIVER};
static panel_hold panels[BOXES];
static ptt_engine ptt[BOXES];
static struct_ptt config;
static uint8_t current,queue_busy;
static uint32_t now;
uint8_t PORTA,PORTB,PORTC,PORTD,PORTF,PORTG;

static uint32_t pins(void)
{
    return (PORTB>>4) | ((uint32_t)((PORTG>>3)&3u)<<4) |
        ((uint32_t)(PORTD>>4)<<6) | ((uint32_t)PORTC<<10) |
        ((uint32_t)((PORTG>>2)&1u)<<18) | ((uint32_t)(PORTA>>7)<<19);
}

uint8_t panel_held_driver(void) { return panels[current].id.target; }
uint32_t event_queue_time(void) { return now; }
uint8_t main_get_ptt_interlock_input(void) { return current+1u; }
uint8_t radio_get_ptt_status(void) { return ptt[current].outputs; }
uint8_t sequencer_inputs_held(void) { return ptt[current].held; }
void main_update_critical_list(void) {}
void error_handler_set(uint8_t type,uint8_t active,unsigned int data)
{ (void)type; (void)active; (void)data; assert(0); }
uint8_t bus_get_address(void) { return addresses[current]; }
uint8_t bus_allowed_to_send(void) { return 1; }
uint8_t bus_tx_idle(void) { return !queue_busy; }
uint8_t bus_get_failure(wmv_failure *f) { (void)f; return 0; }
uint8_t bus_tx_available(void) { return 1; }
uint8_t bus_check_critical_cmd_state(void) { return 0; }
uint8_t internal_comm_is_tx_queue_full(void) { return 0; }
uint8_t internal_comm_check_critical_cmd_state(void) { return 0; }
uint8_t internal_comm_add_tx_message(uint8_t cmd,uint8_t n,char *data)
{ (void)cmd; (void)n; (void)data; return 1; }

static BUS_MESSAGE wire(BUS_MESSAGE m,uint8_t recipient)
{
    uint8_t frame[WMV_FRAME_MAX],i,n;
    wmv_bus receiver;
    if(recipient==m.from_addr) return m; /* Gateway's local participant. */
    assert(wmv_init(&receiver,recipient,0,0));
    n=wmv_encode(&m,frame); assert(n);
    for(i=0;i<n;++i) wmv_rx_byte(&receiver,frame[i]);
    assert(wmv_receive(&receiver,&m));
    return m;
}

static void deliver(BUS_MESSAGE m)
{
    m=wire(m,DRIVER);
    assert(driver_message_ready(&m));
    bus_parse_message(&m);
}

bus_result bus_add_tx_message(uint8_t from,uint8_t to,uint8_t flags,uint8_t cmd,uint8_t n,const uint8_t *data)
{
    BUS_MESSAGE m={from,to,0,flags,cmd,n,{0}};
    assert(!panel_held_driver() || cmd==BUS_CMD_ROTATOR_STOP);
    if(n) memcpy(m.data,data,n);
    if(to==DRIVER) deliver(m);
    return WMV_OK;
}

static void ping(void)
{
    BUS_MESSAGE m={addresses[current],0,0,0,BUS_CMD_PING,5,{DEVICE_ID_MAINBOX,current+1u,1,1,0}};
    deliver(m);
}

static void setup_routes(void)
{
    unsigned limit=200;
    output_routes_startup(now);
    ping();
    if(current==0) {
        assert(output_route_set(ROUTE_TX_COMB,(uint8_t[]){20,255,DRIVER},3));
        assert(output_route_set(ROUTE_RX_COMB,(uint8_t[]){19,255,DRIVER},3));
        assert(output_route_set(ROUTE_BAND,(uint8_t[]){2,255,0,3,255,DRIVER,4,255,DRIVER},9));
    } else if(current==1) {
        assert(output_route_set(ROUTE_ANT,(uint8_t[]){1,255,DRIVER},3));
        assert(output_route_set(ROUTE_RX_ANT,(uint8_t[]){11,255,DRIVER},3));
        assert(output_route_set(ROUTE_RX_BAND,(uint8_t[]){9,255,DRIVER},3));
        assert(output_route_set(ROUTE_SUBMENU4,(uint8_t[]){5,255,DRIVER},3));
    } else assert(output_route_set(ROUTE_ANT,(uint8_t[]){6,255,8},3));
    while(output_routes_busy() && --limit) { ++now; output_routes_poll(); }
    assert(limit);
}

static void confirm(maintenance *s)
{
    BUS_MESSAGE reply;
    assert(panel_confirm(&panels[current],&ptt[current],&reply));
    reply=wire(reply,id.gateway);
    assert(maintenance_confirm(s,&reply));
    assert(maintenance_confirm(s,&reply)); /* Duplicates cannot fill another slot. */
}

enum { SUCCESS, WRONG_CONTACT, WRONG_TX_BANK, PTT_DURING_RESTORE, NO_REPLAY };
static void run(unsigned fault)
{
    maintenance s={0};
    wmv_bus tower;
    board_hold tower_state={0};
    maintenance_id stale=id;
    BUS_MESSAGE hold,restore,release,m;
    driver_status_struct before;
    uint32_t active;
    unsigned i;
    ++stale.session;
    memset(panels,0,sizeof panels);
    memset(ptt,0,sizeof ptt);
    driver_control_init();
    assert(maintenance_start(&s,id,addresses,BOXES));
    assert(maintenance_add_board(&s,15) && !maintenance_add_board(&s,15));
    assert(wmv_init(&tower,15,0,0));
    tower.synchronized=1; tower.device_count=DEF_NR_DEVICES;
    assert(maintenance_command(&s,&hold) && hold.cmd==HOLD_ALL);
    assert(board_command(&tower_state,&tower,id.gateway,&hold));
    for(current=0;current<BOXES;++current) {
        panel_hold *p=&panels[current];
        ptt_engine *e=&ptt[current];
        setup_routes();
        m=wire(hold,addresses[current]);
        m.data[3]^=1;
        assert(!panel_command(p,id.gateway,&m));
        if(current==2) {
            /* The unrelated box missed the first broadcast. */
            assert(!maintenance_admit(&s));
            ptt_engine_input(e,PTT_ACTIVE_FOOTSWITCH,1);
            panel_ptt(p,e,&config,1,now);
            assert(e->outputs);
        }
        m=wire(hold,addresses[current]);
        assert(panel_command(p,id.gateway,&m));
        panel_ptt(p,e,&config,1,now);
        assert(output_routes_critical_busy() && !output_route_set(ROUTE_ANT,NULL,0));
        assert(!rotator_command(15,0,BUS_CMD_ROTATOR_SET_ANGLE,170));
        assert(!rotator_command(15,0,BUS_CMD_ROTATOR_ROTATE_CCW,0));
        assert(rotator_command(15,0,BUS_CMD_ROTATOR_STOP,0));
        if(current==2) {
            assert(!panel_confirm(p,e,&m));
            ptt_engine_input(e,PTT_ACTIVE_FOOTSWITCH,0);
            now+=100;
            panel_ptt(p,e,&config,1,now);
            assert(!e->outputs);
        }
        queue_busy=1;
        assert(!panel_confirm(p,e,&m));
        queue_busy=0;
        confirm(&s);
        assert((p->size!=0)==(current!=2));
    }
    assert(!board_confirm(&tower_state,&tower,0,&m)); /* Brake still released. */
    assert(!maintenance_admit(&s));
    assert(board_confirm(&tower_state,&tower,1,&m));
    assert(maintenance_confirm(&s,&m));
    driver_poll_ptt(1u<<6);
    assert(!maintenance_admit(&s));
    driver_poll_ptt(0);
    before=driver_status;
    active=pins();
    assert(active && (active&(1UL<<18)) && !(active&(1UL<<19)));
    activate_output(8,18,BUS_CMD_DRIVER_ACTIVATE_BAND_OUTPUT);
    assert(!maintenance_admit(&s)); /* Owner absent from the roster. */
    deactivate_output(8,18);
    assert(maintenance_admit(&s));
    assert(!maintenance_command(&s,&m) && !maintenance_cancel(&s));
    assert(maintenance_hold(&s,&m) && m.cmd==HOLD_ALL);
    for(i=0;i<BOXES;++i) {
        assert(panel_command(&panels[i],id.gateway,&m));
        assert(panels[i].captured);
        ptt_engine_input(&ptt[i],PTT_ACTIVE_REMOTE,1);
        panel_ptt(&panels[i],&ptt[i],&config,1,now+40000);
        assert(!ptt[i].outputs);
        ptt_engine_input(&ptt[i],PTT_ACTIVE_REMOTE,0);
    }
    driver_control_init();
    assert(!pins() && !maintenance_rebooted(&s,stale));
    assert(maintenance_rebooted(&s,id));
    assert(maintenance_command(&s,&restore) && restore.cmd==RESTORE);
    for(current=0;current<BOXES;++current) {
        panel_hold *p=&panels[current];
        ping();
        assert(panel_command(p,id.gateway,&restore));
        if(fault==NO_REPLAY && current==1) continue;
        for(i=0;i<p->size;i+=2+p->routes[i+1]) {
            if(fault==WRONG_CONTACT && p->routes[i]==BUS_CMD_DRIVER_ACTIVATE_BAND_OUTPUT) p->routes[i+2]=13;
            if(fault==WRONG_TX_BANK && p->routes[i]==BUS_CMD_DRIVER_ACTIVATE_TX_ANT_COMBO) p->routes[i+2]=17;
        }
        while(panel_replay_next(p,&m)) {
            assert(m.to_addr==DRIVER && m.from_addr==addresses[current]);
            m=wire(m,DRIVER);
            m.data[4]^=1;
            assert(!maintenance_restore_data(&s,&m));
            m.data[4]^=1;
            assert(maintenance_restore_data(&s,&m));
            assert(!pins()); /* Logical commands must not operate any live contact yet. */
            assert(panel_command(p,id.gateway,&restore));
        }
        confirm(&s);
    }
    if(fault==PTT_DURING_RESTORE) { driver_poll_ptt(1u<<6); driver_poll_ptt(0); }
    assert(!maintenance_verify(&s,now));
    assert(board_command(&tower_state,&tower,id.gateway,&restore));
    assert(board_confirm(&tower_state,&tower,1,&m) && maintenance_confirm(&s,&m));
    now=UINT32_MAX-50;
    if(fault!=SUCCESS) {
        assert(!maintenance_verify(&s,now) && !pins());
        assert(!maintenance_finish(&s,now+60000));
        for(i=0;i<BOXES;++i) assert(panels[i].id.session);
        return;
    }
    assert(maintenance_verify(&s,now) && pins()==active);
    assert(!memcmp(&before,&driver_status,sizeof before));
    assert(!maintenance_finish(&s,now+199));
    assert(maintenance_finish(&s,now+200));
    assert(maintenance_command(&s,&release) && release.cmd==RELEASE_ALL);
    assert(board_command(&tower_state,&tower,id.gateway,&release) && !tower.hold.session);
    for(i=0;i<BOXES;++i) {
        ptt_engine_input(&ptt[i],PTT_ACTIVE_FOOTSWITCH,1);
        panel_ptt(&panels[i],&ptt[i],&config,1,now+200);
        s.id=stale;
        assert(maintenance_command(&s,&m));
        assert(!panel_command(&panels[i],id.gateway,&m));
        s.id=id;
        assert(panel_command(&panels[i],id.gateway,&release));
        panel_ptt(&panels[i],&ptt[i],&config,1,now+201);
        assert(!ptt[i].outputs); /* A held input cannot key the radio at release. */
        ptt_engine_input(&ptt[i],PTT_ACTIVE_FOOTSWITCH,0);
        ptt_engine_input(&ptt[i],PTT_ACTIVE_FOOTSWITCH,1);
        panel_ptt(&panels[i],&ptt[i],&config,1,now+202);
        assert(ptt[i].outputs);
    }
    driver_poll_ptt(1u<<6);
    assert(pins()==((active&~(1UL<<18))|(1UL<<19)));
    driver_poll_ptt(0);
    assert(pins()==active);
}

static void check_command_freeze(void)
{
    uint8_t frame[WMV_FRAME_MAX],i,n;
    unsigned cmd;
    maintenance_id stale=id;
    wmv_bus source,tower;
    BUS_MESSAGE m={4,15,0,WMV_ACK_REQUEST,BUS_CMD_ROTATOR_SET_ANGLE,3,{0,0,90}},rx;
    assert(wmv_init(&source,4,0,0) && wmv_init(&tower,15,0,0));
    source.synchronized=tower.synchronized=1;
    source.device_count=tower.device_count=DEF_NR_DEVICES;
    /* A second queued command, an outstanding retry and a received command
     * must all disappear. Finish only bytes already going out on the UART. */
    assert(wmv_send(&source,&m)==WMV_OK && wmv_send(&source,&m)==WMV_OK);
    source.slot_active=1;
    n=wmv_next_tx(&source,frame); assert(n && source.waiting_ack);
    for(i=0;i<n;++i) wmv_rx_byte(&tower,frame[i]);
    assert(tower.rx_count && tower.reply_count);
    assert(wmv_hold_begin(&source,id) && wmv_hold_begin(&tower,id));
    assert(!source.tx_count && !source.waiting_ack && !tower.reply_count && !tower.rx_count);
    assert(!wmv_hold_end(&source,id));
    wmv_tx_complete(&source);
    /* Exercise every command value with a representative control payload.
     * Also verify that blocked packets never create an automatic ACK. */
    for(cmd=0;cmd<256;++cmd) {
        m.cmd=(uint8_t)cmd;
        if(cmd==WMV_ACK || cmd==WMV_NACK || cmd==WMV_SYNC) continue;
        assert(wmv_send(&source,&m)==WMV_BLOCKED);
        n=wmv_encode(&m,frame); assert(n);
        for(i=0;i<n;++i) wmv_rx_byte(&tower,frame[i]);
        assert(!wmv_receive(&tower,&rx) && !tower.reply_count);
    }
    m.flags=0; m.to_addr=0; m.cmd=BUS_CMD_ASCII_DATA;
    assert(wmv_send(&source,&m)==WMV_BLOCKED);
    m.cmd=BUS_CMD_PING; m.data[0]=DEVICE_ID_MAINBOX;
    assert(wmv_send(&source,&m)==WMV_OK);
    assert(wmv_cancel_tx_head(&source));
    m.to_addr=15; m.cmd=BUS_CMD_SET_PTT_STATUS; m.length=2; m.data[0]=0; m.data[1]=1;
    assert(wmv_send(&source,&m)==WMV_BLOCKED);
    m.data[1]=0;
    assert(wmv_send(&source,&m)==WMV_OK && wmv_cancel_tx_head(&source));
    m.cmd=BUS_CMD_ROTATOR_STOP; m.flags=WMV_ACK_REQUEST; m.length=1;
    assert(wmv_send(&source,&m)==WMV_OK);
    n=wmv_next_tx(&source,frame); assert(n); wmv_tx_complete(&source);
    for(i=0;i<n;++i) wmv_rx_byte(&tower,frame[i]);
    assert(wmv_receive(&tower,&rx) && rx.cmd==BUS_CMD_ROTATOR_STOP);
    tower.slot_active=1;
    n=wmv_next_tx(&tower,frame); assert(n && frame[6]==WMV_ACK);
    wmv_tx_complete(&tower);
    for(i=0;i<n;++i) wmv_rx_byte(&source,frame[i]);
    m.cmd=WMV_FRAGMENT; m.to_addr=id.target; m.length=15; m.flags=0;
    assert(wmv_send(&source,&m)==WMV_BLOCKED);
    fw_put(m.data,id.session);
    assert(wmv_send(&source,&m)==WMV_OK && wmv_cancel_tx_head(&source));
    ++stale.session;
    assert(!wmv_hold_end(&tower,stale) && !wmv_hold_begin(&tower,stale));
    assert(wmv_hold_end(&source,id) && wmv_hold_end(&tower,id));
    assert(!wmv_next_tx(&source,frame) && !wmv_receive(&tower,&rx));
    m.cmd=BUS_CMD_ROTATOR_SET_ANGLE; m.to_addr=15; m.length=3;
    source.tx_head=BUS_TX_QUEUE_SIZE-1;
    assert(wmv_send(&source,&m)==WMV_OK);
    m.cmd=BUS_CMD_ROTATOR_STOP; m.length=1;
    assert(wmv_send(&source,&m)==WMV_OK);
    assert(wmv_hold_begin(&source,id) && source.tx_count==1);
    assert(wmv_next_tx(&source,frame) && frame[6]==BUS_CMD_ROTATOR_STOP);
}

static void check_missing_box(void)
{
    BUS_MESSAGE hold,reply,cancel;
    maintenance s={0};
    current=0;
    assert(maintenance_start(&s,id,addresses,BOXES));
    assert(maintenance_hold(&s,&hold));
    assert(panel_command(&panels[0],id.gateway,&hold));
    assert(!maintenance_admit(&s));
    assert(maintenance_cancel(&s) && maintenance_command(&s,&cancel));
    assert(panel_command(&panels[0],id.gateway,&cancel) && !panels[0].id.session);
    assert(!maintenance_admit(&s));

    /* A third box powers up during transfer and hears a repeated hold. */
    memset(&s,0,sizeof s);
    assert(maintenance_start(&s,id,addresses,2));
    assert(maintenance_hold(&s,&hold));
    for(current=0;current<2;++current) {
        assert(panel_command(&panels[current],id.gateway,&hold));
        confirm(&s);
    }
    assert(maintenance_admit(&s) && maintenance_hold(&s,&hold));
    assert(panel_command(&panels[2],id.gateway,&hold));
    assert(panel_confirm(&panels[2],&ptt[2],&reply));
    assert(!maintenance_confirm(&s,&reply) && s.phase==FAILED);
    assert(!maintenance_command(&s,&reply) && !maintenance_cancel(&s));
}

int main(void)
{
    config.ptt_input=1u<<PTT_INPUT_FOOTSWITCH;
    config.footswitch.active=7;
    config.footswitch.radio_post_delay=5;
    check_command_freeze();
    check_missing_box();
    run(SUCCESS);
    run(WRONG_CONTACT);
    run(WRONG_TX_BANK);
    run(PTT_DURING_RESTORE);
    run(NO_REPLAY);
    puts("WMV maintenance: all-box PTT hold, owner replay, staged contacts and failure paths passed");
    return 0;
}
