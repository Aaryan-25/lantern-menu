/* main.c: lantern-menu starts here.
 *   main()    the command line, opening the window, then the loop: keys → tick → render, about 60 times a second
 *   tick()    update: finished commands, lantern.conf changed?, live rows, fades, the cursor
 *   render()  the open screen paints its picture (screens/), then it's shown with sand (draw/sand.c)
 *             or PLAIN (draw/plain.c): sand when the graphics chip offers OpenGL ES 3.0, PLAIN when it doesn't
 *
 *   lantern-menu                       the menu
 *   lantern-menu fate [TAB [/ PAGE]]   straight into SETTINGS        lantern-menu info    the guides
 *   lantern-menu slumber               the SLUMBER menu          lantern-menu alert TEXT
 *   lantern-menu --check               every mistake in lantern.conf
 *   lantern-menu --get ROW | --set ROW VALUE | --look KEY [VALUE]
 *   LANTERN_DRAW=plain lantern-menu    never sand (or `drawing plain` in the look)
 */
#include "state.h"
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

State S;

/* ------------------------------------------------------------------ small helpers everyone uses */
double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
float frand(void) { return (float) rand() / (float) RAND_MAX; }
RGB hexrgb(const char *h) {
    unsigned r = 0, g = 0, b = 0;
    if (h && h[0] == '#') sscanf(h + 1, "%2x%2x%2x", &r, &g, &b);
    return (RGB){ r, g, b };
}
const char *L(const char *k) { return conf_look(S.conf, k); }
const char *base_dir(void) { const char *b = SDL_GetBasePath(); return b ? b : "./"; }

/* ------------------------------------------------------------------ what to open */
void command(const char *cmd) {
    if (!*cmd || !strcmp(cmd, "show") || !strcmp(cmd, "menu")) {
        bool was = S.shown; window_show(); show_menu("main", !was && !strcmp(L("waking"), "gather"), 0);
        if (!was) picture_refresh();                          /* a script picture: fresh each time the menu opens */
    }
    else if (!strcasecmp(cmd, "power") || !strcasecmp(cmd, "slumber")) {   /* (slumber, fate, info: the old names) */
        window_show(); show_menu(conf_menu(S.conf, "POWER") ? "POWER" : "SLUMBER", false, 0);
    }
    else if (!strncmp(cmd, "settings", 8) || !strncmp(cmd, "fate", 4) || !strncmp(cmd, "panel", 5)) { window_show(); const char *t = strchr(cmd, ' '); open_panel(t ? t + 1 : NULL); }
    else if (!strncmp(cmd, "guides", 6) || !strncmp(cmd, "info", 4)) { window_show(); const char *d = strchr(cmd, ' '); open_info(d ? d + 1 : NULL); }
    else if (!strcmp(cmd, "continue")) { window_show(); show_menu("main", false, 0); show_continue(); }
    else if (!strncmp(cmd, "alert", 5)) { window_show(); free(S.alert); S.alert = strdup(cmd[5] ? cmd + 6 : "Red alert"); S.alert_presses = 0; S.dirty = true; event("alert"); }
    else if (!strcmp(cmd, "reload")) S.reload_pending = true;   /* at the start of the next frame: nothing is using rows then */
    else if (!strcmp(cmd, "hide")) { if (S.shown) leave("hide"); }   /* hide (not close), even when not in the background */
    else if (!strcmp(cmd, "quit")) S.quit = true;                /* really stop, even in the background */
    else if (!strcmp(cmd, "flip")) yinyang_flip();               /* the Lantern desktop's Super+i */
}

/* the look changed: show the open screen again in the new look */
void restyle(void) {
    if (S.mode == M_MENU) show_menu(S.menu_name, false, S.sel);
    if (S.mode == M_PANEL) page_change(false, false);
    S.dirty = true;
}

