/* screens.c: screens (outputs). Each one is switched on at its best mode and drawn whenever it's ready for a
 * new frame; when a screen comes or goes, every window is fitted to it again. */
#include "lantern.h"
#include <stdlib.h>
#include <time.h>

/* a screen is ready for a frame: draw it */
static void output_frame(struct wl_listener *l, void *data) {
    struct output *o = wl_container_of(l, o, frame);
    struct wlr_scene_output *so = wlr_scene_get_scene_output(L.scene, o->wlr);
    wlr_scene_output_commit(so, NULL);
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    wlr_scene_output_send_frame_done(so, &now);
}

static void output_request_state(struct wl_listener *l, void *data) {
    struct output *o = wl_container_of(l, o, request_state);
    const struct wlr_output_event_request_state *ev = data;
    wlr_output_commit_state(o->wlr, ev->state);
}

/* a screen went away */
static void output_destroy(struct wl_listener *l, void *data) {
    struct output *o = wl_container_of(l, o, destroy);
    wl_list_remove(&o->frame.link); wl_list_remove(&o->request_state.link); wl_list_remove(&o->destroy.link);
    wl_list_remove(&o->link);
    free(o);
    fit_all();
}

/* a new screen: switch it on at its best mode and put it in the layout */
static void new_output(struct wl_listener *l, void *data) {
    struct wlr_output *wo = data;
    wlr_output_init_render(wo, L.allocator, L.renderer);
    struct wlr_output_state st; wlr_output_state_init(&st);
    wlr_output_state_set_enabled(&st, true);
    struct wlr_output_mode *mode = wlr_output_preferred_mode(wo);
    if (mode) wlr_output_state_set_mode(&st, mode);
    wlr_output_commit_state(wo, &st);
    wlr_output_state_finish(&st);
    struct output *o = calloc(1, sizeof *o);
    o->wlr = wo;
    o->frame.notify = output_frame; wl_signal_add(&wo->events.frame, &o->frame);
    o->request_state.notify = output_request_state; wl_signal_add(&wo->events.request_state, &o->request_state);
    o->destroy.notify = output_destroy; wl_signal_add(&wo->events.destroy, &o->destroy);
    wl_list_insert(&L.outputs, &o->link);
    struct wlr_output_layout_output *lo = wlr_output_layout_add_auto(L.layout, wo);
    struct wlr_scene_output *so = wlr_scene_output_create(L.scene, wo);
    wlr_scene_output_layout_add_output(L.scene_layout, lo, so);
    fit_all();
}

void screens_init(void) {
    L.new_output.notify = new_output; wl_signal_add(&L.backend->events.new_output, &L.new_output);
}
