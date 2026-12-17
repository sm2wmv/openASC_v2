#include "front_panel/rotary_encoder.h"
#include <avr/io.h>
#include <assert.h>
#include <stdio.h>
uint8_t PINE, EICRB, EIFR, EIMSK;
void INT6_vect(void);
void INT7_vect(void);
static void init(uint8_t phase)
{
    PINE=(phase<<6)|0x15; EICRB=0xaf; EIMSK=0x2a;
    rotary_encoder_init();
    assert(PINE==((phase<<6)|0x15) && EICRB==0x5f && EIMSK==0xea && EIFR==0xc0);
    assert(!rotary_encoder_pending() && !rotary_encoder_poll());
}
static void phase(uint8_t value)
{
    uint8_t changed=(PINE>>6)^value;
    PINE=(PINE&0x3f)|(value<<6);
    if(changed&1u) INT6_vect();
    if(changed&2u) INT7_vect();
}
static void clockwise(void) { phase(1); phase(0); phase(2); phase(3); }
static void counterclockwise(void) { phase(2); phase(0); phase(1); phase(3); }
int main(void)
{
    unsigned i,j,bounce;
    init(3);
    /* Complete movement occurs while the foreground is busy with peripherals. */
    for(i=0;i<5;++i) clockwise();
    assert(rotary_encoder_pending()==10);
    for(i=0;i<10;++i) { assert(rotary_encoder_poll()==1); assert(rotary_encoder_pending()==9-i); }
    assert(!rotary_encoder_poll());
    clockwise(); counterclockwise();
    assert(rotary_encoder_poll()==1 && rotary_encoder_poll()==1);
    assert(rotary_encoder_poll()==-1 && rotary_encoder_poll()==-1 && !rotary_encoder_poll());
    /* Bounce each edge back to its previous phase before accepting it. */
    for(bounce=0;bounce<16;++bounce) {
        const uint8_t cw[]={3,1,0,2,3},ccw[]={3,2,0,1,3};
        for(j=0;j<2;++j) {
            const uint8_t *path=j ? ccw : cw;
            init(3);
            for(i=0;i<4;++i) {
                phase(path[i+1]);
                if(bounce&(1u<<i)) { phase(path[i]); phase(path[i+1]); }
            }
            assert(rotary_encoder_poll()==(j ? -1 : 1));
            assert(rotary_encoder_poll()==(j ? -1 : 1));
            assert(!rotary_encoder_poll());
        }
    }
    init(3); phase(1); phase(3); phase(2); phase(0);
    assert(rotary_encoder_poll()==-1 && !rotary_encoder_poll()); /* Partial reversal. */
    for(i=0;i<100;++i) { INT6_vect(); INT7_vect(); }
    assert(!rotary_encoder_poll()); /* Duplicate pending IRQs are harmless. */
    init(3); phase(0); assert(!rotary_encoder_poll()); /* Ambiguous two-bit jump. */
    phase(2); phase(3); assert(rotary_encoder_poll()==1 && !rotary_encoder_poll());
    init(1); phase(0); assert(!rotary_encoder_poll()); /* No invented half-step at boot. */
    phase(2); phase(3); assert(rotary_encoder_poll()==1);
    init(2); phase(3); assert(!rotary_encoder_poll());
    init(0); phase(2); phase(3); phase(1); phase(0);
    assert(rotary_encoder_poll()==1 && rotary_encoder_poll()==1 && !rotary_encoder_poll());
    init(3); phase(1); phase(2); phase(0); assert(!rotary_encoder_poll());
    phase(1); phase(3); assert(rotary_encoder_poll()==-1);
    init(3);
    for(i=0;i<40;++i) clockwise();
    for(i=0;i<32;++i) assert(rotary_encoder_poll()==1);
    assert(!rotary_encoder_poll()); /* Saturation never wraps/reverses movement. */
    counterclockwise(); assert(rotary_encoder_poll()==-1 && rotary_encoder_poll()==-1);
    for(i=0;i<1000;++i) {
        clockwise(); assert(rotary_encoder_poll()==1 && rotary_encoder_poll()==1);
        counterclockwise(); assert(rotary_encoder_poll()==-1 && rotary_encoder_poll()==-1);
    }
    assert(!rotary_encoder_poll());
    puts("Quadrature: interrupt capture, legacy half-steps, bounce, reversals, startup phases, invalid transitions, FIFO wrap/overflow passed");
    return 0;
}
