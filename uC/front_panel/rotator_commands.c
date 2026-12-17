/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "rotator_commands.h"
#ifdef WMV_UPDATE_PROTOTYPE
#include "output_routes.h"
#endif
#include "errors.h"
#include "../wmv_bus/bus.h"
#include "../wmv_bus/bus_commands.h"

/* Four configured rotators plus two AUX buttons holding earlier destinations.
 * Duplicate stops share a slot; a full queue never overwrites an accepted stop. */
#define STOP_SLOTS 6
static struct { uint8_t address, sub_address; } stops[STOP_SLOTS];
static uint8_t count;
uint8_t rotator_stops_pending(void) { return count!=0; }
static uint8_t failed(void)
{
    error_handler_set(bus_allowed_to_send() ? ERROR_TYPE_BUS_TX_QUEUE_FULL : ERROR_TYPE_BUS_SYNC,1,0);
    return 0;
}
void rotator_commands_poll(void)
{
    uint8_t i;
    if(!count || !bus_allowed_to_send() || !bus_tx_available()) return;
    if(bus_add_tx_message(bus_get_address(),stops[0].address,WMV_ACK_REQUEST,
                         BUS_CMD_ROTATOR_STOP,1,&stops[0].sub_address)!=WMV_OK) return;
    --count;
    for(i=0;i<count;++i) stops[i]=stops[i+1u];
}
uint8_t rotator_command(uint8_t address,uint8_t sub_address,uint8_t command,uint16_t heading)
{
    uint8_t i,data[3]={sub_address,heading>>8,heading&255u};
    if(!address) return 0; /* Never broadcast movement or a stop. */
#ifdef WMV_UPDATE_PROTOTYPE
    if(panel_held_driver() && command!=BUS_CMD_ROTATOR_STOP) return 0;
#endif
    if(command==BUS_CMD_ROTATOR_STOP) {
        for(i=0;i<count;++i)
            if(stops[i].address==address && stops[i].sub_address==sub_address) return 1;
        if(count==STOP_SLOTS) rotator_commands_poll();
        if(count==STOP_SLOTS) return failed();
        stops[count].address=address; stops[count].sub_address=sub_address; ++count;
        rotator_commands_poll();
        return 1;
    }
    if(command!=BUS_CMD_ROTATOR_SET_ANGLE && command!=BUS_CMD_ROTATOR_ROTATE_CW &&
       command!=BUS_CMD_ROTATOR_ROTATE_CCW) return 0;
    /* A delayed start must not arrive after a later stop. Require immediate
     * acceptance and keep all already requested stops ahead of new movement. */
    if(count || !bus_allowed_to_send() || !bus_tx_available()) return failed();
    if(bus_add_tx_message(bus_get_address(),address,WMV_ACK_REQUEST,command,
                         command==BUS_CMD_ROTATOR_SET_ANGLE ? 3 : 1,data)!=WMV_OK) return failed();
    return 1;
}
