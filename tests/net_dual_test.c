/* Two clients on one W5100, with a single bounded foreground service slice. */
#include "front_panel/net_engine.h"
#include "remote_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "w5100_mock.h"
static void receive(uint8_t socket,uint8_t cmd,uint8_t length,const uint8_t *data)
{ assert(socket<2 && cmd==0x12 && length==1 && data[0]==0xfd); ++received[socket]; }
static uint8_t poll(net_engine *n,uint32_t now)
{
    uint8_t events; unsigned commands=received[0]+received[1];
    io_count=payload_io=0; events=net_poll(n,now);
    assert(io_count<=NET_POLL_BYTES+40 && payload_io<=NET_POLL_BYTES);
    assert(received[0]+received[1]-commands<=1); return events;
}
static void feed(uint8_t socket,const uint8_t *data,uint16_t length)
{
    uint16_t i;
    assert(rx_write[socket]-rx_read[socket]+length<=2048);
    for(i=0;i<length;++i) chip[0x6000+socket*2048u+(rx_write[socket]++&0x7ff)]=data[i];
    put(0x426+socket*0x100u,rx_write[socket]-rx_read[socket]);
}
int main(void)
{
    net_engine n;
    net_config config={{0,1,2,3,4,5},{192,168,1,2},{255,255,255,0},{192,168,1,1},64335};
    net_port port={read_reg,write_reg,ok,reset_io,receive};
    uint8_t display[1024],request[]={0xfe,0xfe,0x12,1,0xfd,0xfd},events=0;
    uint32_t now=0; unsigned i,before,reset_count;
    assert(net_control_port(64335)==64336 && net_control_port(65535)==65534);
    memset(display,0xa5,sizeof display); net_init(&n,&port,&config,now);
    for(now=0;now<260;++now) poll(&n,now);
    assert(chip[0x403]==0x14 && chip[0x503]==0x14 && word(0x404)==64335 && word(0x504)==64336);
    chip[0x403]=chip[0x503]=0x17;
    for(i=0;i<4;++i) events|=poll(&n,now++);
    assert(events==(NET_EVENT_CONNECTED|(NET_EVENT_CONNECTED<<2)) && n.sockets[0].connected && n.sockets[1].connected);
    feed(0,request,3); for(i=0;i<4;++i) poll(&n,now++);
    feed(1,request,sizeof request); for(i=0;i<4;++i) poll(&n,now++);
    assert(!received[0] && received[1]==1); /* Parsers cannot splice clients. */
    feed(0,request+3,3); for(i=0;i<4;++i) poll(&n,now++);
    assert(received[0]==1);

    assert(!net_send(&n,1,REMOTE_COMMAND_DISPLAY_DATA,0,0));
    net_display(&n,display,sizeof display);
    assert(net_send(&n,1,REMOTE_COMMAND_STATUS,1,(uint8_t[]){7}));
    for(i=0;i<100;++i) poll(&n,now++);
    assert(last_size[0]==1030 && last[0][2]==REMOTE_COMMAND_DISPLAY_DATA);
    assert(last_size[1]==7 && last[1][2]==REMOTE_COMMAND_STATUS && last[1][5]==7 && !n.sockets[1].display);
    for(i=5;i<1029;++i) assert(last[0][i]==0xa5);

    /* A flooded control client cannot starve the primary's state delivery. */
    for(i=0;i<20;++i) feed(1,request,sizeof request);
    before=sent[0]; assert(net_send(&n,0,REMOTE_COMMAND_STATUS,1,(uint8_t[]){8}));
    for(i=0;i<4;++i) poll(&n,now++);
    assert(sent[0]>before);
    for(i=0;i<50;++i) poll(&n,now++);
    assert(received[1]==21);
    reset_count=resets;

    hold[1]=1; assert(net_send(&n,1,0x55,0,0));
    for(i=0;i<4;++i) poll(&n,now++);
    assert(n.sockets[1].sending);
    now+=5001; events=0; for(i=0;i<4;++i) events|=poll(&n,now++);
    assert(events==(NET_EVENT_DISCONNECTED<<2) && n.sockets[0].connected && !n.sockets[1].connected && resets==reset_count);
    before=received[0]; feed(0,request,sizeof request);
    for(i=0;i<4;++i) poll(&n,now++);
    assert(received[0]==before+1);
    for(i=0;i<1010;++i) poll(&n,now++);
    assert(chip[0x503]==0x14 && n.sockets[0].connected);
    hold[1]=0; chip[0x503]=0x17; for(i=0;i<4;++i) poll(&n,now++);
    assert(n.sockets[1].connected && !n.sockets[1].count && !n.sockets[1].sending && resets==reset_count);

    /* A peer that stops reading can fill its hardware TX buffer before SEND.
     * It must time out independently, just like a SEND without an ACK. */
    put(0x520,0); assert(net_send(&n,1,0x55,0,0));
    for(i=0;i<100;++i) poll(&n,now++);
    assert(n.sockets[1].connected && !n.sockets[1].sending);
    before=received[0]; feed(0,request,sizeof request);
    for(i=0;i<4;++i) poll(&n,now++);
    assert(received[0]==before+1);
    now+=5001; events=0; for(i=0;i<4;++i) events|=poll(&n,now++);
    assert(events==(NET_EVENT_DISCONNECTED<<2) && n.sockets[0].connected && resets==reset_count);
    put(0x520,2048); for(i=0;i<1010;++i) poll(&n,now++);
    chip[0x503]=0x17; for(i=0;i<4;++i) poll(&n,now++);
    assert(n.sockets[1].connected && !n.sockets[1].count);

    /* Primary connection failure must leave the new service usable too. */
    chip[0x403]=0x1c; events=0; for(i=0;i<4;++i) events|=poll(&n,now++);
    assert((events&NET_EVENT_DISCONNECTED) && n.sockets[1].connected && resets==reset_count);
    before=received[1]; feed(1,request,sizeof request); for(i=0;i<4;++i) poll(&n,now++);
    assert(received[1]==before+1);
    stuck[0]=1; chip[0x401]=1;
    for(i=0;i<2010;++i) poll(&n,now++);
    assert(n.sockets[1].connected && resets==reset_count);
    healthy=0; events=poll(&n,now++);
    assert(events&(NET_EVENT_DISCONNECTED<<2));
    assert(!n.sockets[0].connected && !n.sockets[1].connected);
    now+=1001; poll(&n,now++);
    assert(resets==reset_count+1); /* Only a shared SPI fault resets both. */
    puts("Dual Ethernet: independent streams/queues/ports/recovery, shared SPI and command budget, no secondary LCD, flood fairness and shared-hardware fault passed");
    return 0;
}
