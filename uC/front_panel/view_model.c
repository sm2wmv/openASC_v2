/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "view_model.h"

void view_model_init(view_model *m)
{
    m->desired = UI_VIEW_LOGO;
    m->rendered = m->drawing = UI_VIEW_COUNT;
    m->dirty = 1;
}

uint8_t view_resolve(uint8_t c, uint8_t focus)
{
    if (c & UI_VIEW_SHUTTING_DOWN) return UI_VIEW_SHUTDOWN;
    if (c & UI_VIEW_CONFIGURING) return UI_VIEW_CONFIG;
    /* A meter request must NEVER take ownership away from an open menu. */
    if (c & UI_VIEW_MENU_ACTIVE) return UI_VIEW_MENU;
    if (c & UI_VIEW_SLEEPING) return UI_VIEW_SCREENSAVER;
    /* Modes can be retained while another control owns the knob. Only the
     * focused editor owns the screen; RX focus otherwise uses the antenna view. */
    if (c & UI_VIEW_HAS_BAND) {
        if ((c & UI_VIEW_SUBMENU_ACTIVE) && focus == UI_VIEW_SUBMENU) return UI_VIEW_SUBMENU;
        if ((c & UI_VIEW_ROTATOR_ACTIVE) && focus == UI_VIEW_ROTATOR) return UI_VIEW_ROTATOR;
    }
    if (c & UI_VIEW_METER_ACTIVE) return UI_VIEW_POWERMETER;
    return (c & UI_VIEW_HAS_BAND) ? UI_VIEW_ANTENNAS : UI_VIEW_LOGO;
}

void view_model_update(view_model *m, uint8_t c, uint8_t focus)
{
    uint8_t next = view_resolve(c, focus);
    if (next != m->desired) m->dirty = 1;
    m->desired = next;
}

void view_model_invalidate(view_model *m) { m->dirty = 1; }

uint8_t view_model_begin(view_model *m, uint8_t *view)
{
    if (m->drawing != UI_VIEW_COUNT || (!m->dirty && m->desired == m->rendered)) return 0;
    m->drawing = m->desired;
    m->dirty = 0;
    *view = m->drawing;
    return 1;
}

void view_model_finish(view_model *m, uint8_t success)
{
    if (m->drawing == UI_VIEW_COUNT) return;
    if (success) m->rendered = m->drawing;
    else m->dirty = 1;
    m->drawing = UI_VIEW_COUNT;
}
