/* control.c: lantern.sock, what lantern-menu (or `lantern-menu --ctl ...`) asks the desktop:
 *   list              the open programs, front first: ID APP_ID TITLE (CONTINUE's list)
 *   focus ID          bring that one to the front (and the menu down)
 *   close ID          ask it to close           close-current   the one in front
 *   raise | hide      the menu comes up / goes down
 *   show              the menu's main menu      exec CMD        run something
 *   reload            read lantern.conf again   quit            leave Lantern */
#include "lantern.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/* do CMD; OUT gets the reply (the list, or ok) */
static void answer(char *cmd, char *out, size_t cap) {
    size_t used = 0;
    if (!strcmp(cmd, "list")) {
        struct view *v;
        wl_list_for_each(v, &L.views, link) if (v->mapped && !v->is_menu && used < cap - 300)
            used += snprintf(out + used, cap - used, "%d %s %s\n", v->id,
                v->toplevel->app_id && *v->toplevel->app_id ? v->toplevel->app_id : "program",
                v->toplevel->title ? v->toplevel->title : "");
    } else if (!strncmp(cmd, "focus ", 6) || !strncmp(cmd, "close ", 6)) {
        int id = atoi(cmd + 6); struct view *v;
        wl_list_for_each(v, &L.views, link) if (v->id == id && !v->is_menu) {
            if (cmd[0] == 'f') { focus_app(v); menu_show(false); } else wlr_xdg_toplevel_send_close(v->toplevel);
            break;
        }
    } else if (!strcmp(cmd, "close-current")) { struct view *v = front_app(); if (v) wlr_xdg_toplevel_send_close(v->toplevel); }
    else if (!strcmp(cmd, "show")) menu_call("show");
    else if (!strcmp(cmd, "raise")) menu_show(true);
    else if (!strcmp(cmd, "hide")) menu_show(false);
    else if (!strncmp(cmd, "exec ", 5)) run(cmd + 5);
    else if (!strcmp(cmd, "reload")) load_conf(false);
    else if (!strcmp(cmd, "quit")) wl_display_terminate(L.display);
    if (!*out) snprintf(out, cap, "ok\n");
}

/* someone connected: read one line, answer, close */
static int ctl_ready(int fd, uint32_t mask, void *data) {
    int c = accept4(fd, NULL, NULL, SOCK_CLOEXEC);
    if (c < 0) return 0;
    struct timeval tv = { 0, 200000 };                        /* a client that never sends can't hold the desktop up */
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    char buf[1024] = { 0 };
    ssize_t n = read(c, buf, sizeof buf - 1);
    if (n > 0) {
        buf[n] = 0; buf[strcspn(buf, "\n")] = 0;
        char out[8192] = "";
        answer(buf, out, sizeof out);
        ssize_t w = write(c, out, strlen(out)); (void) w;
    }
    close(c);
    return 0;
}

void control_start(void) {
    if (!runtime_dir()) { wlr_log(WLR_ERROR, "lantern: no safe folder for lantern.sock (set XDG_RUNTIME_DIR)"); return; }
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    snprintf(a.sun_path, sizeof a.sun_path, "%s/lantern.sock", runtime_dir());
    unlink(a.sun_path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0 || bind(fd, (struct sockaddr *) &a, sizeof a) < 0 || listen(fd, 8) < 0) {
        wlr_log(WLR_ERROR, "lantern: can't open %s", a.sun_path); return;
    }
    chmod(a.sun_path, 0600);
    wl_event_loop_add_fd(wl_display_get_event_loop(L.display), fd, WL_EVENT_READABLE, ctl_ready, NULL);
}
