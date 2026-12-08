/* screens/panel.c: SETTINGS, the settings panel. Two halves:
 *   the tabs: built from lantern.conf, plus APPEARANCE (the look, always there) and PROBLEMS (when the file has some)
 *   the panel: tabs along the top, a tab's pages on the left, a page's rows on the right, help at the bottom.
 * A row never runs anything itself: it asks commands.c, and the answer comes back to got_value / applied.
 * How the panel looks (its picture) is in panel_draw.c. */
#include "state.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------------ the tabs: the file's, APPEARANCE, PROBLEMS */
/* free every row's live state */
static void free_live(void) {
    for (int i = 0; i < S.nlives; i++) { free(S.lives[i].value); free(S.lives[i].pick); free(S.lives[i].msg); free(S.lives[i].buf); free(S.lives[i].details); }
    free(S.lives); S.lives = NULL; S.nlives = 0;
}
/* a built-in row (APPEARANCE, PROBLEMS) */
static void add_row(Page *p, int kind, const char *label, const char *help, const char *look_key) {
    p->rows = realloc(p->rows, sizeof *p->rows * (p->nrows + 1));
    Row *r = &p->rows[p->nrows++]; memset(r, 0, sizeof *r);
    r->kind = kind; snprintf(r->label, sizeof r->label, "%s", label); r->help = help ? strdup(help) : NULL; r->look_key = look_key;
    strcpy(r->where, "built in");
}
/* S.tabs: the file's tabs, APPEARANCE (built in, or after the file's own APPEARANCE pages), PROBLEMS; every row gets a live state */
static void build_tabs(void) {
    static const char *groups[][12] = {
        { "Theme and colours", "face", "night_light", "red_alert", "void", "shade", "mist", "text", "pale", NULL },
        { "Animations", "drawing", "animations", "drift", "dust", "transitions", "transition_speed", "smoothness", "waking", "idle", "idle_screen", NULL },
        { "Cursor", "lamp", "lamp_size", "lamp_glow", "lamp_speed", "ring", "shine", "diamond", NULL },
        { "Text", "font", "font_size", NULL },
        { "Picture", "picture", "picture_every", NULL },
        { "Keys", "back_key", "close_key", "keyboard_layout", NULL },
        { "Sounds", "sounds", "sound_volume", NULL },
    };
    /* (the APPEARANCE and PROBLEMS tabs are rebuilt each time) */
    for (int p = 0; p < S.mimic.npages; p++) { for (int i = 0; i < S.mimic.pages[p].nrows; i++) free(S.mimic.pages[p].rows[i].help); free(S.mimic.pages[p].rows); }
    free(S.mimic.pages); memset(&S.mimic, 0, sizeof S.mimic);
    for (int p = 0; p < S.mistakes.npages; p++) { for (int i = 0; i < S.mistakes.pages[p].nrows; i++) free(S.mistakes.pages[p].rows[i].help); free(S.mistakes.pages[p].rows); }
    free(S.mistakes.pages); memset(&S.mistakes, 0, sizeof S.mistakes);
    strcpy(S.mimic.name, "APPEARANCE"); S.mimic.builtin = true;
    int ng = sizeof groups / sizeof groups[0];
    S.mimic.pages = calloc(ng, sizeof *S.mimic.pages); S.mimic.npages = ng;
    for (int g = 0; g < ng; g++) {
        Page *p = &S.mimic.pages[g];
        snprintf(p->name, sizeof p->name, "%s", groups[g][0]);
        snprintf(p->about, sizeof p->about, "How Lantern looks and behaves. Saved in lantern.conf under `look`.");
        for (int k = 1; groups[g][k]; k++) {
            int li = look_index(groups[g][k]);
            add_row(p, look_free(groups[g][k]) ? K_TEXT : K_CHOICE, LOOK[li].label, LOOK[li].help, LOOK[li].key);
            Row *r = &p->rows[p->nrows - 1];
            for (int c = 0; c < 12 && LOOK[li].choices[c]; c++) snprintf(r->choices[r->nch++], 48, "%s", LOOK[li].choices[c]);
        }
    }
    if (S.conf->nerrors) {
        strcpy(S.mistakes.name, "PROBLEMS"); S.mistakes.builtin = true;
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
    /* the file's own APPEARANCE tab (if it has one) gets the built-in look pages after its own. They're added to the end
       of that tab's own page list (so a live page there is changed in one place); the conf's page count stays its own,
       so freeing the conf frees only its own pages' rows, and the built-in ones stay S.mimic's */
    int own = -1;
    for (int i = 0; i < S.conf->ntabs; i++)                    /* (APPEARANCE: its old name) */
        if (!strcasecmp(S.conf->tabs[i].name, "APPEARANCE") || !strcasecmp(S.conf->tabs[i].name, "MIMIC")) own = i;
    S.ntabs = S.conf->ntabs + (own < 0 ? 1 : 0) + (S.conf->nerrors ? 1 : 0);
    S.tabs = calloc(S.ntabs, sizeof *S.tabs);
    int k = 0;
    if (own >= 0) {
        Tab *f = &S.conf->tabs[own];
        f->pages = realloc(f->pages, sizeof *f->pages * (f->npages + S.mimic.npages));
        memcpy(f->pages + f->npages, S.mimic.pages, sizeof *f->pages * S.mimic.npages);
        for (int i = 0; i < S.conf->ntabs; i++) {
            S.tabs[k] = S.conf->tabs[i];
            if (i == own) S.tabs[k].npages = f->npages + S.mimic.npages;
            k++;
        }
    } else {
        for (int i = 0; i < S.conf->ntabs; i++) S.tabs[k++] = S.conf->tabs[i];   /* the file's tabs, then APPEARANCE */
        S.tabs[k++] = S.mimic;
    }
    if (S.conf->nerrors) S.tabs[k++] = S.mistakes;
    /* every row gets its live state */
    free_live();
    int n = 0;
    for (int t = 0; t < S.ntabs; t++) for (int p = 0; p < S.tabs[t].npages; p++) for (int i = 0; i < S.tabs[t].pages[p].nrows; i++) S.tabs[t].pages[p].rows[i].idx = n++;
    S.lives = calloc(n ? n : 1, sizeof *S.lives); S.nlives = n;
}

/* ------------------------------------------------------------------ reading lantern.conf */
/* read it (the first time: copy the starter file), build the tabs */
void load(void) {
    snprintf(S.path, sizeof S.path, "%s", conf_path());
    struct stat st;
    if (stat(S.path, &st) != 0) {                             /* first start: the starter file */
        char mine[600]; snprintf(mine, sizeof mine, "%slantern.conf", base_dir());     /* the one next to the program */
        const char *starters[] = { mine, "/usr/local/share/lantern-menu/lantern.conf", "/usr/share/lantern-menu/lantern.conf", NULL };
        char dir[512]; snprintf(dir, sizeof dir, "%s", S.path);
        for (char *p = dir + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(dir, 0755); *p = '/'; }   /* its folders */
        for (int i = 0; starters[i]; i++) {                    /* copy the first starter there is */
            FILE *in = fopen(starters[i], "rb"); if (!in) continue;
            FILE *out = fopen(S.path, "wbx");                   /* x: never over a file that's appeared meanwhile */
            char buf[8192]; size_t n;
            while (out && (n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
            fclose(in); if (out) fclose(out);
            break;
        }
    }
    Conf *old = S.conf;
    S.conf = conf_load(S.path);
    S.gen++;                                                  /* results still on their way belong to the old rows */
    effects_reset();
    memset(S.corner_busy, 0, sizeof S.corner_busy); memset(S.corner_next, 0, sizeof S.corner_next);
    for (int i = 0; i < 16; i++) S.mtimes[i] = 0;
    for (int i = 0; i < S.conf->nfiles; i++) if (stat(S.conf->files[i], &st) == 0) S.mtimes[i] = st.st_mtime;
    build_tabs();
    conf_free(old);
}

/* has any of its files changed on disk since? */
bool changed(void) {
    struct stat st;
    if (!S.conf->nfiles) return stat(S.path, &st) == 0;
    for (int i = 0; i < S.conf->nfiles; i++) if (stat(S.conf->files[i], &st) != 0 || st.st_mtime != S.mtimes[i]) return true;
    return false;
}

/* ------------------------------------------------------------------ where we are: the open tab, page, and a row's state */
Tab *cur_tab(void) { return &S.tabs[S.tab % S.ntabs]; }
Page *cur_page(void) { Tab *t = cur_tab(); return t->npages ? &t->pages[S.page % t->npages] : NULL; }
Live *live(Row *r) { return &S.lives[r->idx]; }
void setstr(char **p, const char *v) { free(*p); *p = v ? strdup(v) : NULL; }

/* ------------------------------------------------------------------ rows: reading values */
/* run the row's read command (a APPEARANCE row reads the look instead) */
void read_row(Row *r) {
    Live *lv = live(r);
    if (r->look_key) { setstr(&lv->value, L(r->look_key)); if (!lv->touched) setstr(&lv->pick, lv->value); return; }
    if (!r->read || lv->reading) return;
    lv->reading = true;
    job(E_VALUE, r->idx, r->read, r->admin_read, false, r->timeout ? r->timeout : 8, NULL);
}
/* a live page: its rows come from a command (lines: KIND|label|value|action|help; KIND row, ask, secret, sure, text) */
void load_live_page(Page *p) {
    if (!p->rows_cmd || p->loading) return;                   /* (one at a time) */
    for (int t = 0; t < S.ntabs; t++) for (int k = 0; k < S.tabs[t].npages; k++) if (&S.tabs[t].pages[k] == p) {
        p->loading = true;
        job(E_ROWS, t * 1000 + k, p->rows_cmd, false, false, 15, NULL);
    }
}
/* a live page's command finished: its lines (KIND|label|value|action|help) become its rows */
void got_rows(int code, bool ok, char *out) {
    int t = code / 1000, k = code % 1000;
    if (t >= S.ntabs || k >= S.tabs[t].npages) return;
    Page *p = &S.tabs[t].pages[k];
    p->loading = false;
    int nold = p->nrows, *old = malloc(sizeof *old * (nold ? nold : 1));   /* the old rows' live states, to reuse */
    for (int i = 0; i < nold; i++) {
        Row *r = &p->rows[i]; old[i] = r->idx;
        free(r->read); free(r->set); free(r->run); free(r->help); free(r->to); free(r->value0); free(r->details);
    }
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
    /* their live states: the old rows' ones first (emptied), then new ones at the end */
    for (int i = 0; i < p->nrows; i++) {
        int idx;
        if (i < nold && old[i] >= 0 && old[i] < S.nlives) idx = old[i];
        else { S.lives = realloc(S.lives, sizeof *S.lives * (S.nlives + 1)); idx = S.nlives++; }
        Live *lv = &S.lives[idx];
        if (i < nold) { free(lv->value); free(lv->pick); free(lv->msg); free(lv->buf); free(lv->details); }
        memset(lv, 0, sizeof *lv);
        p->rows[i].idx = idx;
        lv->value = strdup(p->rows[i].value0);
    }
    free(old);
    p->loaded = true;
    if (cur_page() == p && S.row >= p->nrows) S.row = p->nrows ? p->nrows - 1 : 0;
    S.dirty = true;
}
/* read every row of the open page */
static void refresh_page(void) {
    Page *p = cur_page();
    if (p && p->rows_cmd) { load_live_page(p); return; }
    for (int i = 0; p && i < p->nrows; i++) read_row(&p->rows[i]);
}

/* the row whose live state is IDX */
Row *row_by_idx(int idx) {
    for (int t = 0; t < S.ntabs; t++) for (int p = 0; p < S.tabs[t].npages; p++) for (int i = 0; i < S.tabs[t].pages[p].nrows; i++)
        if (S.tabs[t].pages[p].rows[i].idx == idx) return &S.tabs[t].pages[p].rows[i];
    return NULL;
}

/* ------------------------------------------------------------------ pages: changing, links, opening SETTINGS */
/* show the open page (with sand flying to it, when the look says so) */
void page_change(bool first, bool tab) {
    refresh_page();
    unsigned char *img = panel_picture();
    if (S.trans && (S.trans_mode == 2 || first || tab)) {      /* "tabs": sand only into Settings and between tabs */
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

/* TAB / PAGE: go there */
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

/* open SETTINGS, at TARGET (TAB [/ PAGE]) if given */
void open_panel(const char *target) {
    S.mode = M_PANEL;
    if (target && *target) go_link(target);
    page_change(true, true);
}

/* ------------------------------------------------------------------ rows: picking and applying */
void value_out(Row *r, Live *lv, char *buf, int n) {
    if (r->kind == K_SLIDER && lv->pick) { double v = atof(lv->pick); if (v == floor(v)) snprintf(buf, n, "%.0f", v); else snprintf(buf, n, "%g", v); }
    else snprintf(buf, n, "%s", lv->pick ? lv->pick : "");
}

/* Enter: run the row's command with the picked value (a link opens, a APPEARANCE row writes the look) */
void apply_row(Row *r) {
    if (!r || !row_selectable(r)) return;                     /* a section, note or table does nothing */
    Live *lv = live(r);
    Page *pg = cur_page();
    bool confirm = r->confirm || (pg && pg->rows_cmd && pg->confirm && r->action[0]);
    if (confirm && now() > lv->confirm_until && r->kind != K_LINK) {   /* confirm: the first Enter only asks */
        lv->confirm_until = now() + 5;
        char m[160]; snprintf(m, sizeof m, "Press Enter again to %s%s", r->kind == K_ACTION ? "" : "set ", r->label);
        for (char *c = m + 21; *c; c++) *c = (char) tolower((unsigned char) *c);
        setstr(&lv->msg, m); lv->err = true; S.dirty = true; sound("move");
        return;
    }
    lv->confirm_until = 0;
    S.pulse_t0 = now(); sound("choose");
    if (r->look_key) {
        char why[256];
        if (conf_check_look(r->look_key, lv->pick ? lv->pick : "", why, sizeof why)) { setstr(&lv->msg, why); lv->err = true; }
        else if (conf_write_look(S.path, r->look_key, lv->pick)) { setstr(&lv->msg, "couldn't write lantern.conf"); lv->err = true; }
        else { char m[300]; snprintf(m, sizeof m, "✓ %s: %s", r->label, lv->pick); setstr(&lv->msg, m); lv->err = false; }
        lv->touched = false; S.dirty = true;
        return;
    }
    if (r->kind == K_LINK) {
        if (!r->to) return;                                   /* (PROBLEMS lists it) */
        int was = S.tab; go_link(r->to); if (S.focus_rows) focus_first_row(); page_change(false, S.tab != was); return;
    }
    /* (pg: the open page, from above) */
    if (pg && pg->rows_cmd && pg->do_cmd) {               /* a live page's row: `do` with {action}; typed text as $PANEL_INPUT */
        if (pg->admin) {                                      /* as the system: through lantern-admin, the action as the value */
            char *tpl = do_as_admin(pg->do_cmd);
            setstr(&lv->msg, "…"); lv->err = false;
            job(E_APPLIED, r->idx, tpl, true, false, r->timeout ? r->timeout : 120, r->action);
            free(tpl); S.dirty = true;
            return;
        }
        char *cmd = fill_action(pg->do_cmd, r->action);
        const char *typed = lv->pick && r->kind == K_TEXT ? lv->pick : "";
        char *full = malloc(strlen(cmd) + 40); sprintf(full, "PANEL_INPUT=\"$FATE_VALUE\" %s", cmd);
        setstr(&lv->msg, "…"); lv->err = false;
        job(E_APPLIED, r->idx, full, false, false, 120, typed);
        free(full); free(cmd); S.dirty = true;
        return;
    }
    char v[512]; value_out(r, lv, v, sizeof v);
    const char *cmd = r->kind == K_ACTION ? r->run : r->set;           /* {value} is filled in by run_cmd */
    if (!cmd) { setstr(&lv->msg, r->kind == K_SHOW || r->kind == K_METER ? NULL : "this row has nothing to run (see PROBLEMS)"); lv->err = !!lv->msg; S.dirty = true; return; }
    setstr(&lv->msg, "…"); lv->err = false;
    job(E_APPLIED, r->idx, cmd, r->admin, r->secret, r->timeout ? r->timeout : 60, v);
    S.dirty = true;
}

/* a read finished: turn what it printed into the row's value (per kind) */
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

/* an apply finished: the message, then read the value again */
void applied(Row *r, bool ok, char *out) {
    Live *lv = live(r);
    lv->touched = false;
    if (ok) {
        char *e = out + strlen(out); while (e > out && (e[-1] == '\n' || e[-1] == ' ')) *--e = 0;
        char *l = strrchr(out, '\n'); const char *last = l ? l + 1 : out;
        char m[400], v[256]; value_out(r, lv, v, sizeof v);
        if (*last) snprintf(m, sizeof m, "✓ %s", last);
        else if (r->kind == K_ACTION || r->secret) snprintf(m, sizeof m, "✓ %s", r->label);   /* a secret never shows */
        else snprintf(m, sizeof m, "✓ %s: %s", r->label, v);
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
    event(ok ? "applied" : "failed");                         /* last: its effects may change everything (r too) */
}

/* the sharp panel: the old Golem's Control Panel layout */
/* ------------------------------------------------------------------ moving around: rows you can stand on, sub-pages */
bool row_selectable(const Row *r) { return r->kind != K_SECTION && r->kind != K_NOTE && r->kind != K_TABLE; }

int next_row(Page *p, int from, int dir) {
    if (!p || !p->nrows) return -1;
    if (dir == 0) { for (int i = from < 0 ? 0 : from; i < p->nrows; i++) if (row_selectable(&p->rows[i])) return i; dir = 1; from = -1; }
    for (int k = 1; k <= p->nrows; k++) {
        int i = ((from + dir * k) % p->nrows + p->nrows) % p->nrows;
        if (row_selectable(&p->rows[i])) return i;
    }
    return -1;                                                /* nothing on this page to stand on */
}

/* stand on the page's first row you can stand on; with none (only sections, notes, tables), stay on the pages */
void focus_first_row(void) {
    int i = next_row(cur_page(), 0, 0);
    S.focus_rows = i >= 0; S.row = i >= 0 ? i : 0; S.dirty = true;
}

int next_page(int from, int dir) {
    Tab *t = cur_tab();
    if (!t->npages) return 0;
    for (int k = 1; k <= t->npages; k++) {
        int i = ((from + dir * k) % t->npages + t->npages) % t->npages;
        if (!t->pages[i].parent[0]) return i;
    }
    return from;
}

int page_index(Tab *t, const char *name) {
    for (int i = 0; i < t->npages; i++) if (!strcasecmp(t->pages[i].name, name)) return i;
    return -1;
}

/* the top page in the left list that this page belongs to */
int root_page(Tab *t, int i) {
    if (!t->npages || i < 0 || i >= t->npages) return -1;
    for (int k = 0; k < 8 && i >= 0 && t->pages[i].parent[0]; k++) { int up = page_index(t, t->pages[i].parent); if (up < 0) break; i = up; }
    return i;
}

void panel_up(void) {
    Tab *t = cur_tab(); Page *p = cur_page();
    if (!p || !p->parent[0]) { S.focus_rows = false; S.dirty = true; return; }
    int up = page_index(t, p->parent); if (up < 0) return;
    char child[64]; snprintf(child, sizeof child, "%s", p->name);
    S.page = up; focus_first_row();
    for (int i = 0; i < t->pages[up].nrows; i++) {                  /* stand on the row that led here */
        Row *r = &t->pages[up].rows[i]; const char *sl = r->to ? strrchr(r->to, '/') : NULL;
        if (r->kind == K_LINK && sl) { while (*++sl == ' '); if (!strcasecmp(sl, child)) S.row = i; }
    }
    sound("move"); page_change(false, false);
}

/* ------------------------------------------------------------------ details: more about the chosen row */
void details_tick(void) {
    Page *p = cur_page();
    if (!S.shown || S.mode != M_PANEL || !S.focus_rows || !p || S.row >= p->nrows) return;
    Row *r = &p->rows[S.row]; Live *lv = live(r);
    if (!r->details || lv->details_reading || now() < lv->details_next) return;
    lv->details_reading = true;
    job(E_DETAILS, r->idx, r->details, r->admin_read, false, r->timeout ? r->timeout : 8, NULL);
}

/* a details command finished: keep its output for the pane */
void got_details(Row *r, bool ok, char *out) {
    Live *lv = live(r);
    lv->details_reading = false; lv->details_next = now() + 5;             /* again in 5 seconds, while it's chosen */
    size_t n = strlen(out); while (n && (out[n - 1] == '\n' || out[n - 1] == ' ')) out[--n] = 0;
    setstr(&lv->details, out);
    if (!ok) lv->details_next = now() + 30;
    S.dirty = true;
}

