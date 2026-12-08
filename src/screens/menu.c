/* screens/menu.c: the menu. Big words on the left (from `menu` in lantern.conf), the moon on the right.
 * With sand, the words are made of grains (menu_homes); with no sand, they're painted sharp (menu_picture).
 * What a word does is its action in lantern.conf:
 *   continue               the programs that are open (from the Lantern desktop, or wmctrl on X11); hidden when none
 *   panel [TAB [/ PAGE]]   open SETTINGS          info [DIR]   open the guide reader
 *   menu NAME              another menu       back         the main menu
 *   run COMMAND            run it and close   logout       leave the Lantern desktop (elsewhere: close)
 *   anything else: run it as a command and close */
#include "state.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ layout */
/* where the words go: from Y0 (part of the height), STEP apart; tighter when there are many */
void menu_layout(float *y0, float *step) { if (S.nitems <= 5) { *y0 = 0.30f; *step = 0.11f; } else { *y0 = 0.22f; *step = 0.085f; } }
/* how big the words are */
float menu_px(void) { float y0, st; menu_layout(&y0, &st); return S.H * st * 0.6f * S.font_scale; }

/* ------------------------------------------------------------------ the words in sand */
/* where the words start, as a share of the width: the left with a picture beside them; with none, the widest
 * word centred */
float menu_x(void) {
    if (!S.no_pic) return 0.09f;
    float wide = 0;
    for (int i = 0; i < S.nitems; i++) { float t = text_width(S.items[i].word, menu_px()); if (t > wide) wide = t; }
    float x = 0.5f - wide / (2.0f * S.W);
    return x > 0.09f ? x : 0.09f;
}

/* where each grain goes so the words (the chosen one brighter) and the diamond appear in sand */
static void menu_homes(float *out) {
    int w = S.W / 2, h = S.H / 2;
    float y0, step; menu_layout(&y0, &step);
    int n = !strcmp(S.anim, "high") ? N_WORDS : N_WORDS / 2;
    int mark = S.diamond ? n / 14 : 0;
    float *img = malloc(sizeof *img * w * h);
    float mass[64]; int count = S.nitems < 64 ? S.nitems : 64; double tot = 0;
    float **imgs = calloc(count + 1, sizeof *imgs);
    for (int i = 0; i < count; i++) {
        imgs[i] = calloc((size_t) w * h, sizeof *img);
        draw_text(NULL, imgs[i], w, h, w * menu_x(), h * (y0 + i * step) + menu_px() / 4, S.items[i].word, (RGB){ 0 }, menu_px() / 2, 'l', 1);
        double m = 0; for (int p = 0; p < w * h; p++) m += imgs[i][p]; mass[i] = (float) m + 1e-6f; tot += mass[i];
    }
    int k = 0;
    for (int i = 0; i < count; i++) {
        int c = (int) (mass[i] / tot * (n - mark));
        homes(imgs[i], w, h, c, &out[k * 3]);
        float glow = i == S.sel ? 1.0f : 0.55f;
        for (int j = 0; j < c; j++) out[(k + j) * 3 + 2] *= glow;
        k += c;
    }
    if (mark && count) {
        memset(img, 0, sizeof *img * w * h);
        float cy = h * (y0 + S.sel * step) + menu_px() / 4, r = menu_px() / 2 * 0.22f;
        diamond(NULL, img, w, h, w * menu_x() - menu_px() / 2 * 0.95f, cy, r, (RGB){ 0 });
        homes(img, w, h, mark, &out[k * 3]); k += mark;
    }
    for (; k < N_WORDS; k++) { int src = k > 0 ? rand() % k : 0; out[k * 3] = k > 0 ? out[src * 3] : 0.5f; out[k * 3 + 1] = k > 0 ? out[src * 3 + 1] : 0.5f; out[k * 3 + 2] = 0; }
    for (int i = 0; i < count; i++) free(imgs[i]);
    free(imgs); free(img);
}

/* send the sand to the menu: from scattered (gather) or from wherever it is now */
void menu_load_sand(double length, float slow, bool gather) {
    if (!S.sandy) { S.dirty = true; return; }
    float *to = malloc(sizeof *to * (N_WORDS + N_PIC) * 3), *from = malloc(sizeof *from * (N_WORDS + N_PIC) * 3);
    menu_homes(to); memcpy(&to[N_WORDS * 3], S.scene, sizeof *to * N_PIC * 3);
    if (S.no_pic) for (int k = 0; k < N_PIC; k++) memcpy(&to[(N_WORDS + k) * 3], &to[(k % N_WORDS) * 3], sizeof *to * 3);   /* no picture: into the words */
    if (gather) scattered(from, N_WORDS + N_PIC, 1.0f);
    else memcpy(from, S.grains_cur, sizeof *from * (N_WORDS + N_PIC) * 3);
    load_grains(from, to, length, slow, 0);
    free(to); free(from);
    S.sand_goal = 1;
}

