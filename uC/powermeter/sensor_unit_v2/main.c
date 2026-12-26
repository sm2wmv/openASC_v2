#include <stdio.h>
#include <stdlib.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <math.h>

#include "main.h"
#include "board.h"
#include "init.h"
#include "a2d.h"
#include "input.h"
#include "../../delay.h"
#include "../../front_panel/twi_master.h"
#include "sampling.h"

/* Include the bus headers */
#include "../../wmv_bus/bus.h"
#include "../../wmv_bus/bus_commands.h"
#include "../../wmv_bus/bus_usart.h"
#include "../../wmv_bus/bus_ping.h"

#include "../../wmv_bus/maintenance.h"
#include "../../wmv_bus/passive_hold.h"
#include "../../atomic.h"
#include "../measurement.h"
uint16_t sensor_ticks(void) { return TCNT1; }
static uint16_t counter_poll_freq;
static volatile uint8_t update_freq;
static void bus_parse_message(const BUS_MESSAGE *message) {
    if(message->cmd==BUS_CMD_PING && message->length)
        bus_ping_new_stamp(message->from_addr,message->data[0],message->length-1,(uint8_t *)(message->data+1));
    else passive_hold_receive(message);
}

/*! \brief Read the external DIP-switch.
 * This function is used to read the external offset address on the powermeter pickup
 *	\return The address of the external DIP-switch */
unsigned char read_ext_addr(void) {
	return(~(PINC >> 2) & 0x0F);
}

/*! Read the external configuration jumper settings 
 *  \return The value of the three pins */
unsigned char read_ext_configuration(void) {
	return(~(PINB >> 5) & 0x07);
}

void init_calib_values(void) {
	current_coupler.fwd_scale_value[0] = PICKUP_SCALE_FWD_VALUE_160M; //160
	current_coupler.fwd_scale_value[1] = PICKUP_SCALE_FWD_VALUE_80M; //80
	current_coupler.fwd_scale_value[2] = PICKUP_SCALE_FWD_VALUE_40M; //40
	current_coupler.fwd_scale_value[3] = PICKUP_SCALE_FWD_VALUE_20M; //20
	current_coupler.fwd_scale_value[4] = PICKUP_SCALE_FWD_VALUE_15M; //15
	current_coupler.fwd_scale_value[5] = PICKUP_SCALE_FWD_VALUE_10M; //10
	
	current_coupler.fwd_scale_constant[0] = PICKUP_SCALE_FWD_CONSTANT_160M; //160
	current_coupler.fwd_scale_constant[1] = PICKUP_SCALE_FWD_CONSTANT_80M; //80
	current_coupler.fwd_scale_constant[2] = PICKUP_SCALE_FWD_CONSTANT_40M; //40
	current_coupler.fwd_scale_constant[3] = PICKUP_SCALE_FWD_CONSTANT_20M; //20
	current_coupler.fwd_scale_constant[4] = PICKUP_SCALE_FWD_CONSTANT_15M; //15
	current_coupler.fwd_scale_constant[5] = PICKUP_SCALE_FWD_CONSTANT_10M; //10

	current_coupler.ref_scale_value[0] = PICKUP_SCALE_REF_VALUE_160M; //160
	current_coupler.ref_scale_value[1] = PICKUP_SCALE_REF_VALUE_80M; //80
	current_coupler.ref_scale_value[2] = PICKUP_SCALE_REF_VALUE_40M; //40
	current_coupler.ref_scale_value[3] = PICKUP_SCALE_REF_VALUE_20M; //20
	current_coupler.ref_scale_value[4] = PICKUP_SCALE_REF_VALUE_15M; //15
	current_coupler.ref_scale_value[5] = PICKUP_SCALE_REF_VALUE_10M; //10
	
	current_coupler.ref_scale_constant[0] = PICKUP_SCALE_REF_CONSTANT_160M; //160
	current_coupler.ref_scale_constant[1] = PICKUP_SCALE_REF_CONSTANT_80M; //80
	current_coupler.ref_scale_constant[2] = PICKUP_SCALE_REF_CONSTANT_40M; //40
	current_coupler.ref_scale_constant[3] = PICKUP_SCALE_REF_CONSTANT_20M; //20
	current_coupler.ref_scale_constant[4] = PICKUP_SCALE_REF_CONSTANT_15M; //15
	current_coupler.ref_scale_constant[5] = PICKUP_SCALE_REF_CONSTANT_10M; //10
}

