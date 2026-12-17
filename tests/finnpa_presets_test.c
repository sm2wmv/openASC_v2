#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/presets.h"
#include <stdio.h>
static void flush(void)
{
    unsigned limit=10000;
    while(presets_busy()) {
        unsigned writes,waits;
        ee_busy=0; writes=ee_writes; waits=ee_waits; presets_poll();
        assert(ee_writes-writes<=1 && ee_waits==waits); assert(--limit);
    }
}
static void expected(unsigned b,unsigned s,unsigned a,unsigned t,unsigned l)
{
    uint16_t tune,load; assert(presets_get(b,s,a,&tune,&load)); assert(tune==t && load==l);
}
int main(void)
{
    static uint8_t old[72],snapshot[4096];
    unsigned b,s,a,writes,cut;
    /* A partial first copy is recoverable if no complete expanded pair
     * exists. Never replace a complete pair or a table with a ready marker. */
    ee_legacy(); ee_bytes[PRESET_TABLE_ADDRESS]=0; presets_init();
    expected(0,0,0,300,600); expected(5,2,15,317,617);
    ee_legacy(); ee_word(PRESET_TABLE_ADDRESS,450);
    ee_word(PRESET_TABLE_ADDRESS+2*PRESET_COUNT,650); presets_init();
    expected(0,0,0,450,650); expected(0,0,1,0xffff,0xffff);
    memset(ee_bytes+PRESET_TABLE_ADDRESS,255,PRESET_TABLE_SIZE);
    presets_init(); expected(0,0,0,0xffff,0xffff);
    ee_reset(); ee_word(PRESET_TABLE_ADDRESS,450); presets_init();
    expected(0,0,0,450,0xffff);
    ee_legacy(); memcpy(old,ee_bytes+1,sizeof old); presets_init();
    for(b=0;b<6;++b) for(s=0;s<3;++s) for(a=0;a<16;++a) expected(b,s,a,300+b*3+s,600+b*3+s);
    assert(!memcmp(old,ee_bytes+1,sizeof old));
    writes=ee_writes; ee_busy=0; presets_init(); assert(ee_writes==writes);
    assert(presets_save(5,2,15,444,777)); flush(); expected(5,2,15,444,777);
    assert(!memcmp(old,ee_bytes+1,sizeof old));
    ee_busy=0; presets_init(); expected(5,2,15,444,777); expected(5,2,14,317,617);
    writes=ee_writes; assert(presets_save(5,2,15,444,777)); flush(); assert(ee_writes==writes);
    assert(!presets_save(6,0,0,1,1) && !presets_save(0,3,0,1,1) && !presets_save(0,0,16,1,1));
    /* A table copied by the unfinished firmware has no marker. Keep it. */
    memset(ee_bytes+PRESET_FORMAT_ADDRESS,255,9); presets_init(); expected(5,2,15,444,777);
    memcpy(snapshot,ee_bytes,sizeof snapshot);
    /* Interrupt every byte of a save: the journal yields either the old pair
     * or the complete new pair, never one capacitor from each. */
    for(cut=1;cut<=16;++cut) {
        memcpy(ee_bytes,snapshot,sizeof snapshot); ee_busy=ee_cut=0; presets_init();
        ee_writes=0; ee_cut=cut;
        if(!setjmp(ee_power_cut)) { assert(presets_save(5,2,15,123,789)); flush(); }
        ee_busy=ee_cut=0; presets_init();
        { uint16_t t,l; assert(presets_get(5,2,15,&t,&l)); assert((t==444 && l==777)||(t==123 && l==789)); }
        assert(!memcmp(old,ee_bytes+1,sizeof old));
    }
    /* Migration can also be interrupted at any programmed byte. */
    ee_legacy(); presets_init(); writes=ee_writes;
    for(cut=1;cut<=writes;++cut) {
        ee_legacy(); ee_cut=cut;
        if(!setjmp(ee_power_cut)) presets_init();
        ee_busy=ee_cut=0; presets_init(); expected(0,0,0,300,600); expected(5,2,15,317,617);
        assert(!memcmp(old,ee_bytes+1,sizeof old));
    }
    /* Save again while the first transaction is in progress, including the
     * same preset. The later value and other dirty presets must all survive. */
    assert(presets_save(0,0,0,222,333)); ee_busy=0; presets_poll();
    assert(presets_save(0,0,0,555,666)); assert(presets_save(3,1,6,765,432)); flush();
    ee_busy=0; presets_init(); expected(0,0,0,555,666); expected(3,1,6,765,432);
    puts("FinnPA presets: migration, preservation, interruption recovery and nonblocking saves passed"); return 0;
}
