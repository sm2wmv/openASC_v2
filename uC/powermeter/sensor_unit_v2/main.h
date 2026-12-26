#ifndef _MAIN_H_
#define _MAIN_H_

/*! PowerMeter message structure
 *  ------------------------------------------------------FWD_PWR-----REF_PWR------VSWR---------
 *  |0xFE|0xFE|fm_addr|to_addr|chksum|flags|0xA0|7|TYPE|byte1|byte0|byte1|byte0|byte1|byte0|0xFD
 *  --------------------------------------------------------------------------------------------
 *  TYPE is a specification what type of pickup it is, what the power limits etc is.
 *
 *  VSWR is represented by an int, for example 311 means 3.11:1, 121 means 1.21:1 etc.
 *
 *  Val = byte1<<8 + byte 0
 * 
 *  FWD_PWR and REF_PWR is represented by an int as well. So for example 1245 would mean 1245 watts.
 *
 *  The PowerMeter does broadcast these messages at a certain interval which is configured in the pickup. That way
 *  we can read whatever PowerMeters values on the bus just by changing which address we wish to listen to. The type variable
 *  is meant to be used for auto-scaling the power meter limits.
 */

//#define CAL_MODE	1

//#define PICKUP_UNIT_ID_1
//#define PICKUP_UNIT_ID_2

//#define PICKUP_UNIT_ID_SK3W_160M
//#define PICKUP_UNIT_ID_SK3W_80M
//#define PICKUP_UNIT_ID_SK3W_40M
//#define PICKUP_UNIT_ID_SK3W_20M
//#define PICKUP_UNIT_ID_SK3W_15M
//#define PICKUP_UNIT_ID_SK3W_10M

#ifdef CAL_MODE
#define POWER_DIAGNOSTIC_INTERVAL 500
#endif

/*! 150w   pickup configuration */
#define PICKUP_TYPE_150W        0
/*! 1000w  pickup configuration */
#define PICKUP_TYPE_1000W       1
/*! 1500w  pickup configuration */
#define PICKUP_TYPE_1500W       2
/*! 2000w  pickup configuration */
#define PICKUP_TYPE_2000W       3
/*! 3000w  pickup configuration */
#define PICKUP_TYPE_3000W       4
/*! 5000w  pickup configuration */
#define PICKUP_TYPE_5000W       5
/*! 10000w pickup configuration */
#define PICKUP_TYPE_10000W      6
/*! 15000w pickup configuration */
#define PICKUP_TYPE_15000W      7

//! Defines for the control lines of the counter, PORTB
#define GAL	4
#define GAU 3
#define GBL 2
#define GBU 1

#endif
