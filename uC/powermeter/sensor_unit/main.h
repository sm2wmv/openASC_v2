#ifndef _MAIN_H_
#define _MAIN_H_

/* BUS_CMD_POWERMETER_STATUS (0x70) is encoded by ../telemetry.h.
 * The legacy seven bytes are followed by two bytes of peak forward watts. */

//#define CAL_MODE	1

// Preserve the original calibration for builds without an explicit selection.
#if defined(PICKUP_UNIT_ID_SK3W_160M) || defined(PICKUP_UNIT_ID_SK3W_80M) || \
    defined(PICKUP_UNIT_ID_SK3W_40M) || defined(PICKUP_UNIT_ID_SK3W_20M) || \
    defined(PICKUP_UNIT_ID_SK3W_15M) || defined(PICKUP_UNIT_ID_SK3W_10M)
#error "SK3W calibration requires sensor_unit_v2"
#elif defined(PICKUP_UNIT_ID_1) && defined(PICKUP_UNIT_ID_2)
#error "Select only one sensor_unit calibration"
#elif !defined(PICKUP_UNIT_ID_1) && !defined(PICKUP_UNIT_ID_2)
#define PICKUP_UNIT_ID_2
#endif

#ifdef CAL_MODE
#define POWER_DIAGNOSTIC_INTERVAL 1000
#endif

/*! 150w pickup configuration */
#define PICKUP_TYPE_150W        0
/*! 1000w pickup configuration */
#define PICKUP_TYPE_1000W       1
/*! 1500w pickup configuration */
#define PICKUP_TYPE_1500W       2
/*! 2000w pickup configuration */
#define PICKUP_TYPE_2000W       3
/*! 3000w pickup configuration */
#define PICKUP_TYPE_3000W       4
/*! 5000w pickup configuration */
#define PICKUP_TYPE_5000W       5
/*! 10000w pickup configuration */
#define PICKUP_TYPE_10000W      6
/*! 15000w pickup configuration */
#define PICKUP_TYPE_15000W      7

#endif
