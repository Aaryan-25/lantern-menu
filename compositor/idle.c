/* idle.c: the idle screen. With the look's `idle_screen` set to some minutes, after that long with no key, click
 * or mouse movement the menu comes up over everything (and, after its own `idle` minutes, its words blow away). */
#include "lantern.h"

/* nothing pressed for that long: the menu comes up */
static int idle_fired(void *data) {
    if (!L.menu_up) menu_call("show");
    return 0;
}

void idle_poke(void) {
    if (!L.idle_timer) return;
    wl_event_source_timer_update(L.idle_timer, L.idle_minutes > 0 ? L.idle_minutes * 60 * 1000 : 0);   /* 0: off */
}

void idle_init(void) {
    L.idle_timer = wl_event_loop_add_timer(wl_display_get_event_loop(L.display), idle_fired, NULL);
}
