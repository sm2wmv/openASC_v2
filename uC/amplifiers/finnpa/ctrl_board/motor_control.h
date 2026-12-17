/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2011 Mikael Larsmark, SM2WMV.
 */
#ifndef FINNPA_MOTOR_CONTROL_H
#define FINNPA_MOTOR_CONTROL_H
#include <stdint.h>
#define MOTOR_COUNT 2u
#define MOTOR1_LIMIT_CW 100u
#define MOTOR2_LIMIT_CW 100u
#define MOTOR1_LIMIT_CCW 950u
#define MOTOR2_LIMIT_CCW 950u
#define MOTOR_STALL_MS 5000u
#define MOTOR_TARGET_TOLERANCE 4u /* ADC counts, inclusive */
#define MOTOR_IDLE 0u
#define MOTOR_MOVING 1u
#define MOTOR_DONE 2u
#define MOTOR_FAULT 3u
#define MOTOR_DIR_NONE 0u
#define MOTOR_DIR_CCW 1u
#define MOTOR_DIR_CW 2u
void motor_control_init(void);
/* Refresh both pots and the limit indicator without stepping either motor. */
uint8_t motor_control_sample_feedback(void);
/* Foreground only; at most one step per motor per timer notification. */
void motor_control_process(uint16_t now);
uint8_t motor_control_goto(uint8_t motor,uint16_t target,uint16_t now);
void motor_control_jog(uint8_t motor,uint8_t direction,uint16_t now);
void motor_control_stepper_off(uint8_t motor);
uint16_t motor_control_get_curr_pos(uint8_t motor);
uint8_t motor_control_result(uint8_t motor);
uint8_t motor_control_position_valid(uint8_t motor,uint16_t position);
uint8_t motor_control_feedback_valid(void);
/* Recheck both automatic targets against the latest feedback sample. */
uint8_t motor_control_targets_reached(void);
#endif
