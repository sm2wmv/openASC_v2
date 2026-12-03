#include "front_panel/remote_stream.h"
#include "serial_link.h"
#include "wmv_bus/protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"frame recovery line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static void tcp(void)
{
    static const uint8_t nested[]={0xfe,0xfe,0x12,1,0xfd,0xfd};
    unsigned length,offset,i;
    uint32_t now=0;
    for(length=REMOTE_PAYLOAD_MAX+1;length<256;++length) for(offset=0;offset+sizeof nested<=length;++offset) {
        struct { uint32_t before; remote_stream stream; uint32_t after; } guard={0};
        remote_stream *s=&guard.stream;
        guard.before=0x12345678; guard.after=0x87654321;
        CHECK(!remote_stream_byte(s,0xfe,now++)); CHECK(!remote_stream_byte(s,0xfe,now++));
        CHECK(!remote_stream_byte(s,0x10,now++)); CHECK(!remote_stream_byte(s,(uint8_t)length,now++));
        for(i=0;i<length;++i) {
            uint8_t b=i>=offset && i-offset<sizeof nested ? nested[i-offset] : 0;
            CHECK(!remote_stream_byte(s,b,now++));
        }
        CHECK(!remote_stream_byte(s,0xfd,now++));
        CHECK(guard.before==0x12345678 && guard.after==0x87654321);
        for(i=0;i<sizeof nested;++i) CHECK(remote_stream_byte(s,nested[i],now++)==(i==sizeof nested-1));
        CHECK(s->command==0x12 && s->length==1 && s->data[0]==0xfd);
    }
    puts("TCP oversized frames: every length/embedded-frame offset rejected; next valid frame recovered");
}
static void serial(void)
{
    sl_message tx[2],rx[2],m;
    serial_link s;
    static const uint8_t nested[]={0xfe,0xfe,0x18,0x16,1,1,0xfd};
    unsigned length,offset,i;
    /* A lone FE must expire too; otherwise it consumes the next valid preamble. */
    sl_init(&s,tx,2,rx,2,15,100,6); sl_rx_byte(&s,0xfe);
    for(i=0;i<10;++i) sl_tick(&s);
    for(i=0;i<sizeof nested;++i) sl_rx_byte(&s,nested[i]);
    CHECK(sl_receive(&s,&m) && m.cmd==0x16);
    for(length=16;length<256;++length) for(offset=0;offset+sizeof nested<=length;++offset) {
        sl_init(&s,tx,2,rx,2,15,100,6);
        sl_rx_byte(&s,0xfe); sl_rx_byte(&s,0xfe); sl_rx_byte(&s,0); sl_rx_byte(&s,0x10); sl_rx_byte(&s,(uint8_t)length);
        for(i=0;i<length;++i) sl_rx_byte(&s,i>=offset && i-offset<sizeof nested ? nested[i-offset] : 0);
        sl_rx_byte(&s,0xfd); CHECK(!s.rx_count && !s.reply_count);
        for(i=0;i<sizeof nested;++i) sl_rx_byte(&s,nested[i]);
        CHECK(sl_receive(&s,&m) && m.cmd==0x16 && m.length==1 && m.data[0]==1 && s.reply_count==1);
    }
    sl_init(&s,tx,2,rx,2,15,100,6);
    sl_rx_byte(&s,0xfe); sl_rx_byte(&s,0xfe); sl_rx_byte(&s,0); sl_rx_byte(&s,0x10); sl_rx_byte(&s,255);
    for(i=0;i<10;++i) sl_tick(&s);
    for(i=0;i<sizeof nested;++i) sl_rx_byte(&s,nested[i]);
    CHECK(sl_receive(&s,&m));
    puts("Serial recovery: stray preamble timeout and every oversized length/embedded-frame offset passed");
}
static void wmv(void)
{
    static const uint8_t sync[]={0xfe,0xfe,1,0,28,0,1,1,25,0xfd};
    wmv_bus b;
    wmv_message m={3,2,0,1,0x16,1,{1}},received;
    uint8_t frame[WMV_FRAME_MAX];
    unsigned length,offset,i,kind,n=wmv_encode(&m,frame);
    for(kind=0;kind<2;++kind) for(length=WMV_PAYLOAD_MAX+1;length<256;++length)
        for(offset=0;offset+n<=length;++offset) {
            const uint8_t *nested=kind ? sync : frame;
            uint8_t header[]={0xfe,0xfe,3,2,0,0,0x10,(uint8_t)length};
            CHECK(wmv_init(&b,2,0,0));
            for(i=0;i<sizeof sync;++i) wmv_rx_byte(&b,sync[i]);
            b.phase=17;
            for(i=0;i<sizeof header;++i) CHECK(!wmv_rx_byte(&b,header[i]));
            for(i=0;i<length;++i) CHECK(!wmv_rx_byte(&b,i>=offset && i-offset<n ? nested[i-offset] : 0));
            CHECK(!wmv_rx_byte(&b,0xfd));
            CHECK(!b.rx_count && !b.reply_count && b.phase==17 && b.stats.malformed==1);
            for(i=0;i<n;++i) wmv_rx_byte(&b,frame[i]);
            CHECK(wmv_receive(&b,&received) && received.cmd==0x16 && b.reply_count==1);
        }
    puts("WMV oversized frames: embedded commands/SYNC rejected at every length/offset; normal commands/ACKs recovered");
}
int main(int argc,char **argv)
{
    if(argc==1 || !strcmp(argv[1],"tcp")) tcp();
    if(argc==1 || !strcmp(argv[1],"serial")) serial();
    if(argc==1 || !strcmp(argv[1],"wmv")) wmv();
    return 0;
}
