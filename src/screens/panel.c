/* screens/panel.c: FATE, the settings panel. Two halves:
 *   the tabs: built from lantern.conf, plus MIMIC (the look, always there) and MISTAKES (when the file has some)
 *   the panel: tabs along the top, a tab's pages on the left, a page's rows on the right, help at the bottom.
 * A row never runs anything itself: it asks commands.c, and the answer comes back to got_value / applied. */
#include "state.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------------ the tabs: the file's, MIMIC, MISTAKES */
static void free_live(void) {
    for (int i = 0; i < S.nlives; i++) { free(S.lives[i].value); free(S.lives[i].pick); free(S.lives[i].msg); free(S.lives[i].buf); }
    free(S.lives); S.lives = NULL; S.nlives = 0;
}
static void add_row(Page *p, int kind, const char *label, const char *help, const char *look_key) {
    p->rows = realloc(p->rows, sizeof *p->rows * (p->nrows + 1));
    Row *r = &p->rows[p->nrows++]; memset(r, 0, sizeof *r);
    r->kind = kind; snprintf(r->label, sizeof r->label, "%s", label); r->help = help ? strdup(help) : NULL; r->look_key = look_key;
    strcpy(r->where, "built in");
}
static void build_tabs(void) {
    static const char *groups[][12] = {
        { "Face and colour", "face", "night_light", "red_alert", "void", "shade", "mist", "text", "pale", NULL },
        { "Animations", "drawing", "animations", "drift", "dust", "transitions", "transition_speed", "smoothness", "waking", "idle", "idle_screen", NULL },
        { "Cursor", "lamp", "lamp_size", "lamp_glow", "lamp_speed", "ring", "shine", "diamond", NULL },
        { "Text", "font", "font_size", NULL },
        { "Start picture", "picture", NULL },
        { "Keys", "back_key", "close_key", NULL },
        { "Sounds", "sounds", "sound_volume", NULL },
    };
    /* (the MIMIC and MISTAKES tabs are rebuilt each time) */
    for (int p = 0; p < S.mimic.npages; p++) { for (int i = 0; i < S.mimic.pages[p].nrows; i++) free(S.mimic.pages[p].rows[i].help); free(S.mimic.pages[p].rows); }
    free(S.mimic.pages); memset(&S.mimic, 0, sizeof S.mimic);
    for (int p = 0; p < S.mistakes.npages; p++) { for (int i = 0; i < S.mistakes.pages[p].nrows; i++) free(S.mistakes.pages[p].rows[i].help); free(S.mistakes.pages[p].rows); }
    free(S.mistakes.pages); memset(&S.mistakes, 0, sizeof S.mistakes);
    strcpy(S.mimic.name, "MIMIC"); S.mimic.builtin = true;
    int ng = sizeof groups / sizeof groups[0];
    S.mimic.pages = calloc(ng, sizeof *S.mimic.pages); S.mimic.npages = ng;
    for (int g = 0; g < ng; g++) {
        Page *p = &S.mimic.pages[g];
        snprintf(p->name, sizeof p->name, "%s", groups[g][0]);
        snprintf(p->about, sizeof p->about, "Lantern's own look. Saved in lantern.conf under `look`.");
        for (int k = 1; groups[g][k]; k++) {
            int li = look_index(groups[g][k]);
            add_row(p, look_free(groups[g][k]) ? K_TEXT : K_CHOICE, LOOK[li].label, LOOK[li].help, LOOK[li].key);
            Row *r = &p->rows[p->nrows - 1];
            for (int c = 0; c < 12 && LOOK[li].choices[c]; c++) snprintf(r->choices[r->nch++], 48, "%s", LOOK[li].choices[c]);
        }
    }
    if (S.conf->nerrors) {
        strcpy(S.mistakes.name, "MISTAKES"); S.mistakes.builtin = true;
        S.mistakes.pages = calloc(1, sizeof *S.mistakes.pages); S.mistakes.npages = 1;
        Page *p = &S.mistakes.pages[0];
        strcpy(p->name, "In lantern.conf");
        snprintf(p->about, sizeof p->about, "Fix these in lantern.conf. Everything else still works.");
        for (int i = 0; i < S.conf->nerrors; i++) {
            char where[96]; snprintf(where, sizeof where, "%.95s", S.conf->errors[i]);
            char *colon = strstr(where, ": "); if (colon) *colon = 0;
            add_row(p, K_ERROR, where, colon ? S.conf->errors[i] + (colon - where) + 2 : S.conf->errors[i], NULL);
        }
    }
    free(S.tabs);
    /* the file's own MIMIC tab (if it has one) gets the built-in look pages after its own */
    static Page *merged; free(merged); merged = NULL;
    int own = -1;
    for (int i = 0; i < S.conf->ntabs; i++) if (!strcasecmp(S.conf->tabs[i].name, "MIMIC")) own = i;
    S.ntabs = S.conf->ntabs + (own < 0 ? 1 : 0) + (S.conf->nerrors ? 1 : 0);
    S.tabs = calloc(S.ntabs, sizeof *S.tabs);
    int k = 0;
    if (own >= 0) {
        Tab *f = &S.conf->tabs[own];
        merged = calloc(f->npages + S.mimic.npages, sizeof *merged);
        memcpy(merged, f->pages, sizeof *merged * f->npages);
        memcpy(merged + f->npages, S.mimic.pages, sizeof *merged * S.mimic.npages);
        for (int i = 0; i < S.conf->ntabs; i++) {
            S.tabs[k] = S.conf->tabs[i];
            if (i == own) { S.tabs[k].pages = merged; S.tabs[k].npages = f->npages + S.mimic.npages; }
            k++;
        }
    } else {
        int at = S.conf->ntabs;                               /* MIMIC goes after WEAVE, or at the end */
        for (int i = 0; i < S.conf->ntabs; i++) if (!strcasecmp(S.conf->tabs[i].name, "WEAVE")) at = i + 1;
        for (int i = 0; i < S.conf->ntabs; i++) { if (i == at) S.tabs[k++] = S.mimic; S.tabs[k++] = S.conf->tabs[i]; }
        if (at == S.conf->ntabs) S.tabs[k++] = S.mimic;
    }
    if (S.conf->nerrors) S.tabs[k++] = S.mistakes;
    /* every row gets its live state */
    free_live();
    int n = 0;
    for (int t = 0; t < S.ntabs; t++) for (int p = 0; p < S.tabs[t].npages; p++) for (int i = 0; i < S.tabs[t].pages[p].nrows; i++) S.tabs[t].pages[p].rows[i].idx = n++;
    S.lives = calloc(n ? n : 1, sizeof *S.lives); S.nlives = n;
}