/* ------------------------------------------------------------------ each frame: update */
static void tick(void) {
    double t = now();
    /* commands that finished */
    Ev *q = take_events();
    while (q) {
        Ev *n = q->next;
        if (q->gen >= 0 && q->gen != S.gen && q->kind != E_PICTURE) { free(q->out); free(q); q = n; continue; }   /* for rows that are gone */
        if (q->kind == E_CMD) effect(q->out, NULL);              /* words from outside: any WHAT (effects.c) */
        else if (q->kind == E_WATCH) watch_done(q->idx, q->ok, q->out);
        else if (q->kind == E_PICTURE) picture_done(q->ok, q->out);
        else if (q->kind == E_DETAILS) { Row *r = row_by_idx(q->idx); if (r) got_details(r, q->ok, q->out); }
        else if (q->kind == E_ROWS) got_rows(q->idx, q->ok, q->out);
        else if (q->kind == E_CORNER && q->idx < S.conf->ncorners && q->idx < 8) {   /* idx: the corner line */
            S.corner_busy[q->idx] = false;
            if (q->ok) { char one[128] = ""; sscanf(q->out, "%127[^\n]", one); snprintf(S.corner_text[S.conf->corners[q->idx].corner], 128, "%s", one); }
            S.dirty = true;
        }
        else { Row *r = row_by_idx(q->idx); if (r) { if (q->kind == E_VALUE) got_value(r, q->ok, q->out); else applied(r, q->ok, q->out); } }
        free(q->out); free(q); q = n;
    }
    /* lantern.conf saved (or reload asked for): read it again and redraw */
    static double last_check;
    if (S.reload_pending || t - last_check > 0.5) {
        last_check = t;
        if (S.reload_pending || changed()) {
            S.reload_pending = false;
            char old[48][128]; memcpy(old, S.conf->look, sizeof old);
            load();
            if (S.tab >= S.ntabs) S.tab = 0;
            if (memcmp(old, S.conf->look, sizeof old)) { apply_look(); restyle(); }
            else if (S.mode == M_PANEL) page_change(false, false);
            snprintf(S.footer, sizeof S.footer, "lantern.conf changed: Lantern redrew itself");
        }
    }
    /* rows and pages that read themselves again every so often; the corners */
    static double live_next;
    if (S.shown && S.mode == M_PANEL && cur_page() && cur_page()->rows_cmd && cur_page()->every > 0 && t > live_next) { live_next = t + cur_page()->every; load_live_page(cur_page()); }
    details_tick();
    effects_tick();
    static double pic_next;                                   /* a script picture, every picture_every seconds */
    const char *pe = L("picture_every");
    if (strcmp(pe, "never") && S.shown && S.mode == M_MENU && t > pic_next) { if (pic_next) picture_refresh(); pic_next = t + atoi(pe); }
    if (S.toast[0] && S.shown && !S.toast_until) { S.toast_until = t + 5; S.dirty = true; }      /* waited for the menu */
    if (S.toast[0] && S.toast_until && t > S.toast_until) { S.toast[0] = 0; S.dirty = true; }
    if (S.shown && S.mode == M_PANEL) { Page *p = cur_page(); for (int i = 0; p && i < p->nrows; i++) { Live *lv = live(&p->rows[i]); if (p->rows[i].every > 0 && lv->next_read > 0 && t >= lv->next_read && !lv->reading) read_row(&p->rows[i]); } }
    for (int c = 0; c < S.conf->ncorners && c < 8; c++) {
        Corner *cn = &S.conf->corners[c];
        if (t >= S.corner_next[c] && !S.corner_busy[c]) {
            S.corner_next[c] = t + (cn->every > 0 ? cn->every : 3600); S.corner_busy[c] = true;
            job(E_CORNER, c, cn->cmd, false, false, 8, NULL);
        }
    }
    /* a long label is sliding: paint again, 30 times a second */
    static double last_slide;
    if (S.scrolling && t - last_slide > 1.0 / 30) { last_slide = t; S.dirty = true; }
    /* tests: what the last picture said */
    char ask[400], ans[400]; const char *rd = runtime_dir();
    snprintf(ask, sizeof ask, "%s/lantern-menu-dump-now", rd ? rd : "/nonexistent");
    snprintf(ans, sizeof ans, "%s/lantern-menu-drawn.txt", rd ? rd : "/nonexistent");
    if (rd && access(ask, F_OK) == 0) {                       /* in the private runtime folder, not /tmp */
        unlink(ask);
        FILE *f = fopen(ans, "w");
        if (f) { fputs(drawn_text(), f); fclose(f); }
    }
    /* a red alert from a file */
    const char *af = getenv("LANTERN_ALERT_FILE");
    static double alert_check;
    if (af && *af && !S.alert && t > alert_check) {
        alert_check = t + 1;
        FILE *f = fopen(af, "r");
        if (f) { char a[300] = ""; if (fgets(a, sizeof a, f)) a[strcspn(a, "\n")] = 0; fclose(f);
                 if (*a) { S.alert = strdup(a); S.alert_presses = 0; S.dirty = true; window_show(); } }
    }
    /* idle: the words blow away */
    const char *idle = L("idle");
    if (strcmp(idle, "never") && !S.idle && S.mode == M_MENU && t - S.last_key > atoi(idle) * 60) { S.erase_goal = 1; S.idle = true; }
    /* leaving: once the words have scattered, run what was chosen, then close */
    double fly = fmin(1, (t - S.fly_t0) / S.fly_len);
    if (S.leaving && (fly >= 1 || !S.sandy)) {
        S.leaving = false;
        if (!strncmp(S.after, "lantern ", 8)) free(ask_lantern(S.after + 8));   /* e.g. focus ID: the desktop switches */
        if (!strcmp(S.after, "hide")) window_hide(); else window_done();   /* first, so what runs next can take the screen */
        if (!strncmp(S.after, "run ", 4)) launch(S.after + 4);
    }
    /* fades between the sand and the sharp picture */
    S.erase += (S.erase_goal - S.erase) * (S.erase_goal > 0 ? 0.012f : 0.05f);
    if (!(S.mode == M_PANEL && S.trans && t < S.crisp_wait)) {
        S.crisp_alpha += (S.crisp_goal - S.crisp_alpha) * 0.25f;
        S.sand_alpha += (S.sand_goal - S.sand_alpha) * 0.25f;
    }
    if (S.alert) S.crisp_alpha = 1;
    if (S.mode == M_MENU) S.sand_alpha += (1 - S.sand_alpha) * 0.25f;
    if (S.mode == M_READ) { S.crisp_alpha += (1 - S.crisp_alpha) * 0.25f; S.sand_alpha *= 0.75f; }
    cursor_follow();
    S.light = yinyang_light();
}

