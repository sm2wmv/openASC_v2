/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "cat_stream.h"
void cat_stream_init(cat_stream *s,uint8_t model,uint8_t address)
{ memset(s,0,sizeof *s); s->model=model; s->address=address; }
static uint8_t frequency(const cat_stream *s,uint16_t *result)
{
    uint32_t khz=0;
    uint8_t i;
    if(s->invalid || !result) return 0;
    if(s->model==0) {
        if(s->count<13 || s->prefix[0]!='I' || s->prefix[1]!='F') return 0;
        for(i=2;i<13;++i) {
            if(s->prefix[i]<'0' || s->prefix[i]>'9') return 0;
            if(i<10) khz=khz*10u+(s->prefix[i]-'0');
        }
    } else if(s->model==1) {
        if(s->count!=10 || s->prefix[0]!=0xfe || s->prefix[1]!=0xfe ||
           s->prefix[3]!=s->address || (s->prefix[4]!=0 && s->prefix[4]!=3)) return 0;
        /* Five little-endian packed BCD bytes, 1-Hz through 1-GHz digits.
         * Validate all digits, accumulate only kHz to avoid a 32-bit Hz overflow. */
        for(i=5;i<10;++i) if((s->prefix[i]&15u)>9 || (s->prefix[i]>>4)>9) return 0;
        for(i=10;i>6;--i) {
            khz=khz*10u+(s->prefix[i-1]>>4);
            if(i>7) khz=khz*10u+(s->prefix[i-1]&15u);
        }
    } else return 0;
    if(khz>UINT16_MAX) return 0;
    *result=(uint16_t)khz; return 1;
}
uint8_t cat_stream_byte(cat_stream *s,uint8_t byte,uint32_t now,uint16_t *result)
{
    uint8_t complete,previous;
    if((uint32_t)(now-s->last_byte)>100u) { s->count=0; s->invalid=0; s->previous=0; }
    s->last_byte=now;
    previous=s->previous; s->previous=byte;
    if(s->model==1) {
        if(byte==0xfc) { s->count=0; s->invalid=0; return 0; } /* CI-V collision. */
        if(byte==0xfe && s->count && previous==0xfe) {
            s->prefix[0]=s->prefix[1]=0xfe; s->count=2; s->invalid=0; return 0;
        }
        if(!s->count && byte!=0xfe) return 0;
    }
    if(byte==(s->model==0 ? ';' : 0xfd)) {
        complete=frequency(s,result); s->count=0; s->invalid=0; return complete;
    }
    if(s->count<sizeof s->prefix) s->prefix[s->count]=byte;
    if(s->count<64) ++s->count; else s->invalid=1;
    return 0;
}
