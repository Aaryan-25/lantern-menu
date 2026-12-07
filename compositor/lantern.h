/* lantern.h: what every part of lantern (the desktop) shares.
 *   1. L: everything the desktop remembers
 *   2. a window (view), a screen (output), a keyboard
 *   3. each file's functions, grouped by file
 * lantern is a small Wayland compositor built on wlroots 0.19 (from its public-domain example, tinywl). It does
 * what a game console does: every program fills the screen, one at a time, the newest in front; lantern-menu
 * floats above them when called; the keys in lantern.conf work from anywhere. Every .c file includes this first. */
#ifndef LANTERN_H
#define LANTERN_H
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdbool.h>
#include <wayland-server-core.h>
#include <xkbcommon/xkbcommon.h>
#ifndef WLR_USE_UNSTABLE
#define WLR_USE_UNSTABLE
#endif
#include <wlr/backend.h>
#include <wlr/backend/session.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include "conf.h"

#define MENU_ID "lantern-menu"                  /* lantern-menu's app id: its window floats above the rest */

/* ------------------------------------------------------------------ 2. a window, a screen, a keyboard */
struct view {                                   /* one program's window */
    struct wl_list link;                        /* in L.views, front first */
    struct wlr_xdg_toplevel *toplevel;
    struct wlr_scene_tree *tree;
    int id;                                     /* what lantern.sock calls it (list, focus ID, close ID) */
    bool mapped, is_menu;
    struct wl_listener map, unmap, commit, destroy, request_fullscreen;
};
struct output { struct wl_list link; struct wlr_output *wlr; struct wl_listener frame, request_state, destroy; };
struct keyboard { struct wl_list link; struct wlr_keyboard *wlr; struct wl_listener modifiers, key, destroy; };
struct bind { uint32_t mods; xkb_keysym_t sym; bool tap_super; char cmd[512]; };

/* ------------------------------------------------------------------ 1. everything the desktop remembers */
struct lantern {
    struct wl_display *display;
    struct wlr_backend *backend;
    struct wlr_session *session;                /* the seat (seatd): Ctrl+Alt+F1..F12 change the text screen */
    struct wlr_renderer *renderer;
    struct wlr_allocator *allocator;
    struct wlr_scene *scene;
    struct wlr_scene_output_layout *scene_layout;
    struct wlr_scene_tree *apps, *top;          /* programs; the menu above them */
    struct wlr_xdg_shell *xdg_shell;
    struct wlr_output_layout *layout;
    struct wlr_cursor *cursor;
    struct wlr_xcursor_manager *cursor_mgr;
    struct wlr_seat *seat;
    struct wlr_idle_notifier_v1 *idle;
    struct wl_list views, keyboards, outputs;
    struct view *menu;                          /* lantern-menu's window, when it's there */
    bool menu_up;
    struct bind *binds; int nbinds;             /* from lantern.conf's keys */
    bool super_alone;                           /* the Windows key went down and nothing else since */
    char kb_layout[64];                         /* the look's keyboard_layout ("" : $XKB_DEFAULT_LAYOUT, else us) */
    int idle_minutes;                           /* the look's idle_screen: show the menu after this long (0 never) */
    struct wl_event_source *idle_timer;
    int next_id;
    struct wl_listener new_output, new_input, new_toplevel, new_popup;
    struct wl_listener cursor_motion, cursor_motion_abs, cursor_button, cursor_axis, cursor_frame;
    struct wl_listener request_cursor, request_selection;
};
extern struct lantern L;

/* ------------------------------------------------------------------ 3. who offers what */
/* main.c */
void run(const char *cmd);                      /* start a program and forget it */
void load_conf(bool run_start);                 /* keys and the idle screen; the start commands, at start only */

/* windows.c */
void windows_init(void);
struct view *front_app(void);                   /* the program in front (not the menu) */
void focus_app(struct view *v);
void keyboard_to(struct wlr_surface *surface);
void fit_all(void);                             /* every window to the screen's size (a screen came or went) */

/* menu.c: lantern-menu, the window above the rest */
void tell_menu(const char *words);              /* to lantern-menu.sock: show | slumber | fate ... | flip | alert TEXT */
void menu_show(bool up);
void menu_call(const char *words);              /* tell it, and bring it up */

/* keys.c */
void keys_init(void);
void keys_load(Conf *c);
void new_keyboard(struct wlr_input_device *dev);
void do_cmd(const char *cmd);                   /* a key's WHAT: one of lantern's words, or a command to run */
void keyboards_relayout(void);                  /* the layout changed: every keyboard gets it */

/* pointer.c */
void pointer_init(void);
void new_pointer(struct wlr_input_device *dev);

/* screens.c */
void screens_init(void);

/* control.c: lantern.sock, what lantern-menu asks */
void control_start(void);

/* idle.c */
void idle_init(void);
void idle_poke(void);                           /* a key or the mouse moved: start counting again */
#endif
