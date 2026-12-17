#include "front_panel/ks0108.h"
#include <avr/io.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
uint8_t PORTK, DDRK, PORTF, DDRF, PINF;
void glcd_clear(void) { }
int main(void)
{
    unsigned i;
    PORTK=0xc0; PINF=0;
    glcd_init(); assert(glcd_is_ready()); assert((PORTK&0xc0)==0xc0);
    glcd_set_address(63,2); glcd_data_write(0x5a);
    assert(glcd_get_x_address()==64 && glcd_get_y_address()==2);
    glcd_set_address(127,7); glcd_data_write(0x5a);
    assert(glcd_get_x_address()==0 && glcd_get_y_address()==0);
    PINF=GLCD_STATUS_BUSY;
    glcd_data_write(0xaa); assert(!glcd_is_ready());
    for (i=0;i<1024;++i) glcd_data_write(0xaa); /* All return without polling again. */
    assert(glcd_get_x_address()==0);
    assert(!(PORTK & ((1u<<GLCD_CTRL_E)|(1u<<GLCD_CTRL_RW))));
    PINF=0; glcd_recover(); assert(glcd_is_ready());
    glcd_set_address(5,3); glcd_data_write(0xab); assert(glcd_get_x_address()==6);
    assert((PORTK&0xc0)==0xc0);
    puts("LCD driver: stuck busy returns, failed frame remains bounded, recovery and address boundaries passed");
    return 0;
}
