#include "front_panel/ptt_engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void poll(ptt_engine *e,const struct_ptt *c,uint32_t now) { ptt_engine_poll(e,c,1,now); }
int main(void)
{
    struct_ptt c;
    ptt_engine e;
    unsigned i;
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
    c.ptt_input=0; poll(&e,&c,5); poll(&e,&c,45); assert(!e.outputs);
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
    poll(&e,&c,1703); assert(!e.outputs);
    puts("PTT sequencer: independent deadlines, local/remote overlap, rapid re-key, lock/release and clock wrap passed");
    return 0;
}
