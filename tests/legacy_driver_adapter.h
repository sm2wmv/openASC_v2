/* Host bridge to the original driver and WMV handlers from 6440242. */
#ifndef TEST_LEGACY_DRIVER_ADAPTER_H
#define TEST_LEGACY_DRIVER_ADAPTER_H
#include <stdint.h>
void legacy_driver_init(void);
void legacy_driver_feed(const uint8_t *frame,uint8_t length);
void legacy_driver_tick(void);
uint8_t legacy_driver_service(uint8_t *frame);
uint32_t legacy_driver_outputs(void);
void legacy_driver_ptt(uint8_t input,uint8_t active);
uint8_t legacy_driver_combo_owner(uint8_t transmit,uint8_t output);
uint8_t legacy_driver_mode(uint8_t input);
#endif
