/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BOOT_LINK_H
#define OPENASC_BOOT_LINK_H
#include "protocol.h"
#include "../internal_comm_commands.h"

/* Enter using the existing 15-byte internal command. Encode longer requests
 * as hex so an application that unexpectedly restarts cannot see a relay
 * command preamble nested in firmware data. The bootloader checks both sums. */
#define FW_LINK_MAX (6u+2u*FW_MAX)
static inline uint8_t fw_link_encode(uint8_t *wire,const uint8_t *p,uint8_t n)
{
    uint8_t i,len,sum;
    wire[0]=wire[1]=0xfe; wire[3]=INT_COMM_FIRMWARE;
    if(p[6]==FW_HELLO) {
        len=n; memcpy(wire+5,p,len);
    } else {
        len=n*2;
        for(i=0;i<len;i++) {
            uint8_t nibble=(i&1) ? p[i/2]&15 : p[i/2]>>4;
            wire[5+i]=nibble<10 ? '0'+nibble : 'A'+nibble-10;
        }
    }
    wire[4]=len; sum=wire[3]+len;
    for(i=0;i<len;i++) sum+=wire[5+i];
    wire[2]=sum; wire[5+len]=0xfd;
    return len+6;
}
static inline uint8_t fw_link_decode(uint8_t *p,const uint8_t *wire,uint8_t size)
{
    uint8_t i,sum,len;
    if(size<6 || size>FW_LINK_MAX || wire[0]!=0xfe || wire[1]!=0xfe ||
       wire[3]!=INT_COMM_FIRMWARE || wire[4]!=size-6 || wire[size-1]!=0xfd) return 0;
    len=wire[4]; sum=wire[3]+len;
    for(i=0;i<len;i++) sum+=wire[5+i];
    if(sum!=wire[2]) return 0;
    if(len==FW_REQUEST) {
        if(!fw_hello(wire+5,len)) return 0;
        memcpy(p,wire+5,len); return len;
    }
    if(len&1) return 0;
    for(i=0;i<len;i++) {
        uint8_t c=wire[5+i];
        if(c>='0' && c<='9') c-='0';
        else if(c>='A' && c<='F') c=c-'A'+10;
        else return 0;
        if(i&1) p[i/2]|=c; else p[i/2]=c<<4;
    }
    return len/2;
}
#endif
