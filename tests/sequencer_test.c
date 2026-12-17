#include "front_panel/ptt_engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void poll(ptt_engine *e,const struct_ptt *c,uint32_t now) { ptt_engine_poll(e,c,1,now); }
static void delayed_poll(void)
{
    struct_ptt c={0};
    ptt_engine e={0};
    c.ptt_input=1;
    c.footswitch=(struct_ptt_sequencer){3,1,1,3,2,2,4,7};
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1); poll(&e,&c,0);
    poll(&e,&c,100); assert(e.outputs==10); /* Amplifier first, even after a stalled loop. */
    poll(&e,&c,109); assert(e.outputs==10);
    poll(&e,&c,110); assert(e.outputs==14);
    poll(&e,&c,119); assert(e.outputs==14);
    poll(&e,&c,120); assert(e.outputs==15);
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0); poll(&e,&c,200);
    poll(&e,&c,400); assert(e.outputs==14); /* Radio releases before the amplifier. */
    poll(&e,&c,410); assert(e.outputs==10);
    poll(&e,&c,420); assert(e.outputs==8);
    poll(&e,&c,429); assert(e.outputs==8);
    poll(&e,&c,430); assert(!e.outputs);
}
static void spacing_profiles(void)
{
    unsigned scenario,i,j;
    for(scenario=0;scenario<256;++scenario) {
        struct_ptt c={0}; ptt_engine e={0};
        uint16_t pre[4],post[4]; uint32_t on[4]={0},off[4]={0};
        uint32_t t=0,base=scenario&1u ? UINT32_MAX-500u : 0,start;
        uint8_t previous=0,mask=(scenario&7u)|8u;
        c.ptt_input=1;
        c.footswitch=(struct_ptt_sequencer){scenario,(scenario*17u)&255u,
            (scenario*37u)&255u,(scenario*67u)&255u,(scenario*113u)&255u,(scenario*131u)&255u,
            (scenario*71u)&255u,scenario&7u};
        pre[0]=10u*c.footswitch.radio_pre_delay; pre[1]=10u*c.footswitch.amp_pre_delay;
        pre[2]=10u*c.footswitch.inhibit_pre_delay; pre[3]=0;
        post[0]=10u*c.footswitch.radio_post_delay; post[1]=10u*c.footswitch.amp_post_delay;
        post[2]=10u*c.footswitch.inhibit_post_delay; post[3]=10u*c.footswitch.antennas_post_delay;
        for(i=0;i<3;++i) if((mask&(1u<<i)) && post[i]>post[3]) post[3]=post[i];
        ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1);
        do {
            poll(&e,&c,base+t);
            for(i=0;i<4;++i) if((e.outputs&~previous)&(1u<<i)) on[i]=t;
            previous=e.outputs; t+=1u+(t+scenario)%43u; assert(t<4000);
        } while(e.outputs!=mask);
        for(i=0;i<4;++i) if(mask&(1u<<i)) {
            assert(on[i]>=pre[i]);
            for(j=0;j<4;++j) if((mask&(1u<<j)) && pre[i]>=pre[j])
                assert(on[i]>=on[j]+pre[i]-pre[j]);
        }
        start=t; ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0);
        do {
            poll(&e,&c,base+t);
            for(i=0;i<4;++i) if((previous&~e.outputs)&(1u<<i)) off[i]=t-start;
            if(e.outputs&7u) assert(e.outputs&8u);
            previous=e.outputs; t+=1u+(t+scenario)%47u; assert(t-start<4000);
        } while(e.outputs);
        for(i=0;i<4;++i) if(mask&(1u<<i)) {
            assert(off[i]>=post[i]);
            for(j=0;j<4;++j) if((mask&(1u<<j)) && post[i]>=post[j])
                assert(off[i]>=off[j]+post[i]-post[j]);
        }
    }
}
int main(void)
{
    struct_ptt c;
    ptt_engine e;
    unsigned i;
    delayed_poll();
    spacing_profiles();
    memset(&c,0,sizeof c); memset(&e,0,sizeof e);
    c.ptt_input=(1u<<PTT_INPUT_FOOTSWITCH)|(1u<<PTT_INPUT_COMPUTER_RTS);
    c.footswitch=(struct_ptt_sequencer){3,1,1,3,2,2,4,7};
    c.computer=(struct_ptt_sequencer){1,2,2,4,0,1,5,7};
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1); poll(&e,&c,0); assert(e.outputs==8);
    poll(&e,&c,10); assert(e.outputs==10); poll(&e,&c,20); assert(e.outputs==14);
    poll(&e,&c,30); assert(e.outputs==15);
    ptt_engine_input(&e,PTT_ACTIVE_COMPUTER_RTS,1);
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0); poll(&e,&c,31); assert(e.outputs==15);
    ptt_engine_input(&e,PTT_ACTIVE_COMPUTER_RTS,0); poll(&e,&c,40); assert(e.outputs==15);
    poll(&e,&c,50); assert(e.outputs==14); poll(&e,&c,60); assert(e.outputs==10);
    poll(&e,&c,70); assert(e.outputs==8); poll(&e,&c,80); assert(!e.outputs && e.phase==PTT_IDLE);
    /* A short tap cancels every pending activation. Re-press waits for release. */
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1); poll(&e,&c,100);
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0); poll(&e,&c,101);
    ptt_engine_input(&e,PTT_ACTIVE_COMPUTER_RTS,1); poll(&e,&c,110); assert(e.outputs==8);
    poll(&e,&c,141); assert(!e.outputs); poll(&e,&c,142); assert(e.outputs==12);
    poll(&e,&c,152); assert(e.outputs==13);
    poll(&e,&c,162); assert(e.outputs==15);
    /* Repeated lock checks cannot extend shutdown deadlines or auto-rekey. */
    ptt_engine_lock(&e,163); poll(&e,&c,163);
    for(i=164;i<250;++i) { ptt_engine_lock(&e,i); poll(&e,&c,i); }
    assert(!e.outputs && e.phase==PTT_IDLE);
    ptt_engine_input(&e,PTT_ACTIVE_COMPUTER_RTS,0); poll(&e,&c,250);
    ptt_engine_input(&e,PTT_ACTIVE_COMPUTER_RTS,1); poll(&e,&c,251); assert(e.outputs==12);
    /* Unsigned clock wrap and denied/disabled inputs. */
    memset(&e,0,sizeof e); ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1);
    ptt_engine_poll(&e,&c,0,UINT32_MAX-5u); assert(!e.outputs);
    poll(&e,&c,UINT32_MAX-5u); assert(!e.outputs); /* No automatic keying when a lock clears. */
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0); ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1);
    poll(&e,&c,UINT32_MAX-5u); poll(&e,&c,4); assert(e.outputs==10);
    c.ptt_input=0; poll(&e,&c,5); poll(&e,&c,35); poll(&e,&c,45); assert(!e.outputs);
    /* A short antenna tail cannot release external relays before radio/amp. */
    memset(&e,0,sizeof e); c.ptt_input=1;
    c.footswitch=(struct_ptt_sequencer){0,25,0,20,0,30,1,7};
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1); poll(&e,&c,1000); assert(e.outputs==15);
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0); poll(&e,&c,1001);
    poll(&e,&c,1201); assert(e.outputs==13);
    poll(&e,&c,1251); assert(e.outputs==12);
    poll(&e,&c,1300); assert(e.outputs==12);
    poll(&e,&c,1301); assert(!e.outputs);
    ptt_engine_input(&e,PTT_ACTIVE_REMOTE,1); poll(&e,&c,1400); assert(e.outputs==15);
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,1); poll(&e,&c,1401);
    ptt_engine_input(&e,PTT_ACTIVE_REMOTE,0); poll(&e,&c,1402); assert(e.phase==PTT_TRANSMITTING);
    ptt_engine_input(&e,PTT_ACTIVE_FOOTSWITCH,0); poll(&e,&c,1403); assert(e.phase==PTT_RELEASING);
    poll(&e,&c,1603); poll(&e,&c,1653); poll(&e,&c,1703); assert(!e.outputs);
    puts("PTT sequencer: independent deadlines, local/remote overlap, rapid re-key, lock/release and clock wrap passed");
    return 0;
}
