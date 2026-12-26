/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2009 Mikael Larsmark, SM2WMV */
#include <avr/io.h>
#include <avr/interrupt.h>
#include "../../atomic.h"
#include "a2d.h"

/* Internal 2.56 V reference, right justified. At 14.7456 MHz, /128 gives
 * 115.2 kHz on the ADC. Single shots let us select the next input before
 * each conversion without the free-running multiplexer pipeline. */
#define ADC_REF_BITS ((1u<<REFS1)|(1u<<REFS0))
#define ADC_CONTROL ((1u<<ADEN)|(1u<<ADIE)|(1u<<ADPS2)|(1u<<ADPS1)|(1u<<ADPS0))
enum { WARMUP, IDLE, FWD_FIRST, REF_MIDDLE, FWD_LAST, COMPLETE };
static volatile uint8_t phase;
static volatile AdcTriplet samples;

/* Called with interrupts disabled. ICR1 and TCNT1 share a high-byte
 * latch, so frequency capture must not interrupt a timestamp read. */
static inline void convert(uint8_t channel, uint8_t index)
{
    ADMUX=ADC_REF_BITS|channel;
    samples.tick[index]=TCNT1;
    ADCSRA=ADC_CONTROL|(1u<<ADSC);
}

void a2d_init(void)
{
    OPENASC_ATOMIC {
        ADCSRA=0;
        ADMUX=ADC_REF_BITS;
        phase=WARMUP;
        /* Discard the longer first conversion after enabling the ADC. */
        ADCSRA=ADC_CONTROL|(1u<<ADIF)|(1u<<ADSC);
    }
}

uint8_t a2d_start(void)
{
    if(phase!=IDLE) return 0;
    OPENASC_ATOMIC {
        phase=FWD_FIRST;
        convert(0,0);
    }
    return 1;
}

ISR(ADC_vect)
{
    uint16_t value=ADC; /* AVR reads ADCL before ADCH. */
    switch(phase) {
    case WARMUP:
        phase=IDLE;
        break;
    case FWD_FIRST:
        samples.code[0]=value;
        phase=REF_MIDDLE;
        convert(1,1);
        break;
    case REF_MIDDLE:
        samples.code[1]=value;
        phase=FWD_LAST;
        convert(0,2);
        break;
    case FWD_LAST:
        samples.code[2]=value;
        phase=COMPLETE;
        break;
    default:
        break;
    }
}

uint8_t a2d_take(AdcTriplet *out)
{
    /* The interrupt stops launching conversions at COMPLETE. */
    if(phase!=COMPLETE) return 0;
    *out=samples;
    phase=IDLE;
    return 1;
}
