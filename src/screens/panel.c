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
    for (int i = 0; i < S.nlives; i++) { free(S.lives[i].value); free(S.lives[i].pick); free(S.lives[i].msg); free(S.lives[i].buf); free(S.lives[i].details); }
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
    if (r->kind == K_LINK) { int was = S.tab; go_link(r->to); S.row = next_row(cur_page(), 0, 0); page_change(false, S.tab != was); return; }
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
    } else if (r->kind == K_SLIDER || r->kind == K_METER) {
        double d; if (number(first, &d)) { char b[64]; snprintf(b, sizeof b, "%g", d); v = strdup(b); }
    } else if (r->kind == K_TABLE || r->kind == K_NOTE) {             /* every line, as it is */
        size_t n = strlen(out); while (n && (out[n - 1] == '\n' || out[n - 1] == ' ')) out[--n] = 0;
        v = strdup(out);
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
/* ------------------------------------------------------------------ moving around: rows you can stand on, sub-pages */
bool row_selectable(const Row *r) { return r->kind != K_SECTION && r->kind != K_NOTE && r->kind != K_TABLE; }

int next_row(Page *p, int from, int dir) {
    if (!p || !p->nrows) return 0;
    if (dir == 0) { for (int i = from; i < p->nrows; i++) if (row_selectable(&p->rows[i])) return i; dir = 1; from = -1; }
    for (int k = 1; k <= p->nrows; k++) {
        int i = ((from + dir * k) % p->nrows + p->nrows) % p->nrows;
        if (row_selectable(&p->rows[i])) return i;
    }
    return from < 0 ? 0 : from;
}

int next_page(int from, int dir) {
    Tab *t = cur_tab();
    for (int k = 1; k <= t->npages; k++) {
        int i = ((from + dir * k) % t->npages + t->npages) % t->npages;
        if (!t->pages[i].parent[0]) return i;
    }
    return from;
}

static int page_index(Tab *t, const char *name) {
    for (int i = 0; i < t->npages; i++) if (!strcasecmp(t->pages[i].name, name)) return i;
    return -1;
}

/* the top page in the left list that this page belongs to */
static int root_page(Tab *t, int i) {
    for (int k = 0; k < 8 && i >= 0 && t->pages[i].parent[0]; k++) { int up = page_index(t, t->pages[i].parent); if (up < 0) break; i = up; }
    return i;
}

void panel_up(void) {
    Tab *t = cur_tab(); Page *p = cur_page();
    if (!p || !p->parent[0]) { S.focus_rows = false; S.dirty = true; return; }
    int up = page_index(t, p->parent); if (up < 0) return;
    char child[64]; snprintf(child, sizeof child, "%s", p->name);
    S.page = up; S.focus_rows = true; S.row = next_row(&t->pages[up], 0, 0);
    for (int i = 0; i < t->pages[up].nrows; i++) {                  /* stand on the row that led here */
        Row *r = &t->pages[up].rows[i]; const char *sl = r->to ? strrchr(r->to, '/') : NULL;
        if (r->kind == K_LINK && sl) { while (*++sl == ' '); if (!strcasecmp(sl, child)) S.row = i; }
    }
    sound("move"); page_change(false, false);
}

/* ------------------------------------------------------------------ details: more about the chosen row */
void details_tick(void) {
    Page *p = cur_page();
    if (S.mode != M_PANEL || !S.focus_rows || !p || S.row >= p->nrows) return;
    Row *r = &p->rows[S.row]; Live *lv = live(r);
    if (!r->details || lv->details_reading || now() < lv->details_next) return;
    lv->details_reading = true;
    job(E_DETAILS, r->idx, r->details, r->admin, false, 8, NULL);
}

void got_details(Row *r, bool ok, char *out) {
    Live *lv = live(r);
    lv->details_reading = false; lv->details_next = now() + 5;             /* again in 5 seconds, while it's chosen */
    size_t n = strlen(out); while (n && (out[n - 1] == '\n' || out[n - 1] == ' ')) out[--n] = 0;
    setstr(&lv->details, out);
    if (!ok) lv->details_next = now() + 30;
    S.dirty = true;
}

/* ------------------------------------------------------------------ the sharp panel */
typedef struct { int W, H, M, LH, LX, RX, VX, DX, y0, cap; float f, fs, ft, rl; bool pane; } Layout;

static Layout layout(void) {
    Layout L = { .W = S.W, .H = S.H };
    float base = ui_px();
    L.f = base; L.fs = base * 0.8f; L.ft = base * 1.15f; L.rl = base * 1.5f;
    L.LH = (int) (base * 2.1f); L.M = (int) (L.W * 0.06f);
    L.LX = L.M; L.RX = L.M + (int) (L.W * 0.2f);
    L.pane = L.W >= 900;                                          /* room for the details pane on the right */
    L.DX = L.pane ? L.W - L.M - (int) (L.W * 0.24f) : L.W - L.M;  /* where the rows end */
    L.VX = L.RX + (int) ((L.DX - L.RX) * (L.pane ? 0.42f : 0.5f));
    L.y0 = (int) (L.H * 0.2f); L.cap = (int) (L.H * 0.6f);
    return L;
}

static void draw_tabs(const Layout *L) {
    draw_text(S.crisp, NULL, L->W, L->H, L->M, L->H * 0.06f, "LANTERN · FATE", S.t_mist, L->fs, 'l', 1);
    float x = L->M;
    for (int t = 0; t < S.ntabs; t++) {
        bool on = t == S.tab % S.ntabs;
        RGB c = !strcmp(S.tabs[t].name, "MISTAKES") ? S.red : on ? S.t_pale : S.t_mist;
        float x1 = draw_text(S.crisp, NULL, L->W, L->H, x, L->H * 0.11f, S.tabs[t].name, c, L->ft, 'l', 1);
        if (on) rect((int) x, (int) (L->H * 0.11f + L->ft * 0.55f), (int) x1, (int) (L->H * 0.11f + L->ft * 0.55f) + 2, S.t_pale);
        hit_add(H_TAB, t, 0, x - L->LH * 0.5f, L->H * 0.11f - L->ft, x1 + L->LH * 0.5f, L->H * 0.11f + L->ft);
        x = x1 + L->LH * 1.1f;
    }
    draw_text(S.crisp, NULL, L->W, L->H, L->W - L->M, L->H * 0.11f, "Q ‹    › E", S.t_mist, L->fs, 'r', 1);
}

/* the left list: the tab's pages (not sub-pages); the one you're in, or the one it belongs to, is lit */
static int draw_pages(const Layout *L) {
    Tab *tab = cur_tab();
    int lit = root_page(tab, S.page % (tab->npages ? tab->npages : 1)), lit_y = L->y0;
    int vis = L->cap / L->LH; if (vis < 3) vis = 3;
    int list[256], n = 0, at = 0;
    for (int i = 0; i < tab->npages && n < 256; i++) if (!tab->pages[i].parent[0]) { if (i == lit) at = n; list[n++] = i; }
    int top = at - vis + 1 > 0 ? at - vis + 1 : 0;
    for (int k = top; k < n && k < top + vis; k++) {
        int i = list[k], y = L->y0 + (k - top) * L->LH; bool on = i == lit;
        if (on && !S.focus_rows) rect(L->LX - 10, y - L->LH / 2 + 2, L->RX - 30, y + L->LH / 2 - 2, S.t_shade);
        hit_add(H_PAGE, i, 0, L->LX - 10, y - L->LH / 2, L->RX - 30, y + L->LH / 2);
        text_fit(L->LX + (on ? 22 : 0), y, tab->pages[i].name, on ? S.t_pale : S.t_mist, L->f, L->RX - 34 - (L->LX + (on ? 22 : 0)), on && !S.focus_rows);
        if (on && S.diamond) diamond(S.crisp, NULL, L->W, L->H, L->LX + 6, y, L->f * 0.22f, S.t_pale);
        if (on) lit_y = y;
    }
    return lit_y;
}

/* "WEAVE › Wi-Fi › Saved networks", when in a sub-page */
static void draw_breadcrumb(const Layout *L, Page *page) {
    if (!page || !page->parent[0]) return;
    Tab *tab = cur_tab();
    const char *chain[8]; int n = 0, i = S.page % tab->npages;
    while (i >= 0 && n < 8) { chain[n++] = tab->pages[i].name; if (!tab->pages[i].parent[0]) break; i = page_index(tab, tab->pages[i].parent); }
    char b[512]; snprintf(b, sizeof b, "%s", tab->name);
    for (int k = n - 1; k >= 0; k--) { size_t l = strlen(b); snprintf(b + l, sizeof b - l, "  ›  %s", chain[k]); }
    text_fit(L->RX + 14, L->y0 - L->LH * 0.9f, b, S.t_mist, L->fs, L->DX - L->RX - 30, false);
}

/* how tall a row is, in pixels: notes and tables take as many lines as they have */
static int row_height(const Layout *L, Row *r, Live *lv) {
    if (r->kind == K_NOTE) {
        char lines[24][256]; const char *t = lv->value && *lv->value ? lv->value : r->help ? r->help : r->label;
        int n = wrap_text(t, L->f * 0.9f, L->DX - 20 - (L->RX + 14), lines, 24);
        return (int) (n * L->rl) + (L->LH - (int) L->rl);
    }
    if (r->kind == K_TABLE) {
        int n = 0; if (lv->value) for (const char *c = lv->value; *c; c++) if (*c == '\n') n++;
        if (lv->value && *lv->value) n++;
        if (n > 12) n = 12;
        return L->LH + (int) (n * L->rl);
    }
    return L->LH;
}

/* one row's value, on the row itself, from VX to END */
static void draw_value(const Layout *L, Row *r, Live *lv, int i, int y, bool on) {
    int W = L->W, H = L->H, VX = L->VX, END = L->DX - 10, LH = L->LH; float f = L->f;
    RGB vc = on ? S.t_pale : S.t_text;
    if (lv->buf) {                                                /* typing in place */
        char shown[600]; if (r->secret) { size_t k = 0; for (const char *p = lv->buf; *p && k < 590; p++) if ((*p & 0xC0) != 0x80) { memcpy(shown + k, "•", 3); k += 3; } shown[k] = 0; } else snprintf(shown, sizeof shown, "%s", lv->buf);
        strcat(shown, "▏"); text_fit(VX, y, shown, S.t_pale, f, END - VX, true);
    } else if (r->kind == K_ACTION || r->kind == K_ERROR) {
        if (r->value0 && *r->value0) text_fit(VX, y, r->value0, vc, f, END - VX, on);
    } else if (r->kind == K_LINK) { draw_text(S.crisp, NULL, W, H, VX, y, "›", S.t_mist, f, 'l', 1);
    } else if (r->secret) { draw_text(S.crisp, NULL, W, H, VX, y, lv->value ? "••••••" : "", S.t_mist, f, 'l', 1);
    } else if (r->kind == K_SHOW || r->kind == K_TEXT) {
        const char *v = lv->value ? lv->value : lv->reading ? "…" : "";
        text_fit(VX, y, v, on ? S.t_pale : r->kind == K_TEXT ? S.t_text : S.t_mist, f, END - VX, on);
    } else if (r->kind == K_METER) {                              /* a bar: how full, between the range's ends */
        int w = (int) ((END - VX) * 0.55f);
        double v = lv->value ? atof(lv->value) : r->lo, fr = fmin(1, fmax(0, (v - r->lo) / (r->hi - r->lo)));
        rect(VX, y - 3, VX + w, y + 4, S.t_shade); if (lv->value) rect(VX, y - 3, VX + (int) (w * fr), y + 4, vc);
        draw_text(S.crisp, NULL, W, H, VX + w + 20, y, lv->value ? lv->value : lv->reading ? "…" : "", vc, f, 'l', 1);
    } else if (r->kind == K_SLIDER) {
        double v = lv->pick ? atof(lv->pick) : r->lo, fr = (v - r->lo) / (r->hi - r->lo);
        int w = (int) ((END - VX) * 0.55f);
        rect(VX, y - 1, VX + w, y + 2, S.t_shade); rect(VX, y - 1, VX + (int) (w * fr), y + 2, vc);
        hit_add(H_SLIDER, i, 0, VX, y - LH / 2, VX + w, y + LH / 2);
        if (lv->value && lv->pick && strcmp(lv->value, lv->pick)) { int ax = VX + (int) (w * (atof(lv->value) - r->lo) / (r->hi - r->lo)); rect(ax - 1, y - 8, ax + 1, y + 8, S.t_mist); }
        diamond(S.crisp, NULL, W, H, VX + w * fr, y, 7, vc);
        char b[64]; value_out(r, lv, b, sizeof b);
        draw_text(S.crisp, NULL, W, H, VX + w + 24, y, lv->pick ? b : "…", vc, f, 'l', 1);
    } else if (r->kind == K_TOGGLE || r->kind == K_CHOICE) {      /* every choice in a line */
        char marks[MAXCH][48]; int n = r->nch;
        for (int c = 0; c < n; c++) {
            if (r->nmarks == n) snprintf(marks[c], 48, "%s", r->marks[c]);
            else if (r->bars) { marks[c][0] = 0; for (int b = 0; b <= c && b < 15; b++) strcat(marks[c], "▮"); }
            else snprintf(marks[c], 48, "%s", r->choices[c]);
        }
        float gap = LH * 0.7f, tot = 0;
        for (int c = 0; c < n; c++) tot += text_width(marks[c], f) + gap;
        if (VX + tot > END) {                                     /* too many to show: just the picked one */
            int pi = -1; for (int c = 0; c < n; c++) if (lv->pick && !strcmp(lv->pick, r->choices[c])) pi = c;
            char b[128]; snprintf(b, sizeof b, "‹  %s  ›", pi >= 0 ? marks[pi] : lv->pick ? lv->pick : "…");
            text_fit(VX, y, b, vc, f, END - VX, false);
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
}

/* one row; YT is the top of its space. Returns the y of its first line (where the lamp goes) */
static int draw_row(const Layout *L, Row *r, int i, int yt, int h) {
    Live *lv = live(r);
    int y = yt + L->LH / 2, X = L->RX + 14, WIDTH = L->DX - 20 - X;
    bool on = i == S.row && S.focus_rows;
    if (r->kind == K_SECTION) {                                   /* a heading over the rows that follow */
        text_fit(X, y + L->LH * 0.15f, r->label, S.t_mist, L->fs, WIDTH, false);
        rect(X, (int) (y + L->LH * 0.15f + L->fs * 0.75f), L->DX - 20, (int) (y + L->LH * 0.15f + L->fs * 0.75f) + 1, S.t_shade);
        return y;
    }
    if (r->kind == K_NOTE) {                                      /* a paragraph */
        char lines[24][256]; const char *t = lv->value && *lv->value ? lv->value : r->help ? r->help : r->label;
        int n = wrap_text(t, L->f * 0.9f, WIDTH, lines, 24);
        for (int k = 0; k < n; k++) draw_text(S.crisp, NULL, L->W, L->H, X, y + k * L->rl, lines[k], S.t_mist, L->f * 0.9f, 'l', 1);
        return y;
    }
    if (r->kind == K_TABLE) {                                     /* its name, then a command's lines in columns */
        text_fit(X, y, r->label, S.t_text, L->f, WIDTH, false);
        if (!lv->value) { draw_text(S.crisp, NULL, L->W, L->H, L->VX, y, lv->reading ? "…" : "", S.t_mist, L->f, 'l', 1); return y; }
        char copy[8192]; snprintf(copy, sizeof copy, "%s", lv->value);
        char *rows[12]; int nr = 0, ncol = 1;
        for (char *save = NULL, *l = strtok_r(copy, "\n", &save); l && nr < 12; l = strtok_r(NULL, "\n", &save)) {
            rows[nr++] = l; int c = 1; for (char *p = l; *p; p++) if (*p == '|' || *p == '\t') c++; if (c > ncol) ncol = c;
        }
        float colw = (float) WIDTH / ncol;
        for (int k = 0; k < nr; k++) {
            int c = 0; char *cell = rows[k];
            for (char *p = rows[k];; p++) {
                if (*p == '|' || *p == '\t' || !*p) {
                    char end = *p; *p = 0;
                    text_fit(X + c * colw, y + L->LH * 0.5f + (k + 0.5f) * L->rl, cell, k == 0 ? S.t_text : S.t_mist, L->f * 0.9f, colw - 12, false);
                    c++; cell = p + 1;
                    if (!end) break;
                }
            }
        }
        return y;
    }
    hit_add(H_ROW, i, 0, L->RX - 14, yt, L->DX - 10, yt + h);
    if (on) { rect(L->RX - 14, y - L->LH / 2 + 2, L->DX - 10, y + L->LH / 2 - 2, S.t_shade); draw_text(S.crisp, NULL, L->W, L->H, L->RX - 4, y, "›", S.t_pale, L->f, 'l', 1); }
    RGB lc = r->kind == K_ERROR ? S.red : on ? S.t_pale : r->kind == K_SHOW || r->kind == K_METER ? S.t_mist : S.t_text;
    text_fit(X, y, r->label, lc, L->f, L->VX - 24 - X, on);
    draw_value(L, r, lv, i, y, on);
    return y;
}

/* the pane on the right: the chosen row's name, what it does, and what its details command says */
static void draw_pane(const Layout *L, Page *page) {
    int X = L->DX + 24, WIDTH = L->W - L->M - X, y = L->y0;
    rect(L->DX + 6, L->y0 - L->LH / 2, L->DX + 7, L->y0 + L->cap, S.t_shade);
    const char *title = page ? page->name : "", *help = page ? page->about : NULL, *details = NULL, *full = NULL;
    if (page && S.focus_rows && S.row < page->nrows) {
        Row *r = &page->rows[S.row]; Live *lv = live(r);
        title = r->label; help = r->help; details = lv->details;
        if ((r->kind == K_SHOW || r->kind == K_TEXT) && !r->secret && lv->value && text_width(lv->value, L->f) > L->DX - 10 - L->VX) full = lv->value;
    }
    text_fit(X, y, title, S.t_pale, L->f, WIDTH, true);
    y += L->LH;
    char lines[40][256]; int n;
    const char *parts[3] = { help, full, details };
    RGB cols[3] = { S.t_mist, S.t_text, S.t_text };
    for (int p = 0; p < 3; p++) {
        if (!parts[p] || !*parts[p]) continue;
        n = wrap_text(parts[p], L->fs, WIDTH, lines, 40);
        for (int k = 0; k < n && y < L->y0 + L->cap; k++, y += (int) (L->fs * 1.5f)) draw_text(S.crisp, NULL, L->W, L->H, X, y, lines[k], cols[p], L->fs, 'l', 1);
        y += (int) (L->fs * 0.8f);
    }
}

unsigned char *panel_picture(void) {
    Layout L = layout();
    drawn_reset();
    memset(S.crisp, 0, (size_t) L.W * L.H * 4);
    draw_tabs(&L);
    int page_y = draw_pages(&L);
    Page *page = cur_page();
    draw_breadcrumb(&L, page);
    const char *msg = NULL; bool msg_err = false;
    int lamp_y = page_y;
    if (page) {
        if (S.row >= page->nrows) S.row = page->nrows ? page->nrows - 1 : 0;
        if (S.focus_rows && page->nrows && !row_selectable(&page->rows[S.row])) S.row = next_row(page, S.row, 0);
        int h[1024], n = page->nrows < 1024 ? page->nrows : 1024;
        for (int i = 0; i < n; i++) h[i] = row_height(&L, &page->rows[i], live(&page->rows[i]));
        int top = 0, sum = 0;                                     /* scroll so the chosen row fits */
        for (int i = 0; i <= S.row && i < n; i++) sum += h[i];
        while (top < S.row && sum > L.cap) sum -= h[top++];
        int yt = L.y0 - L.LH / 2, last = top;
        for (int i = top; i < n && yt + h[i] <= L.y0 - L.LH / 2 + L.cap + 1; i++) {
            int y = draw_row(&L, &page->rows[i], i, yt, h[i]);
            if (i == S.row && S.focus_rows) lamp_y = y;
            yt += h[i]; last = i;
        }
        if (top > 0 || last < n - 1) { char b[32]; snprintf(b, sizeof b, "%d / %d", S.row + 1, page->nrows); draw_text(S.crisp, NULL, L.W, L.H, L.DX - 10, L.y0 + L.cap, b, S.t_mist, L.fs, 'r', 1); }
        if (!page->nrows) draw_text(S.crisp, NULL, L.W, L.H, L.RX + 14, L.y0, "This page has no rows yet: add them in lantern.conf.", S.t_mist, L.f, 'l', 1);
        if (S.focus_rows && S.row < page->nrows) {
            Row *r = &page->rows[S.row]; Live *lv = live(r);
            if (lv->msg) { msg = lv->msg; msg_err = lv->err; }
            else if (!L.pane) { msg = r->help; msg_err = r->kind == K_ERROR; }
        }
        if (!msg && !L.pane) msg = page->about;
        S.lamp_row[0] = S.focus_rows ? L.RX - 4 : L.LX - 2;
        S.lamp_row[1] = lamp_y;
    }
    if (L.pane) draw_pane(&L, page);
    if (msg && *msg) text_fit(L.M, L.H * 0.86f, msg, msg_err ? S.red : S.t_mist, L.fs, L.W - 2 * L.M, true);
    const char *foot = *S.footer ? S.footer : !S.focus_rows ? "Q E tabs    ↑↓ move    → open    Esc menu"
                     : page && page->parent[0] ? "↑↓ move    ←→ pick    Enter apply    Esc up" : "Q E tabs    ↑↓ move    ←→ pick    Enter apply    Esc back";
    draw_text(S.crisp, NULL, L.W, L.H, L.M, L.H * 0.92f, foot, S.t_pale, L.fs, 'l', 1);
    return S.crisp;
}