/* ------------------------------------------------------------------ CONTINUE: the open programs */
/* CONTINUE: the open programs, from wmctrl (X11 desktops). Each becomes a word; choosing it switches to it.
   With no wmctrl, or on Wayland, the list is empty and CONTINUE doesn't show. */
int open_programs(void) {
    S.nprogs = 0;
    if (under_lantern()) {                                    /* the Lantern desktop knows: ID APP_ID TITLE */
        char *list = ask_lantern("list");
        for (char *save = NULL, *l = list ? strtok_r(list, "\n", &save) : NULL; l && S.nprogs < 63; l = strtok_r(NULL, "\n", &save)) {
            char id[24], app[128];
            if (sscanf(l, "%23s %127s", id, app) < 2 || !strcmp(l, "ok")) continue;
            char *dot = strrchr(app, '.'); const char *nm = dot ? dot + 1 : app;   /* org.mozilla.firefox: FIREFOX */
            Word *w = &S.progs[S.nprogs];
            snprintf(w->word, sizeof w->word, "%s", nm);
            for (char *c = w->word; *c; c++) *c = toupper((unsigned char) *c);
            snprintf(w->action, sizeof w->action, "focus %s", id);
            snprintf(S.prog_ids[S.nprogs], sizeof S.prog_ids[0], "%s", id);
            S.nprogs++;
        }
        free(list);
        return S.nprogs;
    }
    FILE *p = popen("wmctrl -lx 2>/dev/null", "r");
    if (!p) return 0;
    char l[1024];
    while (fgets(l, sizeof l, p) && S.nprogs < 63) {
        char id[24], cls[256]; int desk;
        if (sscanf(l, "%23s %d %255s", id, &desk, cls) < 3 || desk < 0) continue;   /* desk -1: docks and panels */
        if (strcasestr(cls, "lantern")) continue;                                   /* not ourselves */
        char *dot = strrchr(cls, '.'); const char *nm = dot ? dot + 1 : cls;          /* firefox.Firefox: FIREFOX */
        Word *w = &S.progs[S.nprogs];
        snprintf(w->word, sizeof w->word, "%s", nm);
        for (char *c = w->word; *c; c++) *c = toupper((unsigned char) *c);
        snprintf(w->action, sizeof w->action, "focus %s", id);
        snprintf(S.prog_ids[S.nprogs], sizeof S.prog_ids[0], "%s", id);
        S.nprogs++;
    }
    pclose(p);
    return S.nprogs;
}

static Word items[64];
/* the menu becomes the list of open programs, then BACK */
void show_continue(void) {
    open_programs();
    S.in_continue = true;
    S.nitems = 0;
    for (int i = 0; i < S.nprogs; i++) items[S.nitems++] = S.progs[i];
    snprintf(items[S.nitems].word, 48, "BACK"); snprintf(items[S.nitems].action, 512, "back"); S.nitems++;
    S.items = items; S.sel = 0;
    menu_load_sand(S.trans_len * 2, 1.0f, false);
    S.dirty = true;
}

/* ------------------------------------------------------------------ showing a menu, choosing, leaving */
/* show the menu called NAME (gather: the words gather out of sand); SEL is chosen */
void show_menu(const char *name, bool gather, int sel) {
    S.mode = M_MENU; S.in_continue = false;
    int progs = -1;
    Menu *m = conf_menu(S.conf, name); if (!m) m = conf_menu(S.conf, "main");
    S.nitems = 0;
    if (m) {
        snprintf(S.menu_name, sizeof S.menu_name, "%s", m->name);
        for (int i = 0; i < m->nwords && S.nitems < 64; i++) {
            if (!strncmp(m->words[i].action, "continue", 8)) {          /* CONTINUE: only while something is open */
                if (progs < 0) progs = open_programs();
                if (!progs) continue;
            }
            items[S.nitems++] = m->words[i];
        }
    } else snprintf(S.menu_name, sizeof S.menu_name, "main");
    if (!S.nitems) { snprintf(items[0].word, 48, "SETTINGS"); snprintf(items[0].action, 512, "panel"); S.nitems = 1; }   /* a file with no menu still opens */
    S.items = items;
    S.sel = sel < S.nitems ? sel : 0;
    S.erase_goal = 0; S.idle = false;
    S.crisp_goal = 1;                                      /* the sharp layer: the corners, notes (and the words, with no sand) */
    menu_load_sand(gather ? 2.6 : S.trans_len * 2, 1.0f, gather);
    S.dirty = true;
}

