#include "front_panel/led_control.h"
#include "band_plan.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
uint8_t PORTA,PORTB,PORTC,PORTD,PORTH,PORTJ,PORTK,PORTL;
int main(void)
{
    uint8_t i;
    PORTL=0x55; PORTH=0x57; PORTB=0xaf; PORTC=0x28; PORTD=0xaf; PORTK=0x7f; PORTJ=0x7f;
    led_set_all(LED_STATE_OFF); assert(!led_get_status()); led_status_clear();
    led_set_all(LED_STATE_OFF); assert(!led_status_changed());
    led_set_all(LED_STATE_ON); assert(led_get_status()==65535u && led_status_changed());
    assert(PORTL==255 && PORTH==255 && PORTB==255 && PORTD==255 && PORTK==255);
    assert((PORTC&3)==1); led_set_ptt(LED_STATE_PTT_INHIBIT); assert((PORTC&3)==2);
    led_set_ptt(LED_STATE_PTT_OK); assert(!(PORTC&3));
    led_set_all(LED_STATE_OFF);
    assert(PORTL==0x55 && PORTH==0x57 && PORTB==0xaf && PORTC==0x28 && PORTD==0xaf && PORTK==0x7f && PORTJ==0x7f);
    for(i=1;i<=4;++i) {
        led_set_tx_ant(i,LED_STATE_ON); assert(PORTL==(uint8_t)(0x55|(1u<<(9-2*i))));
        led_set_tx_ant(i,LED_STATE_OFF);
        led_set_rx_ant(i,LED_STATE_ON); assert(led_get_status()==(1u<<(4+i)));
        if(i<=2) assert(PORTH==(uint8_t)(0x57|(1u<<(2*i+1))));
        else assert(PORTB==(uint8_t)(0xaf|(1u<<(2*i-2))));
        led_set_rx_ant(i,LED_STATE_OFF);
    }
    for(i=1;i<=9;++i) { led_set_band(i); assert(PORTJ&0x7f); }
    assert(PORTA==255 && PORTJ==255); led_set_all(LED_STATE_OFF); assert(!PORTA && PORTJ==0x7f);
    led_set_band(BAND_60M); assert(PORTA==0x60 && PORTJ==0x7f);
    led_set_band_none(); led_set_band(BAND_6M); assert(PORTA==1 && PORTJ==255);
    led_set_band_none(); assert(!PORTA && PORTJ==0x7f);
    led_status_clear(); led_set_tx_ant(255,LED_STATE_ON); led_set_rx_ant(255,LED_STATE_ON); assert(!led_status_changed());
    puts("LEDs: GPIO mapping, unrelated pin preservation, PTT colors, full lamp test and change coalescing passed");
    return 0;
}