unsigned char get_band(unsigned int freq) {
	//Default band configuration would be for 20m
	unsigned char band = 3;
	
	if ((freq >= 1000) && (freq < 2500))
		band = 0;
	else if ((freq >= 2500) && (freq < 5000))
		band = 1;
	else if ((freq >= 5000) && (freq < 12000))
		band = 2;
	else if ((freq >= 12000) && (freq < 20000))
		band = 3;
	else if ((freq >= 20000) && (freq < 23000))
		band = 4;
	else if (freq >= 23000)
		band = 5;
	
	return(band);
}

static volatile uint8_t gal_reg;
static volatile uint8_t gau_reg;
static volatile uint8_t gbl_reg;
static volatile uint8_t gbu_reg;

static inline void read_freq_registers(void) {
	PORTB &= ~(1<<GAL);
	PORTB |= (1<<GAU) | (1<<GBL) | (1<<GBU);
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	gal_reg = (((PIND & 0xFC) >> 2) | (PINC & 0xC0)) & 0xFF;

	PORTB &= ~(1<<GAU);
	PORTB |= (1<<GAL) | (1<<GBL) | (1<<GBU);
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");	
	gau_reg = (((PIND & 0xFC) >> 2) | (PINC & 0xC0)) & 0xFF;	
	
	PORTB &= ~(1<<GBL);
	PORTB |= (1<<GAL) | (1<<GAU) | (1<<GBU);
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	gbl_reg = (((PIND & 0xFC) >> 2) | (PINC & 0xC0)) & 0xFF;

	PORTB &= ~(1<<GBU);
	PORTB |= (1<<GAL) | (1<<GBL) | (1<<GAU);
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");
	__asm__ __volatile__ ("nop");	
	gbu_reg = (((PIND & 0xFC) >> 2) | (PINC & 0xC0)) & 0xFF;

	//Clear counter
	PORTA &= ~(1<<7);
}

int main(void) {
    BUS_MESSAGE message;
    cli(); init_ports(); delay_ms(100);
    bus_set_address(BUS_BASE_ADDR+read_ext_addr()); delay_ms(bus_get_address());
    bus_init(); bus_set_is_master(bus_get_address()==1,DEF_NR_DEVICES);
    passive_hold_init();
    bus_maintenance_init(); init_timer_2(); init_timer_0();
    status.curr_band=3;
    current_coupler.pickup_type=read_ext_configuration(); init_calib_values();
    i2c_init(); init_timer_1();
    sei();
    for(;;) {
        uint16_t elapsed=bus_maintenance_poll(DEVICE_ID_POWERMETER_PICKUP);
        if(bus_check_rx_status(&message)) bus_parse_message(&message);
        uint8_t ready=0;
        uint32_t frequency=0;
        OPENASC_ATOMIC {
            if(update_freq) {
                frequency=(uint32_t)gal_reg|((uint32_t)gau_reg<<8)|((uint32_t)gbl_reg<<16)|((uint32_t)gbu_reg<<24);
                update_freq=0; ready=1;
            }
        }
        if(ready) {
            double khz=(double)frequency*0.000960131f; /* Existing gate calibration. */
            status.curr_freq=meter_value(khz); status.curr_band=get_band(status.curr_freq);
        }
        sensor_poll(elapsed);
    }
}
ISR(TIMER0_COMP_vect) {
    bus_maintenance_tick();
    if(++counter_poll_freq==100) PORTA|=(1<<7);
    else if(counter_poll_freq>=1100) {
        read_freq_registers(); update_freq=1; counter_poll_freq=0;
    }
}