/* the words scatter, then THEN happens: "run COMMAND" or "quit" (main.c's tick does it) */
void leave(const char *then) {
    if (S.sandy) {
        float *to = malloc(sizeof *to * (N_WORDS + N_PIC) * 3);
        scattered(to, N_WORDS + N_PIC, 2.2f);
        load_grains(S.grains_cur, to, 0.35, 1.0f, 0);
        free(to);
    }
    S.crisp_goal = 0;
    free(S.after); S.after = strdup(then ? then : "quit");
    S.leaving = true;
}

/* Enter on the chosen word: do its action */
void menu_choose(void) {
    if (!S.nitems) return;
    Word *w = &S.items[S.sel];
    S.pulse_t0 = now(); sound("choose");
    const char *a = w->action;
    if (!strncmp(a, "continue", 8)) show_continue();
    else if (!strncmp(a, "focus ", 6)) {
        char m[64];
        if (under_lantern()) snprintf(m, sizeof m, "lantern focus %.40s", a + 6);      /* the desktop switches */
        else snprintf(m, sizeof m, "run wmctrl -i -a %.40s", a + 6);
        leave(m);
    }
    else if (!strncmp(a, "panel", 5)) open_panel(a[5] ? a + 6 : NULL);
    else if (!strncmp(a, "info", 4)) open_info(a[4] ? a + 5 : NULL);
    else if (!strncmp(a, "menu ", 5)) show_menu(a + 5, false, 0);
    else if (!strcmp(a, "back")) show_menu("main", false, 0);
    else if (!strcmp(a, "quit")) leave("quit");
    else if (!strcmp(a, "logout")) leave(under_lantern() ? "lantern quit" : "quit");
    else { char m[600]; snprintf(m, sizeof m, "run %s", !strncmp(a, "run ", 4) ? a + 4 : a); leave(m); }
}

/* ------------------------------------------------------------------ the picture */
/* the sharp layer of the menu: the corners always; the words too when there's no sand (ultra-light) */
unsigned char *menu_picture(void) {
    drawn_reset();
    if (S.sandy) for (int i = 0; i < S.nitems; i++) drawn_add(S.items[i].word, S.W * menu_x(), S.H * 0.3f + i * 40);
    memset(S.crisp, 0, (size_t) S.W * S.H * 4);
    float y0, step; menu_layout(&y0, &step);
    for (int i = 0; i < S.nitems; i++) {                  /* where each word is, for the mouse */
        float y = S.H * (y0 + i * step) + menu_px() / 2;
        hit_add(H_MENU, i, 0, 0, y - S.H * step / 2, S.W * menu_x() + text_width(S.items[i].word, menu_px()) + menu_px(), y + S.H * step / 2);
    }
    if (!S.sandy) for (int i = 0; i < S.nitems; i++) {
        bool on = i == S.sel; float y = S.H * (y0 + i * step) + menu_px() / 2;
        draw_text(S.crisp, NULL, S.W, S.H, S.W * menu_x(), y, S.items[i].word, on ? S.t_pale : S.t_mist, menu_px(), 'l', 1);
        if (on && S.diamond) diamond(S.crisp, NULL, S.W, S.H, S.W * menu_x() - menu_px() * 0.95f, y, menu_px() * 0.22f, S.t_pale);
    }
    if (!S.sandy) paint_picture(S.crisp);                 /* with sand, the picture is made of grains instead */
    float fs = fmaxf(12, S.H / 60.0f);
    for (int c = 0; c < 4; c++) if (S.corner_text[c][0]) {
        float x = (c & 1) ? S.W * 0.97f : S.W * 0.03f, y = (c & 2) ? S.H * 0.95f : S.H * 0.05f;
        draw_text(S.crisp, NULL, S.W, S.H, x, y, S.corner_text[c], S.t_mist, fs, (c & 1) ? 'r' : 'l', 1);
    }
    if (S.in_continue) draw_text(S.crisp, NULL, S.W, S.H, S.W * menu_x(), S.H * 0.92f, "Enter: go to it    Delete: close it    Esc: back", S.t_mist, fs, 'l', 1);
    return S.crisp;
}