void load(void) {
    snprintf(S.path, sizeof S.path, "%s", conf_path());
    struct stat st;
    if (stat(S.path, &st) != 0) {                             /* first start: the starter file */
        char mine[600]; snprintf(mine, sizeof mine, "%slantern.conf", base_dir());     /* the one next to the program */
        const char *starters[] = { mine, "/usr/local/share/lantern-menu/lantern.conf", "/usr/share/lantern-menu/lantern.conf", NULL };
        char dir[512]; snprintf(dir, sizeof dir, "%s", S.path); char *sl = strrchr(dir, '/');
        if (sl) { *sl = 0; char cmd[1200]; snprintf(cmd, sizeof cmd, "mkdir -p '%s'", dir); if (system(cmd)) {} }
        for (int i = 0; starters[i]; i++) if (access(starters[i], R_OK) == 0) {
            char cmd[1200]; snprintf(cmd, sizeof cmd, "cp '%s' '%s'", starters[i], S.path); if (system(cmd)) {} break;
        }
    }
    Conf *old = S.conf;
    S.conf = conf_load(S.path);
    for (int i = 0; i < 16; i++) S.mtimes[i] = 0;
    for (int i = 0; i < S.conf->nfiles; i++) if (stat(S.conf->files[i], &st) == 0) S.mtimes[i] = st.st_mtime;
    build_tabs();
    conf_free(old);
}

bool changed(void) {
    struct stat st;
    if (!S.conf->nfiles) return stat(S.path, &st) == 0;
    for (int i = 0; i < S.conf->nfiles; i++) if (stat(S.conf->files[i], &st) != 0 || st.st_mtime != S.mtimes[i]) return true;
    return false;
}

/* ------------------------------------------------------------------ the panel */
Tab *cur_tab(void) { return &S.tabs[S.tab % S.ntabs]; }
Page *cur_page(void) { Tab *t = cur_tab(); return t->npages ? &t->pages[S.page % t->npages] : NULL; }
Live *live(Row *r) { return &S.lives[r->idx]; }
void setstr(char **p, const char *v) { free(*p); *p = v ? strdup(v) : NULL; }

