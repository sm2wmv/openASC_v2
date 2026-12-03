#ifndef TEST_AVR_EEPROM_H
#define TEST_AVR_EEPROM_H
#include <stdint.h>
uint8_t eeprom_read_byte(const uint8_t *address);
void eeprom_update_byte(uint8_t *address, uint8_t value);
#endif