/* ------------------------------------------------------------------ each frame: draw */
static void render(void) {
    if (S.dirty) {
        unsigned char *img = S.alert ? alert_picture() : S.mode == M_PANEL ? panel_picture() : S.mode == M_READ ? read_picture() : menu_picture();
        toast_paint(img);
        if (S.plain) plain_upload(img); else sand_upload(img);
        S.dirty = false;
    }
    if (S.plain) plain_render(); else sand_render();
}
static void present(void) { if (S.plain) SDL_RenderPresent(S.ren); else SDL_GL_SwapWindow(S.win); }

/* AUTO: if frames keep coming slower than 60% of the smoothness setting, use less sand (high → light → none) */
static void watch_speed(void) {
    static double from; static int frames;
    if (S.plain || !S.sandy || strcmp(L("animations"), "auto") || S.slow_steps >= 2 || now() - S.t0 < 3) { from = 0; return; }
    if (!from) { from = now(); frames = 0; return; }
    frames++;
    double took = now() - from;
    if (took < 3) return;
    if (frames / took < S.fps * 0.6) {
        S.slow_steps++;
        fprintf(stderr, "lantern-menu: frames were slow (%.0f a second), so less sand\n", frames / took);
        apply_look(); restyle();
    }
    from = 0;
}

/* sand if the graphics chip offers OpenGL ES 3.0 (and PLAIN isn't asked for), else PLAIN */
static bool open_window(void) {
    const char *env = getenv("LANTERN_DRAW");
    bool want_plain = (env && !strcmp(env, "plain")) || !strcmp(L("drawing"), "plain");
    if (!want_plain) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        S.win = SDL_CreateWindow("Lantern", S.W, S.H, SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS | (S.start_hidden ? SDL_WINDOW_HIDDEN : 0));
        if (S.win && (S.gl = SDL_GL_CreateContext(S.win))) {
            SDL_GL_SetSwapInterval(1);
            return sand_init();
        }
        fprintf(stderr, "lantern-menu: no OpenGL ES 3.0 (%s), so drawing plain\n", SDL_GetError());
        if (S.win) SDL_DestroyWindow(S.win);
    }
    S.plain = true;
    S.win = SDL_CreateWindow("Lantern", S.W, S.H, SDL_WINDOW_BORDERLESS | (S.start_hidden ? SDL_WINDOW_HIDDEN : 0));
    if (!S.win) { fprintf(stderr, "lantern-menu: %s\n", SDL_GetError()); return false; }
    return plain_init();
}

