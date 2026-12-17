/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_VIEW_MODEL_H
#define OPENASC_VIEW_MODEL_H
#include <stdint.h>

enum display_view {
    UI_VIEW_LOGO, UI_VIEW_ANTENNAS, UI_VIEW_POWERMETER, UI_VIEW_SUBMENU, UI_VIEW_ROTATOR,
    UI_VIEW_MENU, UI_VIEW_SHUTDOWN, UI_VIEW_CONFIG, UI_VIEW_SCREENSAVER, UI_VIEW_COUNT
};
enum view_context {
    UI_VIEW_HAS_BAND = 1u, UI_VIEW_METER_ACTIVE = 2u, UI_VIEW_SUBMENU_ACTIVE = 4u,
    UI_VIEW_ROTATOR_ACTIVE = 8u, UI_VIEW_MENU_ACTIVE = 16u,
    UI_VIEW_SHUTTING_DOWN = 32u, UI_VIEW_CONFIGURING = 64u, UI_VIEW_SLEEPING = 128u
};
typedef struct {
    uint8_t desired, rendered, drawing, dirty;
} view_model;

/* Foreground-owned. No GPIO, peripheral, history stack or heap dependencies. */
void view_model_init(view_model *model);
uint8_t view_resolve(uint8_t context, uint8_t focus);
void view_model_update(view_model *model, uint8_t context, uint8_t focus);
void view_model_invalidate(view_model *model);
uint8_t view_model_begin(view_model *model, uint8_t *view);
void view_model_finish(view_model *model, uint8_t success);
#endif
