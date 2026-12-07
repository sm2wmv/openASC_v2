#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rotator_rs232/protocol.h"
static uint8_t feed(RotorParser *p,uint8_t kind,uint16_t offset,const uint8_t *s,size_t n,uint16_t *h,int8_t *busy)
{
    uint8_t got=0;
    while(n--) got+=rotor_receive(p,kind,offset,*s++,h,busy);
    return got;
}
int main(void)
{
    uint8_t b[ROTOR_FRAME_MAX];
    uint16_t h=1234;
    int8_t busy;
    RotorParser p={{0},0};
    const uint8_t spid[]={87,3,6,5,32};
    assert(rotor_encode(ROTOR_GREEN_HERON,ROTOR_HEADING,5,0,b)==11);
    assert(!memcmp(b,"AP1005;AM1;",11));
    assert(rotor_encode(ROTOR_PROSISTEL,ROTOR_HEADING,0,20,b)==7);
    assert(!memcmp(b,"\002AG020\r",7));
    rotor_encode(ROTOR_PROSISTEL,ROTOR_HEADING,350,20,b);
    assert(!memcmp(b,"\002AG010\r",7));
    assert(!rotor_encode(ROTOR_PROSISTEL,ROTOR_HEADING,977,0,b));
    assert(!rotor_encode(ROTOR_GREEN_HERON,ROTOR_HEADING,360,0,b));
    assert(rotor_encode(ROTOR_SPID,ROTOR_HEADING,0,0,b)==13);
    assert(!memcmp(b,"W3600\001\0\0\0\0\0\057 ",13));
    assert(feed(&p,ROTOR_SPID,0,spid,sizeof(spid),&h,&busy)==1 && h==5);
    assert(feed(&p,ROTOR_PROSISTEL,20,(const uint8_t *)"bad\002A,?,005,R\r",14,&h,&busy)==1 && h==345 && busy==0);
    assert(feed(&p,ROTOR_PROSISTEL,20,(const uint8_t *)"\002A,?,999,B\r",11,&h,&busy)==0 && h==345);
    assert(feed(&p,ROTOR_PROSISTEL,20,(const uint8_t *)"\002A,\002A,?,020,B\r",14,&h,&busy)==1 && h==0 && busy==1);
    assert(feed(&p,ROTOR_GREEN_HERON,0,(const uint8_t *)"xxx;005;",8,&h,&busy)==1 && h==5);
    assert(feed(&p,ROTOR_GREEN_HERON,0,(const uint8_t *)"360;0x1;",8,&h,&busy)==0 && h==5);
    assert(feed(&p,ROTOR_GREEN_HERON,0,(const uint8_t *)";359;",5,&h,&busy)==1 && h==359);
    puts("rotator serial: exact commands, leading zeroes, wraparound and corrupt-frame recovery passed");
    return 0;
}