void read_row(Row *r) {
    Live *lv = live(r);
    if (r->look_key) { setstr(&lv->value, L(r->look_key)); if (!lv->touched) setstr(&lv->pick, lv->value); return; }
    if (!r->read || lv->reading) return;
    lv->reading = true;
    job(E_VALUE, r->idx, r->read, r->admin, false, 8, NULL);
}
/* a live page: its rows come from a command (lines: KIND|label|value|action|help; KIND row, ask, secret, sure, text) */
void load_live_page(Page *p) {
    if (!p->rows_cmd) return;
    for (int t = 0; t < S.ntabs; t++) for (int k = 0; k < S.tabs[t].npages; k++) if (&S.tabs[t].pages[k] == p)
        job(E_ROWS, t * 1000 + k, p->rows_cmd, false, false, 15, NULL);
}
void got_rows(int code, bool ok, char *out) {
    int t = code / 1000, k = code % 1000;
    if (t >= S.ntabs || k >= S.tabs[t].npages) return;
    Page *p = &S.tabs[t].pages[k];
    for (int i = 0; i < p->nrows; i++) { free(p->rows[i].help); free(p->rows[i].value0); }
    free(p->rows); p->rows = NULL; p->nrows = 0;
    if (!ok) {
        p->rows = calloc(1, sizeof *p->rows); p->nrows = 1;
        Row *r = &p->rows[0]; r->kind = K_ERROR; snprintf(r->label, sizeof r->label, "This page couldn't load"); r->help = strdup(out);
    } else for (char *save = NULL, *l = strtok_r(out, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
        char *f[5] = { 0 }; int n = 0; f[n++] = l;
        for (char *c = l; *c && n < 5; c++) if (*c == '|') { *c = 0; f[n++] = c + 1; }
        if (n < 2) continue;
        p->rows = realloc(p->rows, sizeof *p->rows * (p->nrows + 1));
        Row *r = &p->rows[p->nrows++]; memset(r, 0, sizeof *r);
        const char *kind = f[0];
        r->kind = !strcmp(kind, "text") ? K_SHOW : (!strcmp(kind, "ask") || !strcmp(kind, "secret")) ? K_TEXT : K_ACTION;
        r->secret = !strcmp(kind, "secret");
        snprintf(r->label, sizeof r->label, "%s", f[1]);
        r->value0 = strdup(n > 2 ? f[2] : "");
        snprintf(r->action, sizeof r->action, "%s", n > 3 ? f[3] : "");
        r->help = n > 4 && *f[4] ? strdup(f[4]) : NULL;
        if (r->kind == K_ACTION && !*r->action) r->kind = K_SHOW;
    }
    /* their live states: new ones at the end */
    for (int i = 0; i < p->nrows; i++) {
        S.lives = realloc(S.lives, sizeof *S.lives * (S.nlives + 1));
        memset(&S.lives[S.nlives], 0, sizeof *S.lives);
        p->rows[i].idx = S.nlives++;
        S.lives[p->rows[i].idx].value = strdup(p->rows[i].value0);
    }
    p->loaded = true;
    if (cur_page() == p && S.row >= p->nrows) S.row = p->nrows ? p->nrows - 1 : 0;
    S.dirty = true;
}
static void refresh_page(void) {
    Page *p = cur_page();
    if (p && p->rows_cmd) { load_live_page(p); return; }
    for (int i = 0; p && i < p->nrows; i++) read_row(&p->rows[i]);
}

Row *row_by_idx(int idx) {
    for (int t = 0; t < S.ntabs; t++) for (int p = 0; p < S.tabs[t].npages; p++) for (int i = 0; i < S.tabs[t].pages[p].nrows; i++)
        if (S.tabs[t].pages[p].rows[i].idx == idx) return &S.tabs[t].pages[p].rows[i];
    return NULL;
}
void page_change(bool first, bool tab) {
    refresh_page();
    unsigned char *img = panel_picture();
    if (S.trans && (S.trans_mode == 2 || first || tab)) {      /* "tabs": sand only into FATE and between tabs */
        int w = S.W / 2, h = S.H / 2;
        float *g = malloc(sizeof *g * w * h);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            unsigned char *p = &img[((y * 2) * S.W + x * 2) * 4];
            float v = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f * p[3] / 255.0f;
            g[y * w + x] = S.ink ? (p[3] ? 1 - v : 0) : v;
        }
        float *to = malloc(sizeof *to * (N_WORDS + N_PIC) * 3);
        homes(g, w, h, N_WORDS + N_PIC, to);
        float *from = malloc(sizeof *from * (N_WORDS + N_PIC) * 3);
        memcpy(from, (!first && S.panel_homes) ? S.panel_homes : S.grains_cur, sizeof *from * (N_WORDS + N_PIC) * 3);
        if (!S.panel_homes) S.panel_homes = malloc(sizeof *to * (N_WORDS + N_PIC) * 3);
        memcpy(S.panel_homes, to, sizeof *to * (N_WORDS + N_PIC) * 3);
        load_grains(from, to, S.trans_len * (first ? 1.6 : 1.0), 0.4f, 2.0f);
        S.sand_alpha = 1; S.sand_goal = 0; S.crisp_alpha = 0; S.crisp_goal = 1;
        S.crisp_wait = S.fly_t0 + S.fly_len * 0.85;
        free(g); free(to); free(from);
    } else { S.sand_goal = 0; S.crisp_goal = 1; S.crisp_wait = 0; }
    S.dirty = true;
}