/* ------------------------------------------------------------------ the command line */
/* argv[from..] as one line of words, cut to fit OUT */
static void join_words(char *out, size_t n, int argc, char **argv, int from) {
    size_t len = 0; out[0] = 0;
    for (int i = from; i < argc && len + 1 < n; i++)
        len += snprintf(out + len, n - len, "%s%s", i > from ? " " : "", argv[i]), len = len < n ? len : n - 1;
}

static Row *find_row(Conf *c, const char *name) {           /* NAME, or TAB / PAGE / NAME */
    char want[3][96] = { "", "", "" }; int n = 0;
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s", name);
    for (char *t = strtok(tmp, "/"); t && n < 3; t = strtok(NULL, "/")) { while (*t == ' ') t++; char *e = t + strlen(t); while (e > t && e[-1] == ' ') *--e = 0; snprintf(want[n++], 96, "%s", t); }
    for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
        Row *r = &c->tabs[t].pages[p].rows[i];
        const char *path[3] = { c->tabs[t].name, c->tabs[t].pages[p].name, r->label };
        bool ok = true; for (int k = 0; k < n; k++) if (strcasecmp(path[3 - n + k], want[k])) ok = false;
        if (ok) return r;
    }
    return NULL;
}

static int command_line(int argc, char **argv) {             /* returns -1 to go on and open the window */
    if (argc > 1 && (!strcmp(argv[1], "--check") || !strcmp(argv[1], "check"))) {
        Conf *c = conf_load(conf_path()); int pages = 0, rows = 0;
        for (int t = 0; t < c->ntabs; t++) { pages += c->tabs[t].npages; for (int p = 0; p < c->tabs[t].npages; p++) rows += c->tabs[t].pages[p].nrows; }
        printf("%d tabs, %d pages, %d rows, %d menus, from %d file(s)\n", c->ntabs, pages, rows, c->nmenus, c->nfiles);
        for (int i = 0; i < c->nerrors; i++) printf("  ✗ %s\n", c->errors[i]);
        if (!c->nerrors) printf("  ✓ no mistakes\n");
        return c->nerrors ? 1 : 0;
    }
    if (argc > 2 && (!strcmp(argv[1], "--get") || !strcmp(argv[1], "--set"))) {
        Conf *c = conf_load(conf_path()); Row *r = find_row(c, argv[2]);
        if (!r) { fprintf(stderr, "no row called %s\n", argv[2]); return 1; }
        char *out = NULL; bool ok;
        if (!strcmp(argv[1], "--get")) ok = r->read ? run_cmd(r->read, r->admin_read, false, r->timeout ? r->timeout : 8, NULL, &out) : (out = strdup("this row has no read command"), false);
        else { if (argc < 4 && r->kind != K_ACTION) { fprintf(stderr, "--set ROW VALUE\n"); return 2; }
               const char *cmd = r->kind == K_ACTION ? r->run : r->set;
               ok = run_cmd(cmd, r->admin, r->secret, r->timeout ? r->timeout : 60, argc > 3 ? argv[3] : "", &out); }
        if (out) { size_t n = strlen(out); while (n && out[n - 1] == '\n') out[--n] = 0; }
        printf("%s\n", out ? out : ""); return ok ? 0 : 1;
    }
    if (argc > 2 && !strcmp(argv[1], "--look")) {            /* one look setting: print it, or change it (a running menu redraws) */
        Conf *c = conf_load(conf_path());
        if (look_index(argv[2]) < 0) { fprintf(stderr, "no look setting called %s\n", argv[2]); return 1; }
        if (argc < 4) { const char *v = conf_look(c, argv[2]); printf("%s\n", v ? v : ""); return 0; }
        char why[256] = "";
        if (conf_check_look(argv[2], argv[3], why, sizeof why) != 0) { fprintf(stderr, "%s\n", why); return 1; }
        if (conf_write_look(conf_path(), argv[2], argv[3]) != 0) { fprintf(stderr, "couldn't write %s\n", conf_path()); return 1; }
        printf("%s = %s\n", argv[2], argv[3]); return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--send")) {             /* tell the running one */
        char msg[1024] = "";
        join_words(msg, sizeof msg, argc, argv, 2);
        if (daemon_send(*msg ? msg : "show")) return 0;
        fprintf(stderr, "lantern-menu isn't running in the background (start it with: lantern-menu --daemon)\n"); return 1;
    }
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        puts("lantern-menu: a sand menu and a settings manager, all from lantern.conf.\n"
             "  lantern-menu                      the menu\n"
             "  lantern-menu settings [TAB [/ PAGE]]  straight into Settings\n"
             "  lantern-menu power | guides | continue | alert TEXT\n"
             "  lantern-menu --daemon             stay running, hidden; running lantern-menu again shows it at once\n"
             "  lantern-menu --send WORDS         tell the running one: show, settings ..., hide, reload, quit\n"
             "  lantern-menu --check              every mistake in lantern.conf\n"
             "  lantern-menu --get ROW | --set ROW VALUE | --look KEY [VALUE]\n"
             "lantern.conf: $LANTERN_CONF, or ~/.config/shadow/lantern.conf (made from the starter file the first time)");
        return 0;
    }
    return -1;
}

