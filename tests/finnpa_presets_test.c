#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/presets.h"
#include <stdio.h>
static void poll_byte(void)
{
    unsigned writes=ee_writes,waits=ee_waits;
    ee_busy=0; presets_poll();
    assert(ee_writes-writes<=1 && ee_waits==waits);
}
static void flush(void)
{
    unsigned limit=10000;
    while(presets_busy()) {
        poll_byte();
        assert(--limit);
    }
}
static void expected(unsigned b,unsigned s,unsigned a,unsigned t,unsigned l)
{
    uint16_t tune,load; assert(presets_get(b,s,a,&tune,&load)); assert(tune==t && load==l);
}
#define MARKER (PRESET_JOURNAL_ADDRESS+8u)
#define LAST_TUNE (PRESET_TABLE_ADDRESS+2u*(PRESET_COUNT-1u))
#define LAST_LOAD (LAST_TUNE+2u*PRESET_COUNT)
static void begin_save(void)
{
    ee_legacy(); presets_init();
    assert(!presets_faulted() && !ee_bytes[MARKER]);
    assert(presets_save(5,2,15,700,800));
}
static void commit_journal(void)
{
    unsigned limit=20;
    begin_save();
    while(!ee_bytes[MARKER]) { assert(--limit); poll_byte(); }
    assert(ee_bytes[MARKER]==0x5a);
}
static void interrupt_save(void)
{
    commit_journal();
    poll_byte(); poll_byte();
    /* A valid but mixed 700/617 pair exists on the physical EEPROM. */
    assert(ee_bytes[LAST_TUNE]==(700u&255u) && ee_bytes[LAST_TUNE+1]==(700u>>8));
    assert(ee_bytes[LAST_LOAD]==(617u&255u) && ee_bytes[LAST_LOAD+1]==(617u>>8));
}
static void check_recovery_cuts(unsigned tune,unsigned load)
{
    static uint8_t before[sizeof ee_bytes];
    volatile unsigned cut;
    memcpy(before,ee_bytes,sizeof before);
    /* Restart again after each possible recovery write, including the
     * marker clear. The unrelated data and old table must remain intact. */
    for(cut=1;cut<=6;++cut) {
        memcpy(ee_bytes,before,sizeof before);
        ee_busy=ee_writes=0; ee_cut=cut;
        if(!setjmp(ee_power_cut)) presets_init();
        ee_busy=ee_cut=0; presets_init();
        assert(!presets_faulted() && !ee_bytes[MARKER]);
        expected(5,2,15,tune,load); expected(5,2,14,317,617);
        assert(!memcmp(before,ee_bytes,LAST_TUNE));
        assert(!memcmp(before+LAST_TUNE+2,ee_bytes+LAST_TUNE+2,LAST_LOAD-LAST_TUNE-2));
    }
}
static void check_fault(void)
{
    uint16_t tune,load;
    unsigned writes=ee_writes;
    ee_busy=0; presets_init();
    assert(presets_faulted() && !presets_busy());
    assert(!presets_get(5,2,15,&tune,&load) && !presets_get(0,0,0,&tune,&load));
    assert(!presets_save(0,0,0,456,789));
    poll_byte(); presets_init();
    assert(presets_faulted() && ee_writes==writes);
}
static void check_corruption(void)
{
    /* A bad slot can point at a perfectly valid neighbor. The independent
     * copy must repair the primary CRC before its targets can be replayed. */
    interrupt_save(); ee_bytes[PRESET_JOURNAL_ADDRESS]^=1;
    check_recovery_cuts(700,800);
    interrupt_save(); ee_bytes[PRESET_SLOT_ADDRESS+2]^=1;
    check_recovery_cuts(700,800);
    interrupt_save(); ee_bytes[PRESET_JOURNAL_ADDRESS+2]^=1;
    check_recovery_cuts(0xffff,0xffff);
    interrupt_save(); ee_bytes[PRESET_JOURNAL_ADDRESS+6]^=1;
    check_recovery_cuts(0xffff,0xffff);
    assert(presets_save(5,2,15,444,777)); flush(); presets_init();
    expected(5,2,15,444,777);

    /* The original marker never vouched for a second slot, even if a
     * plausible copy happens to be left there. */
    interrupt_save(); ee_bytes[MARKER]=0xa7;
    check_recovery_cuts(700,800);
    interrupt_save(); ee_bytes[MARKER]=0xa7; ee_bytes[PRESET_JOURNAL_ADDRESS+6]^=1;
    check_fault();
    interrupt_save(); ee_bytes[PRESET_SLOT_ADDRESS]^=1; ee_bytes[PRESET_JOURNAL_ADDRESS+6]^=1;
    check_fault();
    interrupt_save(); ee_bytes[MARKER]^=1;
    check_fault();
}
static void check_write_verification(void)
{
    /* A failed journal write or commit cannot reach the expanded table. */
    begin_save(); poll_byte(); ee_bytes[PRESET_JOURNAL_ADDRESS]^=1; flush();
    assert(presets_faulted() && !ee_bytes[MARKER]);
    presets_init(); expected(5,2,15,317,617);
    commit_journal(); ee_bytes[MARKER]=0; flush();
    assert(presets_faulted()); presets_init(); expected(5,2,15,317,617);
    /* A failed table write leaves the committed journal available on reset. */
    interrupt_save(); ee_bytes[LAST_TUNE]^=1; flush();
    assert(presets_faulted() && ee_bytes[MARKER]==0x5a);
    check_recovery_cuts(700,800);
}
int main(void)
{
    static uint8_t old[72],snapshot[4096];
    unsigned b,s,a,writes,cut;
    /* A partial first copy is recoverable if no complete expanded pair
     * exists. Never replace a complete pair or a table with a ready marker. */
    ee_legacy(); ee_bytes[PRESET_TABLE_ADDRESS]=0; presets_init();
    expected(0,0,0,300,600); expected(5,2,15,317,617);
    ee_legacy(); ee_word(LAST_TUNE,0); ee_word(LAST_LOAD,0); presets_init();
    expected(0,0,0,300,600); expected(5,2,15,317,617);
    memset(ee_bytes+PRESET_TABLE_ADDRESS,0,PRESET_TABLE_SIZE);
    presets_init(); expected(0,0,0,0,0); expected(5,2,15,0,0);
    ee_legacy(); ee_word(LAST_TUNE,0); ee_word(LAST_LOAD,0);
    ee_word(PRESET_TABLE_ADDRESS,450); ee_word(PRESET_TABLE_ADDRESS+2*PRESET_COUNT,650);
    presets_init(); expected(0,0,0,450,650); expected(5,2,15,0,0);
    ee_reset(); ee_word(1,0); ee_word(37,0); ee_word(LAST_TUNE,450);
    presets_init(); expected(5,2,15,450,0xffff);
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
    for(cut=1;cut<=18;++cut) {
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
    check_corruption(); check_write_verification();
    puts("FinnPA presets: migration, corruption, interruption recovery and nonblocking saves passed"); return 0;
}