static void go_link(const char *to) {
    char t[128] = "", p[128] = "";
    const char *sl = strchr(to, '/');
    if (sl) { snprintf(t, sizeof t, "%.*s", (int) (sl - to), to); snprintf(p, sizeof p, "%s", sl + 1); } else snprintf(t, sizeof t, "%s", to);
    char *a = t, *b = p;
    while (isspace((unsigned char) *a)) a++;
    for (char *e = a + strlen(a); e > a && isspace((unsigned char) e[-1]);) *--e = 0;
    while (isspace((unsigned char) *b)) b++;
    for (char *e = b + strlen(b); e > b && isspace((unsigned char) e[-1]);) *--e = 0;
    for (int i = 0; i < S.ntabs; i++) if (!strcasecmp(S.tabs[i].name, a)) {
        S.tab = i; S.page = 0; S.row = 0; S.focus_rows = false;
        if (*b) for (int j = 0; j < S.tabs[i].npages; j++) if (!strcasecmp(S.tabs[i].pages[j].name, b)) { S.page = j; S.focus_rows = true; }
        return;
    }
}

void open_panel(const char *target) {
    S.mode = M_PANEL;
    if (target && *target) go_link(target);
    page_change(true, true);
}

static void value_out(Row *r, Live *lv, char *buf, int n) {
    if (r->kind == K_SLIDER && lv->pick) { double v = atof(lv->pick); if (v == floor(v)) snprintf(buf, n, "%.0f", v); else snprintf(buf, n, "%g", v); }
    else snprintf(buf, n, "%s", lv->pick ? lv->pick : "");
}

void apply_row(Row *r) {
    Live *lv = live(r);
    S.pulse_t0 = now(); sound("choose");
    if (r->look_key) {
        char why[256];
        if (conf_check_look(r->look_key, lv->pick ? lv->pick : "", why, sizeof why)) { setstr(&lv->msg, why); lv->err = true; }
        else if (conf_write_look(S.path, r->look_key, lv->pick)) { setstr(&lv->msg, "couldn't write lantern.conf"); lv->err = true; }
        else { char m[300]; snprintf(m, sizeof m, "✓ %s: %s", r->label, lv->pick); setstr(&lv->msg, m); lv->err = false; }
        lv->touched = false; S.dirty = true;
        return;
    }
    if (r->kind == K_LINK) { int was = S.tab; go_link(r->to); page_change(false, S.tab != was); return; }
    Page *pg = cur_page();
    if (pg && pg->rows_cmd && pg->do_cmd) {               /* a live page's row: `do` with {action}; typed text as $PANEL_INPUT */
        char *cmd = fill(pg->do_cmd, r->action, false);
        char full[2048]; const char *typed = lv->pick && r->kind == K_TEXT ? lv->pick : "";
        snprintf(full, sizeof full, "PANEL_INPUT=\"$FATE_VALUE\" %s", cmd);
        setstr(&lv->msg, "…"); lv->err = false;
        job(E_APPLIED, r->idx, full, false, false, 120, typed);
        free(cmd); S.dirty = true;
        return;
    }
    char v[512]; value_out(r, lv, v, sizeof v);
    const char *cmd = r->kind == K_ACTION ? r->run : r->set;           /* {value} is filled in by run_cmd */
    setstr(&lv->msg, "…"); lv->err = false;
    job(E_APPLIED, r->idx, cmd, r->admin, r->secret, 60, v);
    S.dirty = true;
}

