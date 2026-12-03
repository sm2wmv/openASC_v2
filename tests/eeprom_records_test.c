#include "front_panel/eeprom.h"
#include "front_panel/eeprom_m24.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char memory[65536], unavailable, startup;
static unsigned reads,writes;
uint8_t eeprom_read_byte(const uint8_t *address) { assert((uintptr_t)address==1); return startup; }
void eeprom_update_byte(uint8_t *address,uint8_t value) { assert((uintptr_t)address==1); startup=value; }
unsigned char eeprom_m24_read_block(unsigned int start,unsigned int length,unsigned char *data)
{
    ++reads; assert((uint32_t)start+length<=sizeof memory);
    if(unavailable) return 1;
    memcpy(data,memory+start,length); return 0;
}
unsigned char eeprom_m24_write_block(unsigned int start,unsigned int length,unsigned char *data)
{
    ++writes; assert((uint32_t)start+length<=sizeof memory);
    if(unavailable) return 1;
    memcpy(memory+start,data,length); return 0;
}
int main(void)
{
    struct_eeprom_table table,broken;
    struct_runtime_settings runtime,empty;
    unsigned i,j,before;
    memset(&runtime,0,sizeof runtime); runtime.lcd_backlight_value=65;
    memset(&empty,0,sizeof empty);
    eeprom_create_table(); eeprom_read_table(); assert(eeprom_is_healthy());
    memcpy(&table,memory,sizeof table);
    eeprom_save_runtime_settings(&runtime); memset(&runtime,0,sizeof runtime);
    eeprom_get_runtime_settings(&runtime); assert(runtime.lcd_backlight_value==65);
    for(i=0;i<9;++i) for(j=0;j<6;++j) {
        unsigned int *fields[6];
        broken=table;
        fields[0]=broken.antenna; fields[1]=broken.band;
        fields[2]=broken.antenna1_sub_menu; fields[3]=broken.antenna2_sub_menu;
        fields[4]=broken.antenna3_sub_menu; fields[5]=broken.antenna4_sub_menu;
        fields[j][i]=0;
        memcpy(memory,&broken,sizeof broken); eeprom_read_table(); assert(!eeprom_is_healthy());
        before=writes; eeprom_save_runtime_settings(&runtime); assert(writes==before);
        before=reads; eeprom_get_runtime_settings(&runtime);
        assert(reads==before && !memcmp(&runtime,&empty,sizeof runtime));
    }
    broken=table; broken.settings=table.runtime_settings;
    memcpy(memory,&broken,sizeof broken); eeprom_read_table(); assert(!eeprom_is_healthy());
    eeprom_create_table(); eeprom_read_table(); assert(eeprom_is_healthy());
    unavailable=1; eeprom_save_runtime_settings(&runtime); assert(!eeprom_is_healthy());
    unavailable=0; before=writes; eeprom_save_runtime_settings(&runtime); assert(writes==before);
    eeprom_create_table(); eeprom_read_table(); assert(eeprom_is_healthy());
    eeprom_write_startup_byte(6); assert(eeprom_read_startup_byte()==6);
    puts("EEPROM records: legacy table, damaged pointers, write suppression and explicit recovery passed");
    return 0;
}
