#include "front_panel/net_engine.h"
#include "remote_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t chip[0x8000], last_frame[2050], healthy_flag=1, hold_ack, stuck_command;
static uint16_t sent_pointer, rx_write, rx_read;
static unsigned io_count, sent, last_size, received;
static uint8_t bad_readback;
static uint8_t read_reg(uint16_t address) {
    ++io_count; assert(address<sizeof chip);
    if(address==0x1b && bad_readback) {
        if(bad_readback==1) return 0;
        if(bad_readback==2) return 255;
        healthy_flag=0; /* A transfer can fail while reading the probe itself. */
    }
    return chip[address];
}
static uint16_t word(uint16_t address) { return (uint16_t)((uint16_t)chip[address]*256u+chip[address+1u]); }
static void set_word(uint16_t address,uint16_t value) { chip[address]=value>>8; chip[address+1u]=(uint8_t)value; }
static void write_reg(uint16_t address,uint8_t value)
{
    unsigned i;
    ++io_count; assert(address<sizeof chip);
    if(address==0x402) { chip[address]&=(uint8_t)~value; return; }
    chip[address]=value;
    if(address==0 && value==0x80) { chip[0]=0; chip[0x403]=0; chip[0x401]=0; }
    if(address!=0x401 || stuck_command) return;
    chip[address]=0;
    if(value==1) chip[0x403]=0x13;
    else if(value==2) chip[0x403]=0x14;
    else if(value==0x10) chip[0x403]=0;
    else if(value==0x40) { rx_read=word(0x428); set_word(0x426,(uint16_t)(rx_write-rx_read)); }
    else if(value==0x20) {
        uint16_t end=word(0x424);
        last_size=(uint16_t)(end-sent_pointer); assert(last_size<=2048);
        for(i=0;i<last_size;++i) last_frame[i]=chip[0x4000+((sent_pointer+i)&0x7ff)];
        sent_pointer=end; ++sent;
        if(!hold_ack) chip[0x402]|=0x10;
    }
}
static uint8_t ok(void) { return healthy_flag; }
static void reset_io(void) { healthy_flag=1; }
static void receive(uint8_t socket,uint8_t cmd,uint8_t length,const uint8_t *data)
{ assert(socket==0 && cmd==0x12 && length==1 && data[0]==0xfd); ++received; }
static uint8_t poll(net_engine *n,uint32_t now)
{
    uint8_t event=0,i;
    for(i=0;i<NET_SOCKET_COUNT;++i) { io_count=0; event|=net_poll(n,now); assert(io_count<=NET_POLL_BYTES+40); }
    return event;
}
static void feed(const uint8_t *data,unsigned length)
{
    unsigned i;
    for(i=0;i<length;++i) chip[0x6000+(rx_write++&0x7ff)]=data[i];
    set_word(0x426,(uint16_t)(rx_write-rx_read));
}
int main(void)
{
    net_engine n;
    net_config config={{0,1,2,3,4,5},{192,168,1,2},{255,255,255,0},{192,168,1,1},4475};
    net_port port={read_reg,write_reg,ok,reset_io,receive};
    uint8_t display[1024], request[]={0xfe,0xfe,0x12,1,0xfd,0xfd};
    uint32_t now=0;
    unsigned i,before;
    for(bad_readback=1;bad_readback<=3;++bad_readback) {
        net_init(&n,&port,&config,0); assert(!n.detected);
        poll(&n,249); assert(!n.detected);
        poll(&n,250); assert(!n.detected && !n.sockets[0].connected && n.sockets[0].timeouts==1);
    }
    bad_readback=0;
    memset(display,0xa5,sizeof display); set_word(0x420,2048);
    net_init(&n,&port,&config,now);
    poll(&n,249); assert(chip[0x403]==0 && !n.detected);
    poll(&n,250); poll(&n,251); assert(chip[0x403]==0x14 && word(0x404)==4475 && n.detected && !n.sockets[0].connected);
    chip[0x403]=0x17; assert(poll(&n,252)&NET_EVENT_CONNECTED);
    for(i=0;i<sizeof request;++i) { feed(request+i,1); poll(&n,253+i); }
    assert(received==1);
    feed(request,sizeof request); feed(request,sizeof request); poll(&n,260); assert(received==2); poll(&n,260); assert(received==3);
    assert(net_send(&n,0,REMOTE_COMMAND_STATUS,1,(uint8_t[]){3}));
    assert(net_send(&n,0,REMOTE_COMMAND_STATUS,1,(uint8_t[]){4})); assert(n.sockets[0].count==1);
    poll(&n,261); assert(sent==1 && last_size==7 && last_frame[5]==4);
    poll(&n,262); assert(!n.sockets[0].count);
    net_display(&n,display,sizeof display);
    before=sent; set_word(0x420,0);
    for(now=300;now<1000;++now) poll(&n,now);
    assert(sent==before);
    set_word(0x420,2048); poll(&n,1000); assert(n.sockets[0].copying);
    memset(display,0x5a,sizeof display); net_display(&n,display,sizeof display);
    for(now=1001;now<1200 && sent==before;++now) poll(&n,now);
    assert(sent==before+1 && n.sockets[0].cancelled_frames==1 && last_size==1030);
    assert(last_frame[0]==0xfe && last_frame[1]==0xfe && last_frame[2]==REMOTE_COMMAND_DISPLAY_DATA);
    assert(last_frame[3]==4 && last_frame[4]==0 && last_frame[1029]==0xfd);
    for(i=5;i<1029;++i) assert(last_frame[i]==0x5a);
    poll(&n,now++); assert(n.sockets[0].displays_sent==1);
    before=sent; for(i=0;i<100;++i) poll(&n,now++); assert(sent==before);
    /* Local mode cancels an uncommitted LCD copy but keeps both directions of
     * control/status traffic running on the same connection. */
    net_display(&n,display,sizeof display); poll(&n,now++); assert(n.sockets[0].copying && sent==before);
    net_hide_display(&n); assert(!n.sockets[0].copying && !n.sockets[0].display && n.sockets[0].connected);
    for(i=0;i<100;++i) poll(&n,now++);
    assert(sent==before && n.sockets[0].displays_sent==1);
    feed(request,sizeof request); assert(net_send(&n,0,REMOTE_COMMAND_STATUS,1,(uint8_t[]){5}));
    for(i=0;i<20;++i) poll(&n,now++);
    assert(received==4 && sent==before+1 && n.sockets[0].connected && n.sockets[0].displays_sent==1);
    assert(last_size==7 && last_frame[2]==REMOTE_COMMAND_STATUS && last_frame[5]==5);
    memset(display,0x33,sizeof display); net_display(&n,display,sizeof display);
    for(i=0;i<20;++i) poll(&n,now++);
    assert(sent==before+2 && n.sockets[0].displays_sent==2 && last_frame[2]==REMOTE_COMMAND_DISPLAY_DATA);
    for(i=5;i<1029;++i) assert(last_frame[i]==0x33);
    hold_ack=1; assert(net_send(&n,0,0x55,0,0)); poll(&n,now++);
    assert(n.sockets[0].sending); assert(poll(&n,now+5001)&NET_EVENT_DISCONNECTED);
    assert(n.sockets[0].timeouts==1 && !n.sockets[0].connected && n.detected); /* Presence survives a lost TCP connection. */
    poll(&n,now+6001); poll(&n,now+6251); poll(&n,now+6252);
    chip[0x403]=0x17; assert(poll(&n,now+6253)&NET_EVENT_CONNECTED);
    for(i=0;i<NET_QUEUE_CAPACITY;++i) assert(net_send(&n,0,0x55,0,0));
    assert(!net_send(&n,0,0x55,0,0) && n.sockets[0].overflows==1);
    assert(poll(&n,now+6254)&NET_EVENT_DISCONNECTED);
    stuck_command=1; poll(&n,now+6255); poll(&n,now+7256); assert(n.sockets[0].timeouts==2);
    assert(n.detected);
    net_init(&n,&port,&config,now+8000); assert(!n.detected); /* A fresh startup probes again. */
    puts("Ethernet engine: bounded SPI work, slow peer, SEND completion, reconnect, stream RX and untorn/throttled display passed");
    return 0;
}