void got_value(Row *r, bool ok, char *out) {
    Live *lv = live(r);
    lv->reading = false;
    lv->next_read = r->every > 0 ? now() + r->every : 0;
    if (!ok) { setstr(&lv->value, NULL); setstr(&lv->msg, out); lv->err = true; S.dirty = true; return; }
    char first[512] = ""; sscanf(out, "%511[^\n]", first);
    char *v = NULL;
    if (r->kind == K_SHOW) {                                  /* the whole output on one line */
        char one[512]; size_t k = 0; bool sp = false;
        for (char *p = out; *p && k < sizeof one - 1; p++) { if (isspace((unsigned char) *p)) { if (!sp && k) one[k++] = ' '; sp = true; } else { one[k++] = *p; sp = false; } }
        while (k && one[k - 1] == ' ') k--;
        one[k] = 0; v = strdup(one);
    } else if (r->kind == K_TOGGLE) {
        v = strdup(is_on(first) ? r->choices[0] : r->choices[1]);
        for (int i = 0; i < r->nch; i++) if (!strcasecmp(first, r->choices[i])) { free(v); v = strdup(r->choices[i]); }
    } else if (r->kind == K_SLIDER) {
        double d; if (number(first, &d)) { char b[64]; snprintf(b, sizeof b, "%g", d); v = strdup(b); }
    } else if (r->kind == K_CHOICE) {
        for (int i = 0; i < r->nch; i++) if (!strcasecmp(first, r->choices[i])) v = strdup(r->choices[i]);
        double d, best = 1e18;
        if (!v && number(first, &d)) for (int i = 0; i < r->nch; i++) { double c; if (number(r->choices[i], &c) && fabs(c - d) < best) { best = fabs(c - d); free(v); v = strdup(r->choices[i]); } }
        if (!v) v = strdup(first);
    } else v = strdup(first);
    free(lv->value); lv->value = v;
    if (!lv->touched) setstr(&lv->pick, v);
    if (lv->err && !lv->keep) { setstr(&lv->msg, NULL); lv->err = false; }
    S.dirty = true;
}

void applied(Row *r, bool ok, char *out) {
    Live *lv = live(r);
    lv->touched = false;
    if (ok) {
        char *e = out + strlen(out); while (e > out && (e[-1] == '\n' || e[-1] == ' ')) *--e = 0;
        char *l = strrchr(out, '\n'); const char *last = l ? l + 1 : out;
        char m[400], v[256]; value_out(r, lv, v, sizeof v);
        if (*last) snprintf(m, sizeof m, "✓ %s", last); else if (r->kind == K_ACTION) snprintf(m, sizeof m, "✓ %s", r->label); else snprintf(m, sizeof m, "✓ %s: %s", r->label, v);
        setstr(&lv->msg, m); lv->err = false;
    } else { setstr(&lv->msg, *out ? out : "it didn't work"); lv->err = true; }
    lv->keep = true;
    Page *pg = cur_page();
    if (pg && pg->rows_cmd) {                                 /* a live page shows what it says now */
        char *m = lv->msg ? strdup(lv->msg) : NULL; bool e = lv->err; int keep_row = S.row;
        load_live_page(pg);
        snprintf(S.footer, sizeof S.footer, "%.250s", m ? m : ""); (void) e; free(m); S.row = keep_row;
    } else read_row(r);
    S.dirty = true;
}

