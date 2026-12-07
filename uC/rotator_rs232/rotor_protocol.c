/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "protocol.h"
#include <string.h>
static void digits(uint8_t *p, uint16_t value)
{
    p[0]=(uint8_t)('0'+value/100);
    p[1]=(uint8_t)('0'+value/10%10);
    p[2]=(uint8_t)('0'+value%10);
}
static uint8_t decimal(const uint8_t *p, uint16_t *value)
{
    uint8_t i;
    *value=0;
    for(i=0;i<3;++i) {
        if(p[i]<'0' || p[i]>'9') return 0;
        *value=(uint16_t)(*value*10+p[i]-'0');
    }
    return 1;
}
uint8_t rotor_encode(uint8_t kind, RotorCommand command, uint16_t heading,
                     uint16_t offset, uint8_t p[ROTOR_FRAME_MAX])
{
    if(command>ROTOR_HEADING) return 0;
    if(command==ROTOR_HEADING && heading>(kind==ROTOR_SPID ? 450u : 359u)) return 0;
    if(kind==ROTOR_SPID) {
        memset(p,0,13); p[0]='W'; p[12]=' ';
        p[11]=command==ROTOR_QUERY ? 0x1f : command==ROTOR_STOP ? 0x0f : 0x2f;
        if(command==ROTOR_HEADING) { digits(p+1,heading+360); p[4]='0'; p[5]=1; }
        return 13;
    }
    if(kind==ROTOR_PROSISTEL) {
        p[0]=2; p[1]='A';
        if(command==ROTOR_QUERY) { p[2]='?'; p[3]='\r'; return 4; }
        p[2]='G';
        digits(p+3,command==ROTOR_STOP ? 977 : (uint16_t)((heading+offset%360u)%360u));
        p[6]='\r'; return 7;
    }
    if(kind==ROTOR_GREEN_HERON) {
        if(command==ROTOR_STOP) { p[0]=';'; return 1; }
        if(command==ROTOR_QUERY) { memcpy(p,"AI1;",4); return 4; }
        memcpy(p,"AP1000;AM1;",11); digits(p+3,heading); return 11;
    }
    return 0;
}
uint8_t rotor_receive(RotorParser *s, uint8_t kind, uint16_t offset,
                      uint8_t byte, uint16_t *heading, int8_t *busy)
{
    uint16_t value;
    uint8_t length=kind==ROTOR_SPID ? 5 : kind==ROTOR_PROSISTEL ? 11 : 4;
    *busy=-1;
    if(kind>ROTOR_GREEN_HERON) { s->count=0; return 0; }
    if((kind==ROTOR_SPID && byte=='W') || (kind==ROTOR_PROSISTEL && byte==2)) s->count=0;
    if(!s->count && ((kind==ROTOR_SPID && byte!='W') ||
                    (kind==ROTOR_PROSISTEL && byte!=2))) return 0;
    if(kind==ROTOR_GREEN_HERON && byte==';' && s->count!=3) { s->count=0; return 0; }
    if(s->count>=length) s->count=0;
    s->bytes[s->count++]=byte;
    if(s->count!=length) return 0;
    s->count=0;
    if(kind==ROTOR_SPID) {
        const uint8_t *p=s->bytes;
        if(p[1]>9 || p[2]>9 || p[3]>9 || p[4]!=' ') return 0;
        value=(uint16_t)(p[1]*100u+p[2]*10u+p[3]);
        if(value<360 || value>810) return 0;
        *heading=(uint16_t)((value-360)%360); return 1;
    }
    if(kind==ROTOR_PROSISTEL) {
        const uint8_t *p=s->bytes;
        if(p[1]!='A' || p[2]!=',' || p[3]!='?' || p[4]!=',' || p[8]!=',' ||
           (p[9]!='R' && p[9]!='B') || p[10]!='\r' || !decimal(p+5,&value) || value>359) return 0;
        *heading=(uint16_t)((value+360-offset%360)%360);
        *busy=p[9]=='B'; return 1;
    }
    if(byte!=';' || !decimal(s->bytes,&value) || value>359) return 0;
    *heading=value; return 1;
}
