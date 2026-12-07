/* daemon.c: staying in the background, and being told what to do.
 *   lantern-menu --daemon          start hidden and stay running (log-in starts it; see `Start with my computer`)
 *   lantern-menu                   if one is running, it just shows; otherwise it starts as a normal program
 *   lantern-menu fate WEAVE        the same, opening there
 *   lantern-menu --send WORDS      tell the running one: show | slumber | fate [TAB [/ PAGE]] | info | alert TEXT
 *                                  | reload | hide | quit
 * They talk through a small socket file: $XDG_RUNTIME_DIR/lantern-menu.sock. */
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static void sock_path(struct sockaddr_un *a) {
    const char *d = getenv("XDG_RUNTIME_DIR");
    char dir[200];
    if (d && *d) snprintf(dir, sizeof dir, "%s", d); else snprintf(dir, sizeof dir, "/tmp/lantern-menu-%d", (int) getuid());
    mkdir(dir, 0700);
    memset(a, 0, sizeof *a); a->sun_family = AF_UNIX;
    snprintf(a->sun_path, sizeof a->sun_path, "%s/lantern-menu.sock", dir);
}

/* hand WORDS to the running one; false if none is running */
bool daemon_send(const char *words) {
    struct sockaddr_un a; sock_path(&a);
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return false;
    if (connect(s, (struct sockaddr *) &a, sizeof a) < 0) { close(s); return false; }
    ssize_t w = write(s, words, strlen(words)); (void) w;
    close(s);
    return true;
}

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
    struct sockaddr_un a; sock_path(&a);
    unlink(a.sun_path);
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0 || bind(s, (struct sockaddr *) &a, sizeof a) < 0 || listen(s, 8) < 0) { if (s >= 0) close(s); return false; }
    chmod(a.sun_path, 0600);
    int *arg = malloc(sizeof *arg); *arg = s;
    pthread_t t; pthread_create(&t, NULL, listen_main, arg); pthread_detach(t);
    return true;
}

void window_show(void) {
    if (!S.shown) { SDL_ShowWindow(S.win); S.shown = true; }
    SDL_RaiseWindow(S.win);
    S.dirty = true;
}

void window_hide(void) {
    if (S.shown) { SDL_HideWindow(S.win); S.shown = false; }
}

/* after the words have scattered: in the background, hide; otherwise, close */
void window_done(void) {
    if (S.daemon) window_hide(); else S.quit = true;
}
