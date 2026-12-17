#include "front_panel/view_model.h"
#include <assert.h>
#include <stdio.h>

static void frame(view_model *m, uint8_t expected)
{
    uint8_t view;
    assert(view_model_begin(m, &view));
    assert(view == expected);
    view_model_finish(m, 1);
    assert(m->rendered == expected);
    assert(!view_model_begin(m, &view));
}

int main(void)
{
    view_model m;
    unsigned c, i;
    uint8_t view;
    view_model_init(&m);
    frame(&m, UI_VIEW_LOGO);
    /* Exhaust every context, including power requests while a menu is open. */
    for (c = 0; c < 256; ++c) {
        uint8_t actual = view_resolve((uint8_t)c, UI_VIEW_SUBMENU);
        assert(actual < UI_VIEW_COUNT);
        if (c & UI_VIEW_SHUTTING_DOWN) assert(actual == UI_VIEW_SHUTDOWN);
        else if (c & UI_VIEW_CONFIGURING) assert(actual == UI_VIEW_CONFIG);
        else if (c & UI_VIEW_MENU_ACTIVE) assert(actual == UI_VIEW_MENU);
    }
    for (i = 0; i < 1000; ++i) {
        view_model_update(&m, UI_VIEW_HAS_BAND, UI_VIEW_ANTENNAS);
        frame(&m, UI_VIEW_ANTENNAS);
        view_model_update(&m, UI_VIEW_HAS_BAND | UI_VIEW_MENU_ACTIVE, UI_VIEW_MENU);
        frame(&m, UI_VIEW_MENU);
        view_model_update(&m, UI_VIEW_HAS_BAND | UI_VIEW_MENU_ACTIVE | UI_VIEW_METER_ACTIVE, UI_VIEW_POWERMETER);
        assert(!view_model_begin(&m, &view));
        view_model_invalidate(&m); /* Scroll the still-open menu while transmitting. */
        frame(&m, UI_VIEW_MENU);
        view_model_update(&m, UI_VIEW_HAS_BAND | UI_VIEW_METER_ACTIVE, UI_VIEW_POWERMETER);
        frame(&m, UI_VIEW_POWERMETER);
        view_model_update(&m, UI_VIEW_HAS_BAND | UI_VIEW_METER_ACTIVE | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_ROTATOR);
        frame(&m, UI_VIEW_ROTATOR);
        view_model_update(&m, UI_VIEW_HAS_BAND | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_ROTATOR);
        assert(!view_model_begin(&m, &view)); /* PTT release cannot dismiss the editor. */
        view_model_update(&m, UI_VIEW_HAS_BAND | UI_VIEW_SLEEPING, UI_VIEW_ROTATOR);
        frame(&m, UI_VIEW_SCREENSAVER);
        view_model_update(&m, 0, UI_VIEW_ANTENNAS); /* Band removed while sleeping. */
        frame(&m, UI_VIEW_LOGO);
    }
    assert(view_resolve(UI_VIEW_HAS_BAND | UI_VIEW_SUBMENU_ACTIVE | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_SUBMENU) == UI_VIEW_SUBMENU);
    assert(view_resolve(UI_VIEW_HAS_BAND | UI_VIEW_SUBMENU_ACTIVE | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_ROTATOR) == UI_VIEW_ROTATOR);
    /* A retained editor cannot replace the logo once the band is None. */
    assert(view_resolve(UI_VIEW_SUBMENU_ACTIVE | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_SUBMENU) == UI_VIEW_LOGO);
    assert(view_resolve(UI_VIEW_SUBMENU_ACTIVE | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_ROTATOR) == UI_VIEW_LOGO);
    /* Retained editor modes cannot own the screen after RX takes knob focus. */
    assert(view_resolve(UI_VIEW_HAS_BAND | UI_VIEW_SUBMENU_ACTIVE | UI_VIEW_ROTATOR_ACTIVE, UI_VIEW_ANTENNAS) == UI_VIEW_ANTENNAS);
    assert(view_resolve(UI_VIEW_HAS_BAND | UI_VIEW_SUBMENU_ACTIVE | UI_VIEW_ROTATOR_ACTIVE | UI_VIEW_METER_ACTIVE, UI_VIEW_ANTENNAS) == UI_VIEW_POWERMETER);
    assert(view_resolve(UI_VIEW_HAS_BAND | UI_VIEW_SUBMENU_ACTIVE, UI_VIEW_ROTATOR) == UI_VIEW_ANTENNAS);
    view_model_invalidate(&m);
    assert(view_model_begin(&m, &view));
    view_model_finish(&m, 0); /* LCD timeout leaves a retry pending. */
    assert(view_model_begin(&m, &view));
    view_model_invalidate(&m); /* An update during rendering is not consumed. */
    view_model_finish(&m, 1);
    frame(&m, UI_VIEW_LOGO);
    puts("Display views: menu ownership, PTT, rotator, sleep/wake, repaint and failed-frame retry passed");
    return 0;
}
