#include "front_panel/cat_stream.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t now;
static unsigned feed(cat_stream *s,const uint8_t *p,unsigned n,uint16_t *f)
{ unsigned hits=0; while(n--) hits+=cat_stream_byte(s,*p++,now++,f); return hits; }
int main(void)
{
    cat_stream s;
    uint16_t f=1234;
    unsigned i,k;
    uint8_t frame[11]={0xfe,0xfe,0xe0,0x94,3,0,0,0,0,0,0xfd}, copy[11];
    const unsigned samples[]={0,1,1800,2000,3500,7000,10100,14175,18068,21350,24890,28000,29700,50000,65535,65536,9999999};
    char text[80];
    for(k=0;k<sizeof samples/sizeof samples[0];++k) {
        unsigned long hz=(unsigned long)samples[k]*1000u+999u;
        snprintf(text,sizeof text,"IF%011lu     +00000000020000000;",hz);
        cat_stream_init(&s,0,0);
        assert(feed(&s,(uint8_t*)text,(unsigned)strlen(text),&f)==(samples[k]<=65535));
        if(samples[k]<=65535) assert(f==samples[k]);
        /* Build the CI-V little-endian BCD independently of the decoder. */
        for(i=0;i<5;++i) { frame[5+i]=(hz%10u); hz/=10u; frame[5+i]|=(hz%10u)<<4; hz/=10u; }
        cat_stream_init(&s,1,0x94);
        assert(feed(&s,frame,11,&f)==(samples[k]<=65535));
        if(samples[k]<=65535) assert(f==samples[k]);
    }
    cat_stream_init(&s,0,0);
    strcpy(text,"IF00014175000;");
    for(i=2;i<13;++i) {
        char saved=text[i]; text[i]='x';
        assert(!feed(&s,(uint8_t*)text,(unsigned)strlen(text),&f)); text[i]=saved;
    }
    assert(!feed(&s,(const uint8_t*)"IF00014175;FA00007000000;?;",25,&f));
    assert(feed(&s,(uint8_t*)text,(unsigned)strlen(text),&f)==1 && f==14175);
    assert(feed(&s,(uint8_t*)text,(unsigned)strlen(text),&f)==1); /* Next IF must reset. */
    feed(&s,(uint8_t*)text,9,&f); now+=101;
    assert(!feed(&s,(uint8_t*)text+9,(unsigned)strlen(text)-9,&f));
    memset(text,'0',70); text[0]='I'; text[1]='F'; text[70]=';';
    assert(!feed(&s,(uint8_t*)text,71,&f));
    assert(feed(&s,(const uint8_t*)"IF00007000000;",14,&f)==1 && f==7000);
    memcpy(frame,(uint8_t[]){0xfe,0xfe,0xe0,0x94,3,0x99,0x59,0x17,0x14,0,0xfd},11);
    cat_stream_init(&s,1,0x94);
    assert(feed(&s,frame,11,&f)==1 && f==14175);
    for(i=5;i<10;++i) for(k=10;k<16;++k) {
        memcpy(copy,frame,11); copy[i]=(uint8_t)k;
        assert(!feed(&s,copy,11,&f)); copy[i]=(uint8_t)(k<<4);
        assert(!feed(&s,copy,11,&f));
    }
    memcpy(copy,frame,11); copy[3]=0xe0; assert(!feed(&s,copy,11,&f)); /* PC echo. */
    memcpy(copy,frame,11); copy[4]=5; assert(!feed(&s,copy,11,&f)); /* Set is not radio status. */
    frame[4]=0; frame[2]=0; assert(feed(&s,frame,11,&f)==1); /* Transceive broadcast. */
    for(i=0;i<10;++i) {
        feed(&s,frame,i,&f); cat_stream_byte(&s,0xfc,now++,&f);
        assert(feed(&s,frame,11,&f)==1);
    }
    now=UINT32_MAX-5; cat_stream_init(&s,1,0x94);
    assert(feed(&s,frame,11,&f)==1 && f==14175);
    puts("CAT: consecutive replies, frequency boundaries, invalid ASCII/BCD, echoes, truncation, collision, timeout and clock wrap passed");
    return 0;
}
