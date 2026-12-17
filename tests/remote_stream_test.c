#include "front_panel/remote_stream.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    remote_stream s={0};
    unsigned len,byte,i;
    uint32_t now=0;
    for(len=0;len<=REMOTE_PAYLOAD_MAX;++len) for(byte=0;byte<256;++byte) {
        assert(!remote_stream_byte(&s,0xfe,now++)); assert(!remote_stream_byte(&s,0xfe,now++));
        assert(!remote_stream_byte(&s,0x12,now++)); assert(!remote_stream_byte(&s,(uint8_t)len,now++));
        for(i=0;i<len;++i) assert(!remote_stream_byte(&s,(uint8_t)byte,now++));
        assert(remote_stream_byte(&s,0xfd,now++));
        assert(s.command==0x12 && s.length==len);
        for(i=0;i<len;++i) assert(s.data[i]==byte);
    }
    remote_stream_byte(&s,0xfe,now++); remote_stream_byte(&s,0xfe,now++);
    remote_stream_byte(&s,0x12,now++); remote_stream_byte(&s,255,now++);
    for(i=0;i<255;++i) assert(!remote_stream_byte(&s,0xfe,now++));
    assert(!remote_stream_byte(&s,0xfd,now++) && !s.phase);
    remote_stream_byte(&s,0xfe,now++); remote_stream_byte(&s,0xfe,now++);
    remote_stream_byte(&s,0x12,now++); remote_stream_byte(&s,1,now++);
    now+=1001; assert(!remote_stream_byte(&s,0xfd,now)); assert(!s.phase);
    puts("Remote TCP: split/coalesced framing, all payload bytes, zero length, oversize and timeout passed");
    return 0;
}
