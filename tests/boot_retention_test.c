/* Additional offline reboot check for the 9A DX test package. */
#include "finnpa_eeprom_mock.h"
#include "amplifiers/finnpa/ctrl_board/presets.h"
#include <stdio.h>
int main(void)
{
    unsigned b,s,a,n,writes;
    uint16_t tune,load;
    uint8_t before[4096],old[PRESET_OLD_SIZE];
    ee_legacy();
    memcpy(old,ee_bytes+PRESET_OLD_ADDRESS,sizeof old);
    presets_init();
    for (b=0;b<PRESET_BANDS;b++) for (s=0;s<PRESET_SEGMENTS;s++)
        for (a=0;a<PRESET_COMBINATIONS;a++) {
            assert(presets_get(b,s,a,&tune,&load));
            assert(tune==300+b*3+s && load==600+b*3+s);
            /* Give every combination distinct positions, including slot 0. */
            n=(b*PRESET_SEGMENTS+s)*PRESET_COMBINATIONS+a;
            assert(presets_save(b,s,a,150+n,520+n));
        }
    for(n=0;presets_busy() && n<10000;n++) {
        ee_busy=0;
        presets_poll();
    }
    assert(!presets_busy());
    assert(!memcmp(old,ee_bytes+PRESET_OLD_ADDRESS,sizeof old));
    memcpy(before,ee_bytes,sizeof before);
    writes=ee_writes;
    for(n=0;n<100;n++) {
        ee_busy=0;
        presets_init();
        assert(writes==ee_writes && !memcmp(before,ee_bytes,sizeof before));
        for (b=0;b<PRESET_BANDS;b++) for (s=0;s<PRESET_SEGMENTS;s++)
            for (a=0;a<PRESET_COMBINATIONS;a++) {
                unsigned i=(b*PRESET_SEGMENTS+s)*PRESET_COMBINATIONS+a;
                assert(presets_get(b,s,a,&tune,&load));
                assert(tune==150+i && load==520+i);
            }
    }
    puts("FinnPA EEPROM: all 288 combination presets saved and retained across 100 simulated restarts with zero additional EEPROM writes. Original 72 bytes unchanged.");
    return 0;
}
