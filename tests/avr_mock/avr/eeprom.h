#ifndef TEST_AVR_EEPROM_H
#define TEST_AVR_EEPROM_H
#include <stdint.h>
#include <stddef.h>
#define EEMEM
uint8_t eeprom_read_byte(const uint8_t *address);
uint16_t eeprom_read_word(const uint16_t *address);
void eeprom_read_block(void *destination, const void *address, size_t count);
void eeprom_write_byte(uint8_t *address, uint8_t value);
void eeprom_update_byte(uint8_t *address, uint8_t value);
uint8_t eeprom_is_ready(void);
#endif
