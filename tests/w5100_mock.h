/* Shared W5100 register/ring simulator; no sockets or hardware are opened. */
#ifndef TEST_W5100_MOCK_H
#define TEST_W5100_MOCK_H
static uint8_t chip[0x8000],healthy=1,hold[2],stuck[2],last[2][2050];
static uint16_t sent_pointer[2],rx_write[2],rx_read[2],last_size[2];
static unsigned io_count,payload_io,resets,sent[2],received[2],packet_counts[2][256];
static uint16_t word(uint16_t a) { return (uint16_t)chip[a]*256u+chip[a+1]; }
static void put(uint16_t a,uint16_t v) { chip[a]=v>>8; chip[a+1]=(uint8_t)v; }
static uint8_t read_reg(uint16_t a)
{ assert(a<sizeof chip); ++io_count; if(a>=0x4000) ++payload_io; return chip[a]; }
static void write_reg(uint16_t a,uint8_t v)
{
    uint8_t socket; uint16_t base,i,end;
    assert(a<sizeof chip); ++io_count; if(a>=0x4000) ++payload_io;
    if(a==0 && v==0x80) {
        ++resets; memset(chip+0x400,0,0x200);
        memset(sent_pointer,0,sizeof sent_pointer); memset(rx_read,0,sizeof rx_read); memset(rx_write,0,sizeof rx_write);
        put(0x420,2048); put(0x520,2048); return;
    }
    if(a<0x400 || a>=0x600) { chip[a]=v; return; }
    socket=(a-0x400)/0x100u; base=0x400+socket*0x100u;
    if(a==base+2) { chip[a]&=(uint8_t)~v; return; }
    chip[a]=v;
    if(a!=base+1 || stuck[socket]) return;
    chip[a]=0;
    if(v==1) chip[base+3]=0x13;
    else if(v==2) chip[base+3]=0x14;
    else if(v==0x10) {
        chip[base+3]=0; put(base+0x24,0); put(base+0x26,0); put(base+0x28,0);
        sent_pointer[socket]=rx_write[socket]=rx_read[socket]=0;
    } else if(v==0x40) {
        rx_read[socket]=word(base+0x28); put(base+0x26,rx_write[socket]-rx_read[socket]);
    } else if(v==0x20) {
        end=word(base+0x24); last_size[socket]=end-sent_pointer[socket]; assert(last_size[socket]<=2048);
        for(i=0;i<last_size[socket];++i) last[socket][i]=chip[0x4000+socket*2048u+((sent_pointer[socket]+i)&0x7ff)];
        sent_pointer[socket]=end; ++sent[socket];
        assert(last_size[socket]>=6 && last[socket][0]==0xfe && last[socket][1]==0xfe && last[socket][last_size[socket]-1]==0xfd);
        ++packet_counts[socket][last[socket][2]];
        if(!hold[socket]) chip[base+2]|=0x10;
    }
}
static uint8_t ok(void) { return healthy; }
static void reset_io(void) { healthy=1; }
#endif