/* the sharp panel: the old Golem's Control Panel layout */
unsigned char *panel_picture(void) {
    int W = S.W, H = S.H;
    drawn_reset();
    memset(S.crisp, 0, (size_t) W * H * 4);
    float base = ui_px();
    float f = base, fs = base * 0.8f, ft = base * 1.15f;
    int LH = (int) (base * 2.1f), M = (int) (W * 0.06f);
    draw_text(S.crisp, NULL, W, H, M, H * 0.06f, "LANTERN · FATE", S.t_mist, fs, 'l', 1);
    float x = M;
    for (int t = 0; t < S.ntabs; t++) {
        bool on = t == S.tab % S.ntabs;
        RGB c = !strcmp(S.tabs[t].name, "MISTAKES") ? S.red : on ? S.t_pale : S.t_mist;
        float x1 = draw_text(S.crisp, NULL, W, H, x, H * 0.11f, S.tabs[t].name, c, ft, 'l', 1);
        if (on) rect((int) x, (int) (H * 0.11f + ft * 0.55f), (int) x1, (int) (H * 0.11f + ft * 0.55f) + 2, S.t_pale);
        hit_add(H_TAB, t, 0, x - LH * 0.5f, H * 0.11f - ft, x1 + LH * 0.5f, H * 0.11f + ft);
        x = x1 + LH * 1.1f;
    }
    draw_text(S.crisp, NULL, W, H, W - M, H * 0.11f, "Q ‹    › E", S.t_mist, fs, 'r', 1);
    int y0 = (int) (H * 0.2f), LX = M, RX = M + (int) (W * 0.2f), VX = M + (int) (W * 0.5f);
    Tab *tab = cur_tab();
    int vis = (int) (H * 0.6f) / LH; if (vis < 3) vis = 3;
    int ptop = S.page - vis + 1 > 0 ? S.page - vis + 1 : 0;
    for (int i = ptop; i < tab->npages && i < ptop + vis; i++) {
        int y = y0 + (i - ptop) * LH; bool on = i == S.page;
        if (on && !S.focus_rows) rect(LX - 10, y - LH / 2 + 2, RX - 30, y + LH / 2 - 2, S.t_shade);
        hit_add(H_PAGE, i, 0, LX - 10, y - LH / 2, RX - 30, y + LH / 2);
        text_fit(LX + (on ? 22 : 0), y, tab->pages[i].name, on ? S.t_pale : S.t_mist, f, RX - 34 - (LX + (on ? 22 : 0)), on && !S.focus_rows);
        if (on && S.diamond) diamond(S.crisp, NULL, W, H, LX + 6, y, f * 0.22f, S.t_pale);
    }
    Page *page = cur_page();
    const char *help = NULL; bool help_err = false;
    if (page) {
        if (S.row >= page->nrows) S.row = page->nrows ? page->nrows - 1 : 0;
        int top = S.row - vis + 1 > 0 ? S.row - vis + 1 : 0;
        for (int i = top; i < page->nrows && i < top + vis; i++) {
            Row *r = &page->rows[i]; Live *lv = live(r);
            int y = y0 + (i - top) * LH; bool on = i == S.row && S.focus_rows;
            hit_add(H_ROW, i, 0, RX - 14, y - LH / 2, W - M + 10, y + LH / 2);
            if (on) { rect(RX - 14, y - LH / 2 + 2, W - M + 10, y + LH / 2 - 2, S.t_shade); draw_text(S.crisp, NULL, W, H, RX - 4, y, "›", S.t_pale, f, 'l', 1); }
            RGB lc = r->kind == K_ERROR ? S.red : on ? S.t_pale : r->kind == K_SHOW ? S.t_mist : S.t_text;
            text_fit(RX + 14, y, r->label, lc, f, VX - 24 - (RX + 14), on);
            /* the value, on the row itself */
            RGB vc = on ? S.t_pale : S.t_text;
            if (lv->buf) {
                char shown[600]; if (r->secret) { size_t k = 0; for (const char *p = lv->buf; *p && k < 590; p++) if ((*p & 0xC0) != 0x80) { memcpy(shown + k, "•", 3); k += 3; } shown[k] = 0; } else snprintf(shown, sizeof shown, "%s", lv->buf);
                strcat(shown, "▏"); draw_text(S.crisp, NULL, W, H, VX, y, shown, S.t_pale, f, 'l', 1);
            } else if (r->kind == K_ACTION || r->kind == K_ERROR) {
                if (r->value0 && *r->value0) text_fit(VX, y, r->value0, on ? S.t_pale : S.t_text, f, W - M - VX, on);
            } else if (r->kind == K_LINK) { draw_text(S.crisp, NULL, W, H, VX, y, "›", S.t_mist, f, 'l', 1);
            } else if (r->secret) { draw_text(S.crisp, NULL, W, H, VX, y, lv->value ? "••••••" : "", S.t_mist, f, 'l', 1);
            } else if (r->kind == K_SHOW || r->kind == K_TEXT) {
                const char *v = lv->value ? lv->value : lv->reading ? "…" : "";
                text_fit(VX, y, v, on ? S.t_pale : r->kind == K_TEXT ? S.t_text : S.t_mist, f, W - M - VX, on);
            } else if (r->kind == K_SLIDER) {
                double v = lv->pick ? atof(lv->pick) : r->lo, fr = (v - r->lo) / (r->hi - r->lo);
                int w = (int) ((W - M - VX) * 0.55f);
                rect(VX, y - 1, VX + w, y + 2, S.t_shade); rect(VX, y - 1, VX + (int) (w * fr), y + 2, vc);
                hit_add(H_SLIDER, i, 0, VX, y - LH / 2, VX + w, y + LH / 2);
                if (lv->value && lv->pick && strcmp(lv->value, lv->pick)) { int ax = VX + (int) (w * (atof(lv->value) - r->lo) / (r->hi - r->lo)); rect(ax - 1, y - 8, ax + 1, y + 8, S.t_mist); }
                diamond(S.crisp, NULL, W, H, VX + w * fr, y, 7, vc);
                char b[64]; value_out(r, lv, b, sizeof b);
                draw_text(S.crisp, NULL, W, H, VX + w + 24, y, lv->pick ? b : "…", vc, f, 'l', 1);
            } else {                                          /* toggle and choice: every choice in a line */
                char marks[MAXCH][48]; int n = r->nch;
                for (int c = 0; c < n; c++) {
                    if (r->nmarks == n) snprintf(marks[c], 48, "%s", r->marks[c]);
                    else if (r->bars) { marks[c][0] = 0; for (int b = 0; b <= c && b < 15; b++) strcat(marks[c], "▮"); }
                    else snprintf(marks[c], 48, "%s", r->choices[c]);
                }
                float gap = LH * 0.7f, tot = 0;
                for (int c = 0; c < n; c++) tot += text_width(marks[c], f) + gap;
                if (VX + tot > W - M) {
                    int pi = -1; for (int c = 0; c < n; c++) if (lv->pick && !strcmp(lv->pick, r->choices[c])) pi = c;
                    char b[128]; snprintf(b, sizeof b, "‹  %s  ›", pi >= 0 ? marks[pi] : lv->pick ? lv->pick : "…");
                    draw_text(S.crisp, NULL, W, H, VX, y, b, vc, f, 'l', 1);
                } else {
                    float cx = VX;
                    for (int c = 0; c < n; c++) {
                        bool chosen = lv->pick && !strcmp(lv->pick, r->choices[c]);
                        float x1 = draw_text(S.crisp, NULL, W, H, cx, y, marks[c], chosen ? vc : S.t_mist, f, 'l', 1);
                        hit_add(H_CHOICE, i, c, cx - gap / 2, y - LH / 2, x1 + gap / 2, y + LH / 2);
                        int uy = (int) (y + f * 0.6f);
                        if (lv->value && !strcmp(lv->value, r->choices[c])) rect((int) cx, uy, (int) x1, uy + 1, S.t_mist);
                        if (chosen && on) rect((int) cx, uy, (int) x1, uy + 2, S.t_pale);
                        cx = x1 + gap;
                    }
                }
            }
            if (on) { if (lv->msg) { help = lv->msg; help_err = lv->err; } else { help = r->help; help_err = r->kind == K_ERROR; } }
        }
        if (page->nrows > vis) { char b[32]; snprintf(b, sizeof b, "%d / %d", S.row + 1, page->nrows); draw_text(S.crisp, NULL, W, H, W - M, y0 + vis * LH, b, S.t_mist, fs, 'r', 1); }
        if (!page->nrows) draw_text(S.crisp, NULL, W, H, RX + 14, y0, "This page has no rows yet: add them in lantern.conf.", S.t_mist, f, 'l', 1);
        if (!help || !*help) { help = page->about; help_err = false; }
        S.lamp_row[0] = S.focus_rows ? RX - 4 : LX - 2;
        S.lamp_row[1] = S.focus_rows ? y0 + (S.row - top) * LH : y0 + (S.page - ptop) * LH;
    }
    if (help && *help) text_fit(M, H * 0.86f, help, help_err ? S.red : S.t_mist, fs, W - 2 * M, true);
    const char *foot = *S.footer ? S.footer : !S.focus_rows ? "Q E tabs    ↑↓ move    → open    Esc menu" : "Q E tabs    ↑↓ move    ←→ pick    Enter apply    Esc back";
    draw_text(S.crisp, NULL, W, H, M, H * 0.92f, foot, S.t_pale, fs, 'l', 1);
    return S.crisp;
}
