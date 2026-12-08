/*! \file 4cx1500b/ctrl_board/motor_control.c
 *  \brief Motor control code
 *  \ingroup ctrl_board_group
 *  \author Mikael Larsmark, SM2WMV
 *  \date 2011-02-05
 *  \code #include "4cx1500b/ctrl_board/motor_control.c" \endcode
 */
//    Copyright (C) 2011  Mikael Larsmark, SM2WMV
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    This program is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include <avr/io.h>
#include <string.h>
#include "a2d.h"
#include "motor_control.h"
#include "ext_control.h"
typedef struct {
    uint16_t position,target,best,last_progress;
    uint8_t phase,direction,result;
} motor_state;
static motor_state motors[MOTOR_COUNT];
static const uint16_t low[MOTOR_COUNT]={MOTOR1_LIMIT_CW,MOTOR2_LIMIT_CW};
static const uint16_t high[MOTOR_COUNT]={MOTOR1_LIMIT_CCW,MOTOR2_LIMIT_CCW};
static const uint8_t phases[8]={1,3,2,6,4,12,8,9};
static void output(uint8_t motor,uint8_t pattern)
{
    if(!motor) PORTL=(PORTL&0xc3u)|(pattern<<2);
    else {
        PORTL=(PORTL&0x3fu)|((pattern&3u)<<6);
        PORTD=(PORTD&0xcfu)|((pattern&12u)<<2);
    }
}
void motor_control_stepper_off(uint8_t motor)
{
    if(motor>=MOTOR_COUNT) return;
    motors[motor].direction=MOTOR_DIR_NONE; motors[motor].result=MOTOR_IDLE; output(motor,0);
}
static void finish(uint8_t motor,uint8_t result)
{ motor_control_stepper_off(motor); motors[motor].result=result; }
uint8_t motor_control_position_valid(uint8_t motor,uint16_t position)
{ return motor<MOTOR_COUNT && position>low[motor] && position<high[motor]; }
uint8_t motor_control_feedback_valid(void)
{
    uint8_t i;
    for(i=0;i<MOTOR_COUNT;++i) if(motors[i].position<low[i] || motors[i].position>high[i]) return 0;
    return 1;
}
static void sample(void)
{
    /* One owner of the ADC. In particular, no conversions in timer ISRs. */
    motors[0].position=a2dConvert10bit(1);
    motors[1].position=a2dConvert10bit(0);
    if(motor_control_feedback_valid()) ext_control_out_of_bounds_deactive();
    else ext_control_out_of_bounds_active();
}
void motor_control_init(void)
{
    memset(motors,0,sizeof motors); output(0,0); output(1,0); sample();
}
uint8_t motor_control_goto(uint8_t motor,uint16_t target,uint16_t now)
{
    motor_state *m;
    if(motor>=MOTOR_COUNT) return 0;
    m=&motors[motor];
    m->position=a2dConvert10bit(motor==0 ? 1 : 0);
    if(!motor_control_position_valid(motor,target) || m->position<low[motor] || m->position>high[motor]) {
        finish(motor,MOTOR_FAULT); return 0;
    }
    m->target=target; m->best=m->position; m->last_progress=now;
    if(m->position==target) { finish(motor,MOTOR_DONE); return 1; }
    m->direction=target>m->position ? MOTOR_DIR_CCW : MOTOR_DIR_CW;
    m->result=MOTOR_MOVING; return 1;
}
void motor_control_jog(uint8_t motor,uint8_t direction,uint16_t now)
{
    if(motor>=MOTOR_COUNT) return;
    if(direction==MOTOR_DIR_CW) motor_control_goto(motor,low[motor]+5u,now);
    else if(direction==MOTOR_DIR_CCW) motor_control_goto(motor,high[motor]-5u,now);
    else motor_control_stepper_off(motor);
}
uint16_t motor_control_get_curr_pos(uint8_t motor) { return motor<MOTOR_COUNT ? motors[motor].position : 0; }
uint8_t motor_control_result(uint8_t motor) { return motor<MOTOR_COUNT ? motors[motor].result : MOTOR_FAULT; }
void motor_control_process(uint16_t now)
{
    uint8_t i;
    sample();
    for(i=0;i<MOTOR_COUNT;++i) {
        motor_state *m=&motors[i];
        if(m->result!=MOTOR_MOVING) continue;
        if(m->position<low[i] || m->position>high[i]) { finish(i,MOTOR_FAULT); continue; }
        if((m->direction==MOTOR_DIR_CW && m->position<=m->target) ||
           (m->direction==MOTOR_DIR_CCW && m->position>=m->target)) { finish(i,MOTOR_DONE); continue; }
        if((m->direction==MOTOR_DIR_CW && m->position<m->best) ||
           (m->direction==MOTOR_DIR_CCW && m->position>m->best)) {
            m->best=m->position; m->last_progress=now;
        }
        if((uint16_t)(now-m->last_progress)>=MOTOR_STALL_MS) { finish(i,MOTOR_FAULT); continue; }
        m->phase=(m->phase+(m->direction==MOTOR_DIR_CW ? 1u : 7u))&7u;
        output(i,phases[m->phase]);
    }
}