/* ------------------------------------------------------------------ start, then the loop */
int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    char self[700]; snprintf(self, sizeof self, "%slantern-menu", base_dir()); setenv("LANTERN_SELF", self, 1);   /* for rows: */
    char adm[700]; snprintf(adm, sizeof adm, "%slantern-admin", base_dir());       /* this program, lantern-admin, */
    setenv("LANTERN_ADMIN", access("/usr/local/bin/lantern-admin", X_OK) == 0 ? "/usr/local/bin/lantern-admin" : adm, 1);
    setenv("LANTERN_CONF_PATH", conf_path(), 1);                                      /* and lantern.conf */
    int done = command_line(argc, argv);
    if (done >= 0) return done;
    int first = 1;
    if (argc > 1 && !strcmp(argv[1], "--daemon")) { S.daemon = true; first = 2; }
    S.start_hidden = S.daemon && !under_lantern();
    if (under_lantern()) S.daemon = true;                     /* on the Lantern desktop the menu never closes, only hides */
    char start[1024] = "";                                    /* lantern-menu settings SOUND / Output: what to open first */
    join_words(start, sizeof start, argc, argv, first);
    if (daemon_send(*start ? start : "show")) {               /* one is already running: it shows (or opens there) */
        if (S.daemon) fprintf(stderr, "lantern-menu is already running in the background\n");
        return 0;
    }

    srand((unsigned) time(NULL));
    pthread_mutex_init(&S.lock, NULL);
    load();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) { fprintf(stderr, "lantern-menu: %s\n", SDL_GetError()); return 1; }
    SDL_SetHint(SDL_HINT_APP_ID, "lantern-menu");
    const SDL_DisplayMode *dm = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
    S.W = dm && dm->w > 0 ? dm->w : 1280; S.H = dm && dm->h > 0 ? dm->h : 800;
    if (getenv("LANTERN_SIZE")) sscanf(getenv("LANTERN_SIZE"), "%dx%d", &S.W, &S.H);
    if (!open_window()) return 1;
    SDL_StartTextInput(S.win);
    S.crisp = calloc((size_t) S.W * S.H, 4);
    S.t0 = now(); S.fly_len = 1; S.pulse_t0 = -99; S.last_key = now(); S.light = 1;
    S.lamp[0] = 0.1f; S.lamp[1] = 0.4f;
    apply_look();
    daemon_listen();
    S.shown = !S.start_hidden;                                  /* in the background it starts hidden */
    show_menu("main", !strcmp(L("waking"), "gather"), 0);
    if (*start) command(start);
    event("start");

    const char *shot = getenv("LANTERN_SHOT");                /* tests: draw for a while, save a picture, quit */
    double shot_at = shot ? now() + atof(getenv("LANTERN_SHOT_AFTER") ? getenv("LANTERN_SHOT_AFTER") : "4") : 0;
    while (!S.quit) {
        double t0 = now();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) S.quit = true;
            else if (e.type == SDL_EVENT_KEY_DOWN) {
                Page *p = cur_page();
                bool typing = (S.mode == M_PANEL && S.focus_rows && p && p->nrows && live(&p->rows[S.row])->buf) || (S.mode == M_READ && S.typing_query);
                if (!typing || e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_ESCAPE || e.key.key == SDLK_BACKSPACE) key(e.key.key);
            } else if (e.type == SDL_EVENT_MOUSE_MOTION) mouse_move(e.motion.x, e.motion.y);
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) mouse_click(e.button.x, e.button.y, e.button.button);
            else if (e.type == SDL_EVENT_MOUSE_WHEEL) mouse_wheel(e.wheel.y);
            else if (e.type == SDL_EVENT_TEXT_INPUT && S.mode == M_READ && S.typing_query) {
                if (strlen(S.query) + strlen(e.text.text) < sizeof S.query - 1) { strcat(S.query, e.text.text); info_list(); info_load(); S.dirty = true; }
            } else if (e.type == SDL_EVENT_TEXT_INPUT) {
                Page *p = cur_page();
                if (S.mode == M_PANEL && S.focus_rows && p && p->nrows) {
                    Live *lv = live(&p->rows[S.row]);
                    if (lv->buf && strlen(lv->buf) < 400) { char *n = malloc(strlen(lv->buf) + strlen(e.text.text) + 1); strcpy(n, lv->buf); strcat(n, e.text.text); free(lv->buf); lv->buf = n; S.dirty = true; }
                }
            }
        }
        tick();
        if (!S.shown && !S.alert) { SDL_WaitEventTimeout(NULL, 250); continue; }   /* hidden: sleep until told something */
        render();
        if (shot && now() >= shot_at) {
            if (S.plain) plain_shot(shot); else sand_shot(shot);
            const char *next = getenv("LANTERN_SHOT_THEN");      /* e.g. "settings SOUND" for a second picture */
            if (next && *next) { command(next); setenv("LANTERN_SHOT_THEN", "", 1); char *s2 = malloc(strlen(shot) + 3); sprintf(s2, "%s.2", shot); shot = s2; shot_at = now() + 3; }
            else S.quit = true;
        }
        present();
        watch_speed();
        double rest = 1.0 / S.fps - (now() - t0);
        if (rest > 0) SDL_Delay((Uint32) (rest * 1000));
    }
    if (S.gl) SDL_GL_DestroyContext(S.gl);
    if (S.ren) SDL_DestroyRenderer(S.ren);
    SDL_DestroyWindow(S.win); SDL_Quit();
    return 0;
}
