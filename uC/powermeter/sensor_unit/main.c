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

/* Include the bus headers */
#include "../../wmv_bus/bus.h"
#include "../../wmv_bus/bus_commands.h"
#include "../../wmv_bus/bus_usart.h"
#include "../../wmv_bus/bus_ping.h"

#include "../../wmv_bus/maintenance.h"
#include "../../atomic.h"
#include "../telemetry.h"
static MeterTelemetry telemetry;
static uint16_t sample_ms;
#define ICP_ARRAY_SIZE 3
static volatile uint16_t icp_array[ICP_ARRAY_SIZE];
static uint16_t last_icp;
static uint8_t icp_array_pos;
static void bus_parse_message(const BUS_MESSAGE *message) {
    if(message->cmd==BUS_CMD_PING && message->length)
        bus_ping_new_stamp(message->from_addr,message->data[0],message->length-1,(uint8_t *)(message->data+1));
}

/*! \brief Read the external DIP-switch.
 * This function is used to read the external offset address on the powermeter pickup
 *	\return The address of the external DIP-switch */
unsigned char read_ext_addr(void) {
	return(~(PINC >> 2) & 0x0F);
}

void read_state(void) {
	//Read the forward A/D value
	status.curr_fwd_ad_value = a2dConvert10bit(ADC_CH_ADC0);
		//Read the reflected A/D value
	status.curr_ref_ad_value = a2dConvert10bit(ADC_CH_ADC1);
	
	//Calculate the power from the new A/D reads
	input_calculate_power();
	//Save the calculation of the VSWR to the status struct
	status.curr_vswr = input_calculate_vswr();
}

/*! Read the external configuration jumper settings 
 *  \return The value of the three pins */
unsigned char read_ext_configuration(void) {
	return(~(PIND >> 3) & 0x07);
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
	unsigned char band = status.curr_band;
	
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

unsigned int get_freq(void) {
    uint16_t samples[3];
    OPENASC_ATOMIC { for(uint8_t i=0;i<3;++i) samples[i]=icp_array[i]; }
    return meter_capture_frequency(samples);
}

int main(void) {
    BUS_MESSAGE message;
    cli(); init_ports(); delay_ms(100);
    bus_set_address(BUS_BASE_ADDR+read_ext_addr()); delay_ms(bus_get_address());
    bus_init(); bus_set_is_master(bus_get_address()==1,DEF_NR_DEVICES);
    bus_maintenance_init(); init_timer_2(); init_timer_0();
    status.curr_band=3;
    current_coupler.pickup_type=read_ext_configuration(); init_calib_values();
    init_timer_1(); a2dInit(); a2dSetPrescaler(ADC_PRESCALE_DIV64);
    a2dSetReference(ADC_REFERENCE_256V);
    sei();
    for(;;) {
        uint16_t elapsed=bus_maintenance_poll(DEVICE_ID_POWERMETER_PICKUP);
        if(bus_check_rx_status(&message)) bus_parse_message(&message);
        sample_ms=meter_elapsed(sample_ms,elapsed);
        meter_telemetry_tick(&telemetry,elapsed);
        if(sample_ms>=POWER_POLL_INTERVAL) {
            sample_ms=0;
            status.curr_freq=get_freq(); status.curr_band=get_band(status.curr_freq);
            read_state();
            meter_telemetry_sample(&telemetry,status.curr_fwd_power);
        }
        meter_telemetry_send(&telemetry,current_coupler.pickup_type,status.curr_fwd_power,status.curr_ref_power,status.curr_vswr);
    }
}
ISR(TIMER0_COMP_vect) {
    bus_maintenance_tick();
}
ISR(TIMER1_CAPT_vect) {
    uint16_t captured=ICR1;
    icp_array[icp_array_pos]=(uint16_t)(captured-last_icp); last_icp=captured;
    if(++icp_array_pos==ICP_ARRAY_SIZE) icp_array_pos=0;
}
