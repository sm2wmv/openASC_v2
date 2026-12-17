#include "front_panel/cat_stream.h"
#include "front_panel/radio_interface.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t now;
static unsigned feed(cat_stream *s,const uint8_t *p,unsigned n,uint16_t *f)
{ unsigned hits=0; while(n--) hits+=cat_stream_byte(s,*p++,now++,f); return hits; }
static unsigned reply(cat_stream *s,const char *p,uint16_t *f)
{ return feed(s,(const uint8_t*)p,(unsigned)strlen(p),f); }
static void icom_tx(void)
{
    cat_stream s;
    uint16_t f=1234;
    uint32_t exact;
    uint8_t frame[]={0xfe,0xfe,0xe1,0x94,0x1c,3,0,0,0,0,0,0xfd}, copy[sizeof frame];
    const uint64_t hz[]={0,1800999,1900000,14175999,50000000,65535999,65536000,9999999999ULL};
    unsigned a,k,i;
    const uint8_t addresses[]={0x94,0x98,0x88};
    for(a=0;a<sizeof addresses;++a) for(k=0;k<sizeof hz/sizeof hz[0];++k) {
        uint64_t value=hz[k];
        frame[3]=addresses[a];
        for(i=6;i<11;++i) { frame[i]=value%10; value/=10; frame[i]|=(value%10)<<4; value/=10; }
        cat_stream_init(&s,RADIO_MODEL_ICOM_TX,addresses[a]);
        assert(!cat_stream_tx_frequency(&s,&f));
        assert(feed(&s,frame,sizeof frame,&f)==(hz[k]/1000<=UINT16_MAX));
        assert(cat_stream_tx_frequency(&s,&f)==(hz[k]/1000<=UINT16_MAX));
        if(hz[k]/1000<=UINT16_MAX) assert(f==hz[k]/1000 && cat_stream_tx_hz(&s,&exact) && exact==hz[k]);
    }
    memcpy(frame,(uint8_t[]){0xfe,0xfe,0xe0,0x94,0x1c,3,0x99,0x59,0x17,0x14,0,0xfd},sizeof frame);
    cat_stream_init(&s,RADIO_MODEL_ICOM_TX,0x94);
    assert(feed(&s,frame,sizeof frame,&f)==1 && f==14175); /* Logger reply. */
    frame[2]=0; assert(feed(&s,frame,sizeof frame,&f)==1); /* TX antenna broadcast. */
    assert(!feed(&s,(uint8_t[]){0xfe,0xfe,0,0x94,0,0,0,7,0,0,0xfd},11,&f));
    assert(!feed(&s,(uint8_t[]){0xfe,0xfe,0xe0,0x94,3,0,0,7,0,0,0xfd},11,&f));
    assert(cat_stream_tx_frequency(&s,&f) && f==14175); /* RX updates never overwrite split TX. */
    feed(&s,(uint8_t[]){0xfe,0xfe,0xe0,0x94,0x27,0},6,&f);
    for(i=0;i<200;++i) cat_stream_byte(&s,0,now++,&f);
    assert(!cat_stream_byte(&s,0xfd,now++,&f));
    assert(cat_stream_tx_frequency(&s,&f) && f==14175); /* Long scope data is not a malformed TX report. */
    for(i=6;i<11;++i) for(k=10;k<16;++k) {
        memcpy(copy,frame,sizeof copy); copy[i]=(uint8_t)k;
        assert(!feed(&s,copy,sizeof copy,&f) && !cat_stream_tx_frequency(&s,&f));
        copy[i]=(uint8_t)(k<<4); assert(!feed(&s,copy,sizeof copy,&f));
    }
    assert(feed(&s,frame,sizeof frame,&f)==1);
    memcpy(copy,frame,sizeof copy); copy[3]=0x98; assert(!feed(&s,copy,sizeof copy,&f));
    copy[3]=RADIO_CIV_CONTROLLER; copy[2]=0x94; assert(!feed(&s,copy,sizeof copy,&f)); /* Echo is not radio status. */
    for(i=1;i<sizeof frame-1;++i) {
        cat_stream_init(&s,RADIO_MODEL_ICOM_TX,0x94);
        feed(&s,frame,i,&f); now+=101;
        assert(!feed(&s,frame+i,sizeof frame-i,&f) && !cat_stream_tx_frequency(&s,&f));
        feed(&s,frame,i,&f); cat_stream_byte(&s,0xfc,now++,&f);
        assert(feed(&s,frame,sizeof frame,&f)==1 && f==14175);
    }
    feed(&s,(uint8_t[]){0xfe,0xfe,0xfe},3,&f);
    assert(feed(&s,frame,sizeof frame,&f)==1);
    assert(!feed(&s,(uint8_t[]){0xfe,0xfe,0xe1,0x94,0xfa,0xfd},6,&f));
    assert(!cat_stream_tx_frequency(&s,&f));
    cat_stream_init(&s,RADIO_MODEL_ICOM_TX,0x94);
    assert(!reply(&s,"FT1;FA00014175000;",&f)); /* Model 9 must use binary, not the ASCII range. */
}
static void tx_profiles(void)
{
    cat_stream s;
    uint16_t f=1234;
    unsigned model;
    char text[80];
    cat_stream_init(&s,RADIO_MODEL_FT2000,0);
    assert(!reply(&s,"FT1;IF00114200100+200001200000;",&f));
    assert(reply(&s,"OI00107100100-200001200000;",&f)==1 && f==7098);
    assert(reply(&s,"FA28100000;",&f)==1 && f==7098);
    assert(reply(&s,"FT0;",&f)==1 && f==28102);
    assert(reply(&s,"IF00114200100-200010200000;",&f)==1 && f==14200); /* RIT only. */
    assert(!reply(&s,"IF00114200100+000000210000;",&f)); /* Memory mode unknown. */
    assert(!cat_stream_tx_frequency(&s,&f));
    assert(reply(&s,"FT1;",&f)==1 && f==7098);
    assert(!reply(&s,"OI00107100100+000000200002;",&f)); /* Repeater shift unknown. */
    assert(!cat_stream_tx_frequency(&s,&f));
    assert(!reply(&s,"OI001007100100-200001200000;",&f)); /* FTDX101's extra digit must not match. */
    assert(reply(&s,"OI00107100100+100001200000;",&f)==1 && f==7101);
    cat_stream_init(&s,RADIO_MODEL_FTDX101,0);
    assert(!reply(&s,"IF001014199900+200001200000;",&f)); /* Selection unknown. */
    assert(reply(&s,"FT0;",&f)==1 && f==14201); /* +2 kHz TX CLAR. */
    assert(reply(&s,"OI001007099900-200001200000;",&f)==1 && f==14201); /* RX/sub changes cannot select TX. */
    assert(reply(&s,"FT1;",&f)==1 && f==7097);
    assert(reply(&s,"FB007100100;",&f)==1 && f==7098); /* Apply offset before truncation. */
    assert(reply(&s,"OI001007100100-200010200000;",&f)==1 && f==7100); /* RX CLAR alone does not affect TX. */
    assert(!reply(&s,"OI001007100100+2x0001200000;",&f));
    assert(!reply(&s,"FB00710010;",&f) && !reply(&s,"FT3;",&f));
    assert(!reply(&s,"FA014000000;",&f)); /* Invalid selection cannot route to the old VFO. */
    assert(reply(&s,"FT1;",&f)==1 && f==7100);
    assert(!reply(&s,"OI001007100100+000000200001;",&f)); /* Unknown repeater offset. */
    assert(!reply(&s,"FT1;",&f));
    cat_stream_init(&s,RADIO_MODEL_FTDX101,0);
    assert(!reply(&s,"FT0;FA014000000;",&f)); /* Do not assume TX CLAR is off. */
    assert(reply(&s,"IF001014000000+000000200000;",&f)==1 && f==14000);
    for(model=RADIO_MODEL_ELECRAFT_K3;model<=RADIO_MODEL_TS590;++model) {
        cat_stream_init(&s,(uint8_t)model,0);
        assert(!reply(&s,"FA00014199900;FB00007100100;FT1;",&f)); /* Offset unknown. */
        snprintf(text,sizeof text,"IF%011lu     %+05d%c%c 00%c2%c0%c001 ;",14199900ul,2000,'0','1','0','0','1');
        assert(strlen(text)==38);
        assert(reply(&s,text,&f)==1 && f==7102); /* RX A, TX B, XIT. */
        assert(reply(&s,"FA00028000000;",&f)==1 && f==7102);
        assert(reply(&s,"FB00018100900;",&f)==1 && f==18102);
        text[18]='-'; assert(reply(&s,text,&f)==1 && f==18098);
        text[24]='0'; text[23]='1'; assert(reply(&s,text,&f)==1 && f==18100); /* RIT only. */
        text[32]='0'; assert(reply(&s,text,&f)==1 && f==(model==RADIO_MODEL_TS590 ? 28000 : 14199));
        text[24]='1'; text[18]='+'; text[32]='1';
        assert(reply(&s,text,&f)==1 && f==18102);
        assert(!reply(&s,"FB99999999999;",&f)); /* Decimal overflow cannot wrap into HF. */
        assert(!reply(&s,"FB00065536000;",&f));
        assert(reply(&s,"FB00065533999;",&f)==1 && f==65535);
        assert(!reply(&s,"IF00014199900;",&f)); /* Truncated IF cannot replace TX state. */
        text[24]='x'; assert(!reply(&s,text,&f)); text[24]='1';
        cat_stream_init(&s,(uint8_t)model,0); /* Receive loss invalidates all cached state. */
        assert(!reply(&s,"FT1;FB00007100100;",&f));
    }
    cat_stream_init(&s,RADIO_MODEL_TS590,0);
    reply(&s,"FA00007000000;FB00014000000;",&f);
    snprintf(text,sizeof text,"IF%011lu     %+05d%c%c 00%c2%c0%c001 ;",14000000ul,0,'0','0','0','1','1');
    assert(reply(&s,text,&f)==1 && f==7000); /* RX B / split TX A. */
    text[28]='1'; text[30]='0'; assert(reply(&s,text,&f)==1 && f==7000); /* IF function describes TX while keyed. */
    text[30]='2'; assert(!reply(&s,text,&f)); /* Memory mode is not VFO A. */
}
static void binary_profiles(void)
{
    cat_stream s;
    uint16_t f;
    uint8_t flags[]={0,0x20,0,3,0x93,0}, records[32]={0}, full[1863]={0};
    unsigned model,i;
    /* MP manual's 14.250 MHz example: big-endian 0x015BE680 / 1.6. */
    memcpy(records+1,(uint8_t[]){1,0x5b,0xe6,0x80},4);
    memcpy(records+17,(uint8_t[]){0,0xad,0x58,0},4); /* 7.100 MHz. */
    records[5]=0x0c; records[6]=0x80; records[9]=1; /* TX CLAR +2000. */
    records[21]=0xf3; records[22]=0x80; records[25]=1; /* -2000. */
    for(model=RADIO_MODEL_FT1000MP;model<=RADIO_MODEL_FT1000MKV;++model) {
        flags[0]=0; flags[1]=0x20;
        cat_stream_init(&s,(uint8_t)model,0);
        assert(!feed(&s,records,32,&f)); /* No command metadata: cannot find binary boundaries. */
        cat_stream_binary_start(&s,YAESU_FLAGS5); assert(!feed(&s,flags,5,&f));
        cat_stream_binary_start(&s,YAESU_VFOS); assert(feed(&s,records,32,&f)==1 && f==14252);
        cat_stream_binary_start(&s,YAESU_FLAGS5); assert(feed(&s,flags,5,&f)==1 && f==14252);
        cat_stream_binary_start(&s,YAESU_VFOS);
        for(i=0;i<31;++i) {
            assert(!feed(&s,records+i,1,&f));
            assert(cat_stream_tx_frequency(&s,&f) && f==14252); /* Stable polling cannot flicker to unknown. */
        }
        assert(feed(&s,records+31,1,&f)==1 && f==14252);
        flags[0]=1; cat_stream_binary_start(&s,YAESU_FLAGS6);
        assert(!feed(&s,flags,6,&f));
        assert(!cat_stream_tx_frequency(&s,&f)); /* Never choose cached B when split changes. */
        cat_stream_binary_start(&s,YAESU_VFOS); assert(feed(&s,records,32,&f)==1 && f==7098);
        records[25]=2; cat_stream_binary_start(&s,YAESU_VFOS);
        assert(feed(&s,records,32,&f)==1 && f==7100); /* RX CLAR does not shift TX. */
        records[25]=4; cat_stream_binary_start(&s,YAESU_VFOS);
        assert(!feed(&s,records,32,&f) && !cat_stream_tx_frequency(&s,&f));
        records[25]=1;
        flags[1]=0x40; cat_stream_binary_start(&s,YAESU_FLAGS5); feed(&s,flags,5,&f);
        cat_stream_binary_start(&s,YAESU_VFOS); assert(!feed(&s,records,32,&f)); /* Memory is not VFO A. */
        flags[1]=0x20; memcpy(full,flags,6); memcpy(full+23,records,32);
        memset(full+55,0xfd,sizeof full-55); /* Terminator-like bytes have no framing significance. */
        cat_stream_binary_start(&s,YAESU_ALL); assert(!feed(&s,full,1862,&f));
        assert(feed(&s,full+1862,1,&f)==1 && f==7098);
        for(i=1;i<32;++i) {
            cat_stream_binary_start(&s,YAESU_VFOS); feed(&s,records,i,&f); now+=2001;
            assert(!feed(&s,records+i,32-i,&f) && !cat_stream_tx_frequency(&s,&f));
        }
    }
    /* Add fractional clarifier units before kHz truncation. */
    flags[0]=0; cat_stream_binary_start(&s,YAESU_FLAGS5); feed(&s,flags,5,&f);
    memcpy(records+1,(uint8_t[]){0,0x2e,0x63,0},4); /* 1.900 MHz */
    records[5]=records[6]=0xff; records[9]=1;
    cat_stream_binary_start(&s,YAESU_VFOS); assert(feed(&s,records,32,&f)==1 && f==1899);
    memset(records+1,0,4); /* A negative clarifier must not underflow into HF. */
    cat_stream_binary_start(&s,YAESU_VFOS); assert(!feed(&s,records,32,&f));
    memset(records+1,0xff,4); records[5]=0; records[6]=1;
    cat_stream_binary_start(&s,YAESU_VFOS); assert(!feed(&s,records,32,&f)); /* Overflow. */
    memcpy(records+1,(uint8_t[]){6,0x40,0,0},4); records[5]=records[6]=0xff; /* 65.536 MHz in ticks. */
    cat_stream_binary_start(&s,YAESU_VFOS); assert(feed(&s,records,32,&f)==1 && f==65535);
    records[9]=0;
    cat_stream_binary_start(&s,YAESU_VFOS); assert(!feed(&s,records,32,&f));
}
int main(void)
{
    cat_stream s;
    uint16_t f=1234;
    uint32_t exact;
    unsigned i,k;
    uint8_t frame[11]={0xfe,0xfe,0xe0,0x94,3,0,0,0,0,0,0xfd}, copy[11];
    const unsigned samples[]={0,1,1800,2000,3500,7000,10100,14175,18068,21350,24890,28000,29700,50000,65535,65536,9999999};
    char text[80];
    for(k=0;k<sizeof samples/sizeof samples[0];++k) {
        unsigned long hz=(unsigned long)samples[k]*1000u+999u;
        snprintf(text,sizeof text,"IF%011lu     +00000000020000000;",hz);
        cat_stream_init(&s,0,0);
        assert(feed(&s,(uint8_t*)text,(unsigned)strlen(text),&f)==(samples[k]<=65535));
        if(samples[k]<=65535) assert(f==samples[k] && cat_stream_tx_hz(&s,&exact) && exact==samples[k]*1000u+999u);
        /* Build the CI-V little-endian BCD independently of the decoder. */
        for(i=0;i<5;++i) { frame[5+i]=(hz%10u); hz/=10u; frame[5+i]|=(hz%10u)<<4; hz/=10u; }
        cat_stream_init(&s,1,0x94);
        assert(feed(&s,frame,11,&f)==(samples[k]<=65535));
        if(samples[k]<=65535) assert(f==samples[k] && cat_stream_tx_hz(&s,&exact) && exact==samples[k]*1000u+999u);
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
    tx_profiles();
    binary_profiles();
    icom_tx();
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
