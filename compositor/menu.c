/* menu.c: lantern-menu's window, which floats above the programs. It shows when called (the Windows key, the
 * idle screen, the last program closing) and then gets the keyboard; when it hides, the program in front gets
 * the keyboard back. With nothing open, the menu is all there is, so it stays. lantern tells lantern-menu what
 * to open through lantern-menu.sock (the same words as `lantern-menu --send`). */
#include "lantern.h"
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* send WORDS to lantern-menu.sock (it may not be running yet: then nothing happens) */
void tell_menu(const char *words) {
    if (!runtime_dir()) return;
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    snprintf(a.sun_path, sizeof a.sun_path, "%s/lantern-menu.sock", runtime_dir());
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return;
    if (connect(s, (struct sockaddr *) &a, sizeof a) == 0) { ssize_t w = write(s, words, strlen(words)); (void) w; }
    close(s);
}

/* up: the menu above everything, with the keyboard; down: the program in front gets it back */
void menu_show(bool up) {
    L.menu_up = up && L.menu;
    if (L.menu) {
        wlr_scene_node_set_enabled(&L.menu->tree->node, L.menu_up);
        if (L.menu_up) { wlr_scene_node_raise_to_top(&L.menu->tree->node); keyboard_to(L.menu->toplevel->base->surface); }
    }
    if (L.menu_up) return;
    struct view *v = front_app();
    keyboard_to(v ? v->toplevel->base->surface : NULL);
    if (!v && L.menu) menu_call("show");                 /* nothing open: the menu is all there is */
}

void menu_call(const char *words) { tell_menu(words); menu_show(true); }
