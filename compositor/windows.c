/* windows.c: programs' windows. Like a game console: each one fills the screen, only the one in front is shown,
 * and a new one comes to the front. lantern-menu's window is the exception: it goes in the tree above (L.top)
 * and menu.c decides when it shows. Popups (menus inside programs) go with their window. */
#include "lantern.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ helpers */
/* the screen's box (the middle one) */
static void output_box(struct wlr_box *box) {
    struct wlr_output *o = wlr_output_layout_get_center_output(L.layout);
    if (o) wlr_output_layout_get_box(L.layout, o, box);
    else *box = (struct wlr_box){ 0, 0, 1280, 800 };
}

struct view *front_app(void) {
    struct view *v;
    wl_list_for_each(v, &L.views, link) if (v->mapped && !v->is_menu) return v;
    return NULL;
}

/* give the keyboard to SURFACE (NULL: to no one) */
void keyboard_to(struct wlr_surface *surface) {
    struct wlr_keyboard *kb = wlr_seat_get_keyboard(L.seat);
    if (!surface) { wlr_seat_keyboard_notify_clear_focus(L.seat); return; }
    if (kb) wlr_seat_keyboard_notify_enter(L.seat, surface, kb->keycodes, kb->num_keycodes, &kb->modifiers);
    else wlr_seat_keyboard_notify_enter(L.seat, surface, NULL, 0, NULL);
}

/* ------------------------------------------------------------------ placing windows */
/* fill the screen (programs are always full screen) */
static void fit(struct view *v) {
    struct wlr_box box; output_box(&box);
    wlr_scene_node_set_position(&v->tree->node, box.x, box.y);
    wlr_xdg_toplevel_set_size(v->toplevel, box.width, box.height);
    if (!v->is_menu) wlr_xdg_toplevel_set_fullscreen(v->toplevel, true);
}

void fit_all(void) {
    struct view *v;
    wl_list_for_each(v, &L.views, link) if (v->mapped) fit(v);
}

/* V to the front: the only program shown, with the keyboard (unless the menu has it) */
void focus_app(struct view *v) {
    if (!v || v->is_menu) return;
    struct view *old = front_app();
    if (old && old != v) wlr_xdg_toplevel_set_activated(old->toplevel, false);
    wl_list_remove(&v->link);
    wl_list_insert(&L.views, &v->link);
    struct view *o;                                      /* only the one in front is shown */
    wl_list_for_each(o, &L.views, link) if (!o->is_menu) wlr_scene_node_set_enabled(&o->tree->node, o == v);
    wlr_scene_node_raise_to_top(&v->tree->node);
    wlr_xdg_toplevel_set_activated(v->toplevel, true);
    if (!L.menu_up) keyboard_to(v->toplevel->base->surface);
}

/* ------------------------------------------------------------------ a window's life */
/* a window appeared: the menu shows; a program comes to the front */
static void view_map(struct wl_listener *l, void *data) {
    struct view *v = wl_container_of(l, v, map);
    v->mapped = true;
    fit(v);
    if (v->is_menu) { L.menu = v; menu_show(true); return; }
    focus_app(v);
    if (L.menu_up) menu_show(false);                     /* a program just opened: show it */
}

/* a window went away: the next one comes forward, or the menu with none left */
static void view_unmap(struct wl_listener *l, void *data) {
    struct view *v = wl_container_of(l, v, unmap);
    v->mapped = false;
    if (v->is_menu) { if (L.menu == v) { L.menu = NULL; L.menu_up = false; } return; }
    struct view *next = front_app();
    if (next) focus_app(next);
    else menu_call("show");                              /* the last program closed: back to the menu */
}

/* its first commit: is it the menu (app id lantern-menu)? size it */
static void view_commit(struct wl_listener *l, void *data) {
    struct view *v = wl_container_of(l, v, commit);
    if (!v->toplevel->base->initial_commit) return;
    const char *id = v->toplevel->app_id;
    struct view *o; bool taken = false;                  /* only one window can be the menu: the first to say so */
    wl_list_for_each(o, &L.views, link) if (o != v && o->is_menu) taken = true;
    v->is_menu = id && !strcmp(id, MENU_ID) && !taken;
    if (v->is_menu) wlr_scene_node_reparent(&v->tree->node, L.top);
    fit(v);
}

static void view_destroy(struct wl_listener *l, void *data) {
    struct view *v = wl_container_of(l, v, destroy);
    if (L.menu == v) { L.menu = NULL; L.menu_up = false; }
    wl_list_remove(&v->map.link); wl_list_remove(&v->unmap.link); wl_list_remove(&v->commit.link);
    wl_list_remove(&v->destroy.link); wl_list_remove(&v->request_fullscreen.link);
    wl_list_remove(&v->link);
    free(v);
}

static void view_request_fullscreen(struct wl_listener *l, void *data) {   /* it's always full screen here */
    struct view *v = wl_container_of(l, v, request_fullscreen);
    if (v->toplevel->base->initialized) wlr_xdg_surface_schedule_configure(v->toplevel->base);
}

/* a new window: track it */
static void new_toplevel(struct wl_listener *l, void *data) {
    struct wlr_xdg_toplevel *t = data;
    struct view *v = calloc(1, sizeof *v);
    v->toplevel = t;
    v->id = ++L.next_id;
    v->tree = wlr_scene_xdg_surface_create(L.apps, t->base);
    v->tree->node.data = v;
    t->base->data = v->tree;
    v->map.notify = view_map; wl_signal_add(&t->base->surface->events.map, &v->map);
    v->unmap.notify = view_unmap; wl_signal_add(&t->base->surface->events.unmap, &v->unmap);
    v->commit.notify = view_commit; wl_signal_add(&t->base->surface->events.commit, &v->commit);
    v->destroy.notify = view_destroy; wl_signal_add(&t->events.destroy, &v->destroy);
    v->request_fullscreen.notify = view_request_fullscreen; wl_signal_add(&t->events.request_fullscreen, &v->request_fullscreen);
    wl_list_insert(L.views.prev, &v->link);
}

/* ------------------------------------------------------------------ popups */
struct popup { struct wlr_xdg_popup *popup; struct wl_listener commit, destroy; };

static void popup_commit(struct wl_listener *l, void *data) {
    struct popup *p = wl_container_of(l, p, commit);
    if (p->popup->base->initial_commit) wlr_xdg_surface_schedule_configure(p->popup->base);
}
static void popup_destroy(struct wl_listener *l, void *data) {
    struct popup *p = wl_container_of(l, p, destroy);
    wl_list_remove(&p->commit.link); wl_list_remove(&p->destroy.link);
    free(p);
}
/* a popup goes in its window's tree, so it shows (and hides) with it */
static void new_popup(struct wl_listener *l, void *data) {
    struct wlr_xdg_popup *xp = data;
    struct popup *p = calloc(1, sizeof *p);
    p->popup = xp;
    struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xp->parent);
    if (parent && parent->data) xp->base->data = wlr_scene_xdg_surface_create(parent->data, xp->base);
    p->commit.notify = popup_commit; wl_signal_add(&xp->base->surface->events.commit, &p->commit);
    p->destroy.notify = popup_destroy; wl_signal_add(&xp->events.destroy, &p->destroy);
}

/* ------------------------------------------------------------------ start */
void windows_init(void) {
    L.xdg_shell = wlr_xdg_shell_create(L.display, 3);
    L.new_toplevel.notify = new_toplevel; wl_signal_add(&L.xdg_shell->events.new_toplevel, &L.new_toplevel);
    L.new_popup.notify = new_popup; wl_signal_add(&L.xdg_shell->events.new_popup, &L.new_popup);
}
