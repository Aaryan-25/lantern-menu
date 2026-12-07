/* main.c: lantern starts here: it takes the screen, keyboard and mouse, opens a Wayland display for programs,
 * starts lantern-menu, runs lantern.conf's `start` commands, and waits. Ctrl+C, or a key bound to `quit`, leaves.
 *   lantern            from a text console (Ctrl+Alt+F2, log in, type lantern)
 *   LANTERN_DEBUG=1    more to read in the log
 *   LANTERN_MENU=CMD   start something else instead of lantern-menu (tests) */
#include "lantern.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_gamma_control_v1.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xdg_output_v1.h>

struct lantern L;

/* ------------------------------------------------------------------ small helpers */
/* start CMD with sh and forget it */
void run(const char *cmd) {
    if (!cmd || !*cmd) return;
    pid_t p = fork();
    if (p == 0) {
        setsid();
        signal(SIGCHLD, SIG_DFL); signal(SIGPIPE, SIG_DFL);
        execl("/bin/sh", "sh", "-c", cmd, (char *) NULL);
        _exit(127);
    }
}

/* ------------------------------------------------------------------ lantern.conf */
/* lantern.conf, read by the same reader as lantern-menu's: the keys, the idle screen and (at start) `start` */
void load_conf(bool run_start) {
    Conf *c = conf_load(conf_path());
    keys_load(c);
    const char *layout = conf_look(c, "keyboard_layout");   /* the keyboard layout: for every keyboard, now and to come */
    snprintf(L.kb_layout, sizeof L.kb_layout, "%s", strcmp(layout, "default") ? layout : "");
    keyboards_relayout();
    const char *idle = conf_look(c, "idle_screen");
    L.idle_minutes = strcmp(idle, "off") ? atoi(idle) : 0;
    idle_poke();
    if (run_start) for (int i = 0; i < c->nstarts; i++) run(c->starts[i]);
    for (int i = 0; i < c->nerrors; i++) wlr_log(WLR_ERROR, "lantern.conf: %s", c->errors[i]);
    wlr_log(WLR_INFO, "lantern: %d keys, idle screen %d min, from %s", L.nbinds, L.idle_minutes, conf_path());
    conf_free(c);
}

/* ------------------------------------------------------------------ start and stop */
/* SIGHUP: read lantern.conf again; others: leave */
static int on_signal(int sig, void *data) {
    (void) data;
    if (sig == SIGHUP) load_conf(false); else wl_display_terminate(L.display);
    return 0;
}

int main(int argc, char **argv) {
    wlr_log_init(getenv("LANTERN_DEBUG") ? WLR_DEBUG : WLR_INFO, NULL);
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        puts("lantern: the Lantern desktop. Run it from a text console. It reads lantern.conf (keys, start, the idle\n"
             "screen) and starts lantern-menu. A key bound to `quit` leaves it.");
        return 0;
    }
    signal(SIGCHLD, SIG_IGN);
    wl_list_init(&L.views); wl_list_init(&L.keyboards); wl_list_init(&L.outputs);
    L.display = wl_display_create();
    struct wl_event_loop *loop = wl_display_get_event_loop(L.display);
    L.backend = wlr_backend_autocreate(loop, &L.session);
    if (!L.backend) { wlr_log(WLR_ERROR, "lantern: no screen to use"); return 1; }
    L.renderer = wlr_renderer_autocreate(L.backend);
    if (!L.renderer) { wlr_log(WLR_ERROR, "lantern: no renderer"); return 1; }
    wlr_renderer_init_wl_display(L.renderer, L.display);
    L.allocator = wlr_allocator_autocreate(L.backend, L.renderer);
    wlr_compositor_create(L.display, 5, L.renderer);
    wlr_subcompositor_create(L.display);
    wlr_data_device_manager_create(L.display);
    L.layout = wlr_output_layout_create(L.display);
    L.scene = wlr_scene_create();
    L.scene_layout = wlr_scene_attach_output_layout(L.scene, L.layout);
    L.apps = wlr_scene_tree_create(&L.scene->tree);
    L.top = wlr_scene_tree_create(&L.scene->tree);
    L.seat = wlr_seat_create(L.display, "seat0");
    L.idle = wlr_idle_notifier_v1_create(L.display);
    wlr_screencopy_manager_v1_create(L.display);            /* screenshots (grim) */
    wlr_scene_set_gamma_control_manager_v1(L.scene, wlr_gamma_control_manager_v1_create(L.display));   /* night light (wlsunset, gammastep) */
    wlr_xdg_output_manager_v1_create(L.display, L.layout);
    screens_init();
    windows_init();
    pointer_init();
    keys_init();
    idle_init();

    const char *socket = wl_display_add_socket_auto(L.display);
    if (!socket) { wlr_backend_destroy(L.backend); return 1; }
    if (!wlr_backend_start(L.backend)) { wlr_backend_destroy(L.backend); wl_display_destroy(L.display); return 1; }
    setenv("WAYLAND_DISPLAY", socket, true);
    setenv("XDG_CURRENT_DESKTOP", "Lantern", true);
    setenv("LANTERN_COMPOSITOR", "1", true);              /* lantern-menu: you're on the Lantern desktop */
    unsetenv("DISPLAY");                                   /* no X11 here: programs use Wayland */
    setenv("SDL_VIDEO_DRIVER", "wayland", false);
    setenv("MOZ_ENABLE_WAYLAND", "1", false);
    setenv("QT_QPA_PLATFORM", "wayland", false);
    setenv("GDK_BACKEND", "wayland", false);
    wl_event_loop_add_signal(loop, SIGHUP, on_signal, NULL);
    wl_event_loop_add_signal(loop, SIGTERM, on_signal, NULL);
    wl_event_loop_add_signal(loop, SIGINT, on_signal, NULL);
    control_start();
    load_conf(true);
    const char *menu = getenv("LANTERN_MENU");
    run(menu && *menu ? menu : "lantern-menu");
    wlr_log(WLR_INFO, "lantern: running on WAYLAND_DISPLAY=%s", socket);
    wl_display_run(L.display);

    /* leaving: close every program, then let the system take back the screen */
    wl_display_destroy_clients(L.display);
    struct wl_listener *mine[] = { &L.new_output, &L.new_input, &L.new_toplevel, &L.new_popup, &L.cursor_motion,   /* wlroots */
        &L.cursor_motion_abs, &L.cursor_button, &L.cursor_axis, &L.cursor_frame, &L.request_cursor, &L.request_selection };
    for (size_t i = 0; i < sizeof mine / sizeof *mine; i++) wl_list_remove(&mine[i]->link);   /* wants them gone first */
    wlr_backend_destroy(L.backend);
    return 0;
}
