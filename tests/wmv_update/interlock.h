/* SPDX-License-Identifier: GPL-3.0-or-later
 * Experimental WMV control plane. No production command assignments.
 */
#ifndef TEST_WMV_INTERLOCK_H
#define TEST_WMV_INTERLOCK_H
#include "wmv_bus/bus.h"
#include "front_panel/ptt_engine.h"

enum { HOLD_ALL = WMV_HOLD_ALL, HELD = WMV_HELD, RESTORE = WMV_RESTORE,
       REPLAYED = WMV_REPLAYED, RELEASE_ALL = WMV_RELEASE_ALL, CANCEL_HOLD = WMV_CANCEL_HOLD };
enum { WAIT_HOLDS, PROGRAMMING, RESTORING, SETTLING, COMPLETE, FAILED, CANCELLED };
typedef wmv_update_scope maintenance_id;
typedef struct {
    maintenance_id id;
    uint8_t address, captured, restoring, replayed, size, cursor, offset;
    /* Each original [outputs,FF,address] becomes [command,length,outputs].
     * Allow space for a PTT mapping and TX/RX-mode enable as well. */
    uint8_t routes[105+6];
} panel_hold;
typedef struct {
    maintenance_id id;
    uint32_t fingerprint, settle_until;
    uint8_t phase, count, panels, boxes[DEF_NR_DEVICES], confirmed[DEF_NR_DEVICES];
} maintenance;
typedef struct {
    uint8_t restoring, reported;
} board_hold;

uint8_t maintenance_start(maintenance *s,maintenance_id id,const uint8_t *boxes,uint8_t count);
uint8_t maintenance_add_board(maintenance *s,uint8_t address);
uint8_t board_command(board_hold *p,wmv_bus *bus,uint8_t gateway,const BUS_MESSAGE *m);
uint8_t board_confirm(board_hold *p,const wmv_bus *bus,uint8_t safe,BUS_MESSAGE *reply);
uint8_t maintenance_command(const maintenance *s,BUS_MESSAGE *m);
uint8_t maintenance_hold(const maintenance *s,BUS_MESSAGE *m);
uint8_t maintenance_cancel(maintenance *s);
uint8_t maintenance_confirm(maintenance *s,const BUS_MESSAGE *m);
uint8_t maintenance_admit(maintenance *s);
uint8_t maintenance_rebooted(maintenance *s,maintenance_id ready);
uint8_t maintenance_verify(maintenance *s,uint32_t now);
uint8_t maintenance_restore_data(const maintenance *s,const BUS_MESSAGE *m);
uint8_t maintenance_finish(maintenance *s,uint32_t now);

uint8_t panel_command(panel_hold *p,uint8_t gateway,const BUS_MESSAGE *m);
uint8_t panel_confirm(panel_hold *p,const ptt_engine *ptt,BUS_MESSAGE *reply);
uint8_t panel_replay_next(panel_hold *p,BUS_MESSAGE *m);
void panel_ptt(const panel_hold *p,ptt_engine *ptt,const struct_ptt *config,uint8_t allowed,uint32_t now);
#endif
