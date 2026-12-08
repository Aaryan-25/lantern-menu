/* daemon.c: staying in the background, and being told what to do.
 *   lantern-menu --daemon          start hidden and stay running (log-in starts it; see `Start with my computer`)
 *   lantern-menu                   if one is running, it just shows; otherwise it starts as a normal program
 *   lantern-menu fate DEVICE        the same, opening there
 *   lantern-menu --send WORDS      tell the running one: show | slumber | fate [TAB [/ PAGE]] | info | alert TEXT
 *                                  | reload | hide | quit
 * They talk through a small socket file, lantern-menu.sock, in runtime_dir() ($XDG_RUNTIME_DIR, or a private
 * /tmp/lantern-UID).
 * On the Lantern desktop (lantern, compositor/), the desktop decides when the menu's window shows: the menu asks it
 * (raise, hide) through lantern.sock, and CONTINUE's list comes from it too. */
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

/* ------------------------------------------------------------------ the socket files */
/* NAME in the private runtime folder; false when there's no safe one */
static bool sock_path(struct sockaddr_un *a, const char *name) {
    const char *dir = runtime_dir();
    if (!dir) return false;                                   /* no safe place for it */
    memset(a, 0, sizeof *a); a->sun_family = AF_UNIX;
    snprintf(a->sun_path, sizeof a->sun_path, "%s/%s", dir, name);
    return true;
}

/* ------------------------------------------------------------------ talking to a lantern-menu that's already running */
/* hand WORDS to the running one; false if none is running */
bool daemon_send(const char *words) {
    struct sockaddr_un a; if (!sock_path(&a, "lantern-menu.sock")) return false;
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return false;
    if (connect(s, (struct sockaddr *) &a, sizeof a) < 0) { close(s); return false; }
    ssize_t w = write(s, words, strlen(words)); (void) w;
    close(s);
    return true;
}

/* the listening thread: each message becomes words for the next frame */
static void *listen_main(void *arg) {
    int s = *(int *) arg; free(arg);
    for (;;) {
        int c = accept(s, NULL, NULL); if (c < 0) continue;
        char buf[1024] = { 0 }; ssize_t n = read(c, buf, sizeof buf - 1); close(c);
        if (n > 0) { buf[n] = 0; buf[strcspn(buf, "\n")] = 0; post_command(strdup(buf)); }
    }
    return NULL;
}

/* listen for WORDS from others (each becomes a command() on the next frame) */
bool daemon_listen(void) {
    struct sockaddr_un a; if (!sock_path(&a, "lantern-menu.sock")) return false;
    unlink(a.sun_path);
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0 || bind(s, (struct sockaddr *) &a, sizeof a) < 0 || listen(s, 8) < 0) { if (s >= 0) close(s); return false; }
    chmod(a.sun_path, 0600);
    int *arg = malloc(sizeof *arg); *arg = s;
    pthread_t t; pthread_create(&t, NULL, listen_main, arg); pthread_detach(t);
    return true;
}

/* ------------------------------------------------------------------ the Lantern desktop */
bool under_lantern(void) { const char *e = getenv("LANTERN_COMPOSITOR"); return e && *e; }

/* ask the Lantern desktop (lantern.sock); its answer, or NULL when it isn't there */
char *ask_lantern(const char *words) {
    struct sockaddr_un a; if (!sock_path(&a, "lantern.sock")) return NULL;
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return NULL;
    if (connect(s, (struct sockaddr *) &a, sizeof a) < 0) { close(s); return NULL; }
    ssize_t w = write(s, words, strlen(words)); (void) w;
    shutdown(s, SHUT_WR);
    char *buf = calloc(1, 8192); size_t len = 0; ssize_t n;
    while (len < 8191 && (n = read(s, buf + len, 8191 - len)) > 0) len += n;
    close(s);
    return buf;
}

/* ------------------------------------------------------------------ the window: show, hide, done */
/* bring the menu up (asks the desktop on Lantern) */
void window_show(void) {
    if (!S.shown) event("show");
    if (under_lantern()) { S.shown = true; free(ask_lantern("raise")); S.dirty = true; return; }
    if (!S.shown) { SDL_ShowWindow(S.win); S.shown = true; }
    SDL_RaiseWindow(S.win);
    S.dirty = true;
}

/* put it away (the desktop hides it on Lantern) */
void window_hide(void) {
    if (S.shown) event("hide");
    if (under_lantern()) { S.shown = false; free(ask_lantern("hide")); return; }   /* the desktop hides it */
    if (S.shown) { SDL_HideWindow(S.win); S.shown = false; }
}

/* after the words have scattered: in the background, hide; otherwise, close */
void window_done(void) {
    if (S.daemon) window_hide(); else S.quit = true;
}
