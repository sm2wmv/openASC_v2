#include "front_panel/setup_stream.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    struct { unsigned guard1; setup_stream s; unsigned guard2; } box={123,{0},456};
    unsigned n,i,byte;
    uint32_t now=0;
    for(n=0;n<256;++n) for(byte=0;byte<256;++byte) {
        assert(!setup_stream_byte(&box.s,0xfe,now++)); assert(!setup_stream_byte(&box.s,0xfe,now++));
        assert(!setup_stream_byte(&box.s,0x15,now++)); assert(!setup_stream_byte(&box.s,(uint8_t)n,now++));
        for(i=0;i<n;++i) assert(!setup_stream_byte(&box.s,(uint8_t)byte,now++));
        assert(setup_stream_byte(&box.s,0xfd,now++)==(n<=50 ? 1 : -1));
        assert(box.guard1==123 && box.guard2==456 && box.s.command==0x15 && box.s.length==n);
        if(n<=50) for(i=0;i<n;++i) assert(box.s.data[i]==byte);
    }
    setup_stream_byte(&box.s,0xfe,now++); setup_stream_byte(&box.s,0xfe,now++);
    setup_stream_byte(&box.s,0x15,now++); setup_stream_byte(&box.s,4,now++);
    now+=1001; assert(!setup_stream_byte(&box.s,0xfd,now)); assert(!box.s.phase);
    puts("Setup framing: all payload bytes and declared lengths, oversize discard, bounds and timeout passed");
    return 0;
}
