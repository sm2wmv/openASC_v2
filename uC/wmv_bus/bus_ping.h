/*! \file wmv_bus/bus_ping.h 
 *  \brief The communication bus ping control
 *  \ingroup bus_group 
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2010-04-22
 *  \code #include "wmv_bus/bus_ping.h" \endcode
 */


#ifndef _BUS_PING_H_
#define _BUS_PING_H_
#include <stdint.h>

//! The timeout for the bus ping. After this time has passed a device is considered "dead", this time is counted in 100 ms, so 300 means 30 000ms (30 seconds)
#define BUS_PING_TIMEOUT_LIMIT	300

//! Bit is set if the ping timeout has been processed
#define PING_FLAG_PROCESSED   0
//! Bit is set if the device is missing
#define PING_FLAG_DEV_PRESENT 1

//! Struct which contains information of the bus ping information	
typedef struct {
	//! The address of the device
	unsigned char addr;
	//! The type of device it is, see bus.h for details
	unsigned char device_type;
	//! Elapsed time since the last ping, in 100 ms units
	unsigned int time_last_ping;
	//! Flags, see defines above
	unsigned char flags;
	//! Data from the device, content varies depending on device_id
	unsigned char data[4];
} bus_struct_ping_status;

void bus_ping_init(void);
void bus_ping_tick(void);
void bus_ping_advance(uint16_t ticks);
int8_t bus_ping_device_is_present(uint8_t fm_addr);
void bus_ping_new_stamp(unsigned char from_addr, unsigned char device_type, unsigned char data_len, unsigned char *data);
bus_struct_ping_status bus_ping_get_failed_ping(void);
unsigned char bus_ping_get_failed_count(void);

void bus_ping_clear_device(unsigned char addr);
/* Fixed table capacity, independent of the valid address range 1..254.
 * Overflow latches until reinitialization: peer/interlock state is incomplete. */
uint8_t bus_ping_capacity_exceeded(void);
uint8_t bus_ping_band_conflict(uint8_t own_address, uint16_t band_mask);

/* Legacy getter indices are address minus one, not physical table slots. */
bus_struct_ping_status* bus_ping_get_ping_data(unsigned char index);
unsigned char bus_ping_get_device_type(unsigned char index);

/* Foreground-only sorted view; valid until the next call. */
unsigned char* bus_ping_get_mainbox_adresses(void);
  
	#ifdef DEBUG_COMPUTER_USART_ENABLED
		void bus_ping_print_list(void);
	#endif
#endif
