/* conf.c: reads lantern.conf (and what it includes). Nothing here draws or runs anything.
 * A broken line never stops Lantern: it becomes an error that the PROBLEMS tab shows. */
#define _GNU_SOURCE
#include "conf.h"
#include <ctype.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

const LookDef LOOK[] = {
    { "face", { "shadow", "negative" }, "Theme", "SHADOW: light letters on black. NEGATIVE: dark letters on white. B turns it over from anywhere in the menu." },
    { "animations", { "auto", "ultra-light", "light", "high" }, "Animations",
      "AUTO: high on the charger, light on battery. ULTRA-LIGHT: no sand at all. LIGHT: less sand. HIGH: everything." },
    { "drawing", { "auto", "plain" }, "Drawing",
      "AUTO: sand when the graphics chip can, plain when it can't. PLAIN: never sand; works on any screen. Takes effect the next time it starts." },
    { "idle_screen", { "off", "1", "5", "10", "15", "30", "60" }, "Menu when idle (minutes)",
      "On the Lantern desktop: after this long with no key or mouse, the menu comes up over everything." },
    { "drift", { "gentle", "off", "strong" }, "Drift", "How much sand lets go of the words and blows away." },
    { "dust", { "normal", "off", "sparse", "dense" }, "Dust in the air", "How many motes drift behind everything." },
    { "transitions", { "everywhere", "tabs", "off" }, "Between pages",
      "The old page melts to sand and gathers into the new one. EVERYWHERE: every page. TABS: only opening Settings and changing tab. OFF: never." },
    { "transition_speed", { "normal", "slow", "fast" }, "Transition speed", "How quickly the sand flies between pages." },
    { "lamp", { "on", "off" }, "Lamp cursor", "A small light in the sand that follows your choice." },
    { "lamp_size", { "normal", "small", "big" }, "Lamp size", "How big the light is." },
    { "lamp_glow", { "normal", "soft", "bright" }, "Lamp glow", "How strongly the light shines." },
    { "lamp_speed", { "normal", "slow", "fast" }, "Cursor speed", "How quickly the light follows your choice." },
    { "ring", { "on", "off" }, "Ring when choosing", "A ring of light rolls out when you press Enter." },
    { "shine", { "on", "off" }, "Letters shine near the lamp", "Letters close to the light glow brighter." },
    { "diamond", { "off", "on" }, "Diamond mark", "The carved diamond beside the chosen word." },
    { "picture", { "none", "moon" }, "Picture", "NONE, MOON, the path of your own picture (PNG or JPEG), or run COMMAND: a script that prints a picture's path." },
    { "picture_every", { "never", "10", "30", "60", "300" }, "Picture again every (seconds)",
      "When the picture is a script (run COMMAND): how often it runs again while the menu is open. It always runs when the menu opens." },
    { "idle", { "5", "1", "2", "10", "15", "30", "never" }, "Idle blow-away (minutes)",
      "After this long without a key, the words blow away. Any key brings them back." },
    { "waking", { "gather", "appear" }, "Waking up", "GATHER: the words gather out of sand. APPEAR: they just show." },
    { "night_light", { "off", "warm", "warmer" }, "Night light", "Warmer light for the evening." },
    { "sounds", { "off", "on" }, "Menu sounds", "Soft sounds when moving and choosing." },
    { "sound_volume", { "50", "10", "25", "75", "100" }, "Sound volume (%)", "How loud the menu sounds are." },
    { "red_alert", { "black-and-white", "dark-red" }, "Alert colour", "Alerts and errors in black and white (the default), or dark red." },
    { "smoothness", { "60", "30" }, "Smoothness (frames a second)", "30 saves battery; 60 is smoother." },
    { "font", { "default" }, "Font", "DEFAULT: Lantern's own letters (fonts/lantern.ttf), else DejaVu. Or the path of any TTF/OTF font." },
    { "font_size", { "normal", "small", "big", "huge" }, "Text size", "How big the letters are." },
    { "back_key", { "Escape", "BackSpace", "q", "grave" }, "Back key",
      "Goes back: from the menu to the program you were in, and from a page to the one before." },
    { "close_key", { "Delete", "x", "w", "BackSpace" }, "Close key",
      "In CONTINUE's list: closes the chosen program." },
    { "keyboard_layout", { "default" }, "Keyboard layout (desktop)",
      "On the Lantern desktop: the keyboard's layout, like us, gb, de, fr, in, or two: us,ru (Alt+Shift switches). DEFAULT: $XKB_DEFAULT_LAYOUT, else us." },
    { "void", { "#000000" }, "Colour: background", "Shadow face: the ground everything stands on." },
    { "shade", { "#1c1c1c" }, "Colour: chosen row", "The band behind the chosen row." },
    { "mist", { "#8c8c8c" }, "Colour: dim", "Dim text and inactive things." },
    { "text", { "#dcdcdc" }, "Colour: text", "Normal text." },
    { "pale", { "#ffffff" }, "Colour: bright", "The chosen thing and bright text." },
};
const int NLOOK = sizeof LOOK / sizeof LOOK[0];

static const char *ROW_KINDS[] = { "action", "toggle", "slider", "choice", "text", "show", "link",
                                   "section", "note", "meter", "table" };

/* ------------------------------------------------------------------ where lantern.conf is */
/* LANTERN_CONF, or ~/.config/shadow/lantern.conf */
const char *conf_path(void) {
    static char p[512];
    const char *e = getenv("LANTERN_CONF");
    if (e && *e) return e;
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x) snprintf(p, sizeof p, "%s/shadow/lantern.conf", x);
    else snprintf(p, sizeof p, "%s/.config/shadow/lantern.conf", h ? h : "/root");
    return p;
}

/* ------------------------------------------------------------------ the look: its settings and their choices (the LOOK table above) */
/* which LOOK entry KEY is (-1: none) */
int look_index(const char *key) {
    for (int i = 0; i < NLOOK; i++) if (!strcmp(LOOK[i].key, key)) return i;
    return -1;
}
/* settings that take any value (a path, a colour) rather than one of their choices */
bool look_free(const char *key) {
    return !strcmp(key, "picture") || !strcmp(key, "font") || !strcmp(key, "void") || !strcmp(key, "shade")
        || !strcmp(key, "mist") || !strcmp(key, "text") || !strcmp(key, "pale");
}
const char *conf_look(Conf *c, const char *key) { int i = look_index(key); return i < 0 ? "" : c->look[i]; }

/* is VALUE allowed for look KEY? if not, WHY says what is */
int conf_check_look(const char *key, const char *value, char *why, int n) {
    int i = look_index(key);
    if (i < 0) { snprintf(why, n, "look has no `%s`", key); return -1; }
    if (strchr(value, '\n') || strchr(value, '\r') || strlen(value) >= 128) { snprintf(why, n, "look %s: one line, under 128 letters", key); return -1; }
    if (key[0] && strchr("vsmtp", key[0]) && look_free(key) && strcmp(key, "picture")) {
        if (!strcmp(key, "void") || !strcmp(key, "shade") || !strcmp(key, "mist") || !strcmp(key, "text") || !strcmp(key, "pale")) {
            if (strlen(value) != 7 || value[0] != '#') { snprintf(why, n, "look %s: a colour is written like #1c1c1c", key); return -1; }
            for (int k = 1; k < 7; k++) if (!isxdigit((unsigned char) value[k])) { snprintf(why, n, "look %s: a colour is written like #1c1c1c", key); return -1; }
        }
    }
    if (look_free(key)) return 0;
    for (int k = 0; k < 12 && LOOK[i].choices[k]; k++) if (!strcmp(LOOK[i].choices[k], value)) return 0;
    char list[256] = "";
    for (int k = 0; k < 12 && LOOK[i].choices[k]; k++) { strcat(list, LOOK[i].choices[k]); strcat(list, " "); }
    snprintf(why, n, "look %s: choose one of %s", key, list);
    return -1;
}

/* ------------------------------------------------------------------ reading a line */
/* " # note": a # standing alone (space or start before, space or end after) starts a note */
static void strip_note(char *s) {
    char q = 0;
    for (char *p = s; *p; p++) {
        if (*p == '\\' && p[1] == '#') { memmove(p, p + 1, strlen(p)); continue; }
        if (q) { if (*p == q) q = 0; continue; }
        if ((*p == '\'' || *p == '"') && (p == s || p[-1] == ' ' || p[-1] == '\t')) { q = *p; continue; }   /* a word in quotes (not Don't) */
        if (*p == '#' && (p == s || p[-1] == ' ' || p[-1] == '\t') && (p[1] == 0 || p[1] == ' ' || p[1] == '\t')) { *p = 0; break; }
    }
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char) e[-1])) *--e = 0;
}

static char *skipw(char *s) { while (*s == ' ' || *s == '\t') s++; return s; }
static char *after_word(char *s) { s = skipw(s); while (*s && *s != ' ' && *s != '\t') s++; return skipw(s); }

static int words(char *s, char out[][48], int max) {        /* quotes keep words together */
    int n = 0;
    s = skipw(s);
    while (*s && n < max) {
        char *o = out[n]; int k = 0;
        if (*s == '"' || *s == '\'') {
            char q = *s++;
            while (*s && *s != q && k < 47) o[k++] = *s++;
            if (*s == q) s++;
        } else while (*s && *s != ' ' && *s != '\t' && k < 47) o[k++] = *s++;
        o[k] = 0; n++;
        s = skipw(s);
    }
    return n;
}

#define ERR(...) do { if (c->nerrors < 64) snprintf(c->errors[c->nerrors++], 256, __VA_ARGS__); } while (0)

typedef struct { int section; Tab *tab; Page *page; Row *row; Menu *menu; } State;
enum { S_NONE, S_LOOK, S_KEYS, S_START, S_MENU, S_CORNER, S_TAB, S_EVENTS };

/* ------------------------------------------------------------------ finding things */
/* a tab by name (any case) */
static Tab *find_tab(Conf *c, const char *name) {
    for (int i = 0; i < c->ntabs; i++) if (!strcasecmp(c->tabs[i].name, name)) return &c->tabs[i];
    return NULL;
}
/* a menu by name (any case) */
Menu *conf_menu(Conf *c, const char *name) {
    for (int i = 0; i < c->nmenus; i++) if (!strcasecmp(c->menus[i].name, name)) return &c->menus[i];
    return NULL;
}

static void read_file(Conf *c, const char *path, State *st, int depth);   /* (below: includes call it back) */

/* ------------------------------------------------------------------ one line of the file: what it is depends on its first word and the section it's in */
static void one_line(Conf *c, char *line, const char *where, const char *path, State *st, int depth) {
    char first[64] = "";
    sscanf(line, "%63s", first);
    char *rest = after_word(line);
    if (!strcmp(first, "include")) {
        if (!*rest) { ERR("%s: include needs a file", where); return; }
        char pat[1024];
        if (rest[0] == '~') snprintf(pat, sizeof pat, "%s%s", getenv("HOME") ? getenv("HOME") : "", rest + 1);
        else if (rest[0] != '/') { char d[512]; snprintf(d, sizeof d, "%s", path); char *sl = strrchr(d, '/'); if (sl) *sl = 0; snprintf(pat, sizeof pat, "%s/%s", d, rest); }
        else snprintf(pat, sizeof pat, "%s", rest);
        glob_t g;
        if (glob(pat, 0, NULL, &g) == 0) { for (size_t i = 0; i < g.gl_pathc; i++) read_file(c, g.gl_pathv[i], st, depth + 1); globfree(&g); }
        return;
    }
    if (!*rest && (!strcmp(first, "look") || !strcmp(first, "keys") || !strcmp(first, "start") || !strcmp(first, "corner") || !strcmp(first, "events"))) {
        st->section = !strcmp(first, "look") ? S_LOOK : !strcmp(first, "keys") ? S_KEYS : !strcmp(first, "start") ? S_START
                    : !strcmp(first, "events") ? S_EVENTS : S_CORNER;
        st->tab = NULL; st->page = NULL; st->row = NULL;
        return;
    }
    if (!strcmp(first, "menu")) {
        const char *name = *rest ? rest : "main";
        Menu *m = conf_menu(c, name);
        if (!m) {
            c->menus = realloc(c->menus, sizeof *c->menus * (c->nmenus + 1));
            m = &c->menus[c->nmenus++]; memset(m, 0, sizeof *m);
            snprintf(m->name, sizeof m->name, "%s", name);
        }
        st->section = S_MENU; st->menu = m; st->tab = NULL; st->page = NULL; st->row = NULL;
        return;
    }
    if (!strcmp(first, "tab")) {
        if (!*rest) { ERR("%s: tab needs a name, like: tab NETWORK", where); return; }
        Tab *t = find_tab(c, rest);
        if (!t) {
            c->tabs = realloc(c->tabs, sizeof *c->tabs * (c->ntabs + 1));
            t = &c->tabs[c->ntabs++]; memset(t, 0, sizeof *t);
            snprintf(t->name, sizeof t->name, "%s", rest); snprintf(t->where, sizeof t->where, "%s", where);
        }
        st->section = S_TAB; st->tab = t; st->page = NULL; st->row = NULL;
        return;
    }
    if (!strcmp(first, "page")) {
        if (!st->tab) { ERR("%s: a page must be inside a tab: write `tab NAME` above it", where); return; }
        if (!*rest) { ERR("%s: page needs a name", where); return; }
        Tab *t = st->tab;
        t->pages = realloc(t->pages, sizeof *t->pages * (t->npages + 1));
        Page *p = &t->pages[t->npages++]; memset(p, 0, sizeof *p);
        snprintf(p->name, sizeof p->name, "%s", rest); snprintf(p->where, sizeof p->where, "%s", where);
        char *slash = strchr(p->name, '/');                /* page PARENT / NAME: a sub-page */
        if (slash) {
            char *n = slash + 1; while (*n == ' ' || *n == '\t') n++;
            *slash = 0; for (char *e = slash; e > p->name && (e[-1] == ' ' || e[-1] == '\t');) *--e = 0;
            snprintf(p->parent, sizeof p->parent, "%s", p->name);
            memmove(p->name, n, strlen(n) + 1);
        }
        st->page = p; st->row = NULL;
        return;
    }
    switch (st->section) {
    case S_LOOK: {
        char why[256];
        if (!*rest) { ERR("%s: look: `%s` needs a value", where, first); return; }
        if (!strcmp(first, "transitions") && !strcmp(rest, "on")) rest = "everywhere";   /* the old name */
        if (conf_check_look(first, rest, why, sizeof why)) { ERR("%s: %s", where, why); return; }
        snprintf(c->look[look_index(first)], 128, "%s", rest);
        return; }
    case S_KEYS: {                                   /* bind COMBO WHAT: the Lantern desktop's keys */
        char combo[64] = ""; char *what = after_word(rest);
        if (strcmp(first, "bind") || sscanf(rest, "%63s", combo) != 1 || !*what) { ERR("%s: in keys, each line is: bind KEYS WHAT, like: bind Super+i flip", where); return; }
        c->binds = realloc(c->binds, sizeof *c->binds * (c->nbinds + 1));
        Bind *b = &c->binds[c->nbinds++];
        snprintf(b->combo, sizeof b->combo, "%s", combo); snprintf(b->cmd, sizeof b->cmd, "%s", what);
        return; }
    case S_START:                                    /* run CMD: once, when the Lantern desktop starts */
        if (strcmp(first, "run") || !*rest) { ERR("%s: in start, each line is: run COMMAND", where); return; }
        c->starts = realloc(c->starts, sizeof *c->starts * (c->nstarts + 1));
        snprintf(c->starts[c->nstarts++], 512, "%s", rest);
        return;
    case S_MENU:
        if (!strcmp(first, "word")) {
            char w[2][48]; char tmp[512]; snprintf(tmp, sizeof tmp, "%s", rest);
            if (words(tmp, w, 1) < 1) { ERR("%s: word needs a name and what it does", where); return; }
            /* the word may be quoted ("SWITCH OFF"); the action is everything after it */
            char *a = skipw(rest);
            if (*a == '"' || *a == '\'') { char q = *a++; while (*a && *a != q) a++; if (*a) a++; }
            else while (*a && *a != ' ' && *a != '\t') a++;
            a = skipw(a);
            Menu *m = st->menu;
            m->words = realloc(m->words, sizeof *m->words * (m->nwords + 1));
            Word *wd = &m->words[m->nwords++];
            snprintf(wd->word, sizeof wd->word, "%s", w[0]);
            snprintf(wd->action, sizeof wd->action, "%s", *a ? a : "back");
            return;
        }
        if (!strcmp(first, "open")) return;            /* (old name for where CONTINUE goes; CONTINUE does it now) */
        ERR("%s: in a menu, each line is: word NAME WHAT-IT-DOES", where);
        return;
    case S_EVENTS: {                                 /* on EVENT WHAT | every SECONDS WHAT | watch SECONDS COMMAND then WHAT */
        Hook h; memset(&h, 0, sizeof h);
        if (!strcmp(first, "on")) {
            h.kind = EV_ON;
            if (sscanf(rest, "%31s", h.event) != 1 || !*after_word(rest)) { ERR("%s: on EVENT WHAT, like: on alert flip", where); return; }
            snprintf(h.what, sizeof h.what, "%s", after_word(rest));
        } else if (!strcmp(first, "every")) {
            h.kind = EV_EVERY; h.every = atof(rest);
            if (h.every < 0.5 || !*after_word(rest)) { ERR("%s: every SECONDS WHAT, like: every 4 ring", where); return; }
            snprintf(h.what, sizeof h.what, "%s", after_word(rest));
        } else if (!strcmp(first, "watch")) {
            h.kind = EV_WATCH; h.every = atof(rest);
            char *cmd = after_word(rest), *then = strstr(cmd, " then ");
            if (h.every < 0.5 || !then || then == cmd) { ERR("%s: watch SECONDS COMMAND then WHAT, like: watch 5 cat /sys/class/power_supply/AC/online then ring", where); return; }
            snprintf(h.cmd, sizeof h.cmd, "%.*s", (int) (then - cmd), cmd);
            snprintf(h.what, sizeof h.what, "%s", skipw(then + 6));
        } else { ERR("%s: in events, each line is: on EVENT WHAT, every SECONDS WHAT, or watch SECONDS COMMAND then WHAT", where); return; }
        c->hooks = realloc(c->hooks, sizeof *c->hooks * (c->nhooks + 1));
        c->hooks[c->nhooks++] = h;
        return; }
    case S_CORNER: {
        static const char *names[] = { "top-left", "top-right", "bottom-left", "bottom-right" };
        int k = -1; for (int i = 0; i < 4; i++) if (!strcmp(first, names[i])) k = i;
        if (k < 0) { ERR("%s: a corner line is: top-left|top-right|bottom-left|bottom-right [every SECONDS] COMMAND", where); return; }
        Corner cn = { k, 0, "" };
        char *r = rest;
        if (!strncmp(r, "every ", 6)) { cn.every = atof(r + 6); r = after_word(after_word(r)); }
        snprintf(cn.cmd, sizeof cn.cmd, "%s", r);
        if (c->ncorners >= 8) { ERR("%s: at most 8 corner lines", where); return; }
        c->corners = realloc(c->corners, sizeof *c->corners * (c->ncorners + 1));
        c->corners[c->ncorners++] = cn;
        return; }
    default: break;
    }
    if (!strcmp(first, "every") && st->page && !st->row) { st->page->every = atof(rest); if (st->page->every < 0.5) st->page->every = 0.5; return; }
    if (!strcmp(first, "admin") && st->page && !st->row) { st->page->admin = true; return; }   /* a live page's `do` as the system */
    if (!strcmp(first, "confirm") && st->page && !st->row) { st->page->confirm = true; return; }   /* ... after Enter twice */
    if ((!strcmp(first, "rows") || !strcmp(first, "do")) && st->page && !st->row) {
        if (!*rest) { ERR("%s: `%s` needs a command", where, first); return; }
        char **slot = first[0] == 'r' ? &st->page->rows_cmd : &st->page->do_cmd;
        free(*slot); *slot = strdup(rest);
        return;
    }
    if (!strcmp(first, "about")) {
        if (!st->page) { ERR("%s: about belongs to a page", where); return; }
        snprintf(st->page->about, sizeof st->page->about, "%s", rest);
        return;
    }
    for (int k = 0; k < NKINDS; k++) if (!strcmp(first, ROW_KINDS[k])) {
        if (!st->page) { ERR("%s: a %s row must be inside a page", where, first); return; }
        if (!*rest) { ERR("%s: %s needs a name", where, first); return; }
        Page *p = st->page;
        p->rows = realloc(p->rows, sizeof *p->rows * (p->nrows + 1));
        Row *r = &p->rows[p->nrows++]; memset(r, 0, sizeof *r);
        r->kind = k; r->lo = 0; r->hi = 100; r->step = 1;
        snprintf(r->label, sizeof r->label, "%s", rest); snprintf(r->where, sizeof r->where, "%s", where);
        if (k == K_NOTE) r->help = strdup(rest);        /* a note's words can be longer than a label */
        st->row = r;
        return;
    }
    Row *r = st->row;
    if (!strcmp(first, "details")) {
        if (!r) { ERR("%s: `details` belongs to a row", where); return; }
        if (!*rest) { ERR("%s: `details` needs a command", where); return; }
        free(r->details); r->details = strdup(rest);
        return;
    }
    if (!strcmp(first, "read") || !strcmp(first, "set") || !strcmp(first, "run") || !strcmp(first, "help") || !strcmp(first, "to")) {
        if (!r) { ERR("%s: `%s` belongs to a row: write a row (like `slider Volume`) above it", where, first); return; }
        if (!*rest) { ERR("%s: `%s` needs something after it", where, first); return; }
        char **slot = first[0] == 'r' ? (first[1] == 'e' ? &r->read : &r->run) : first[0] == 's' ? &r->set : first[0] == 'h' ? &r->help : &r->to;
        free(*slot); *slot = strdup(rest);
        return;
    }
    if (!r && (!strcmp(first, "range") || !strcmp(first, "choices") || !strcmp(first, "marks") || !strcmp(first, "style")
               || !strcmp(first, "every") || !strcmp(first, "admin") || !strcmp(first, "secret") || !strcmp(first, "confirm")
               || !strcmp(first, "timeout"))) {
        ERR("%s: `%s` belongs to a row", where, first); return;
    }
    if (!strcmp(first, "range")) {
        double a, b, s = 1;
        int n = sscanf(rest, "%lf %lf %lf", &a, &b, &s);
        if (n < 2 || b <= a) { ERR("%s: range is: range LOWEST HIGHEST [STEP], HIGHEST bigger", where); return; }
        r->lo = a; r->hi = b; r->step = n > 2 && s > 0 ? s : 1;
    } else if (!strcmp(first, "choices")) {
        char tmp[1024]; snprintf(tmp, sizeof tmp, "%s", rest);
        r->nch = words(tmp, r->choices, MAXCH);
        if (!r->nch) ERR("%s: choices needs at least one choice", where);
    } else if (!strcmp(first, "marks")) {
        char tmp[1024]; snprintf(tmp, sizeof tmp, "%s", rest);
        r->nmarks = words(tmp, r->marks, MAXCH);
    } else if (!strcmp(first, "style")) {
        if (!strcmp(rest, "bars")) r->bars = true;
        else if (strcmp(rest, "words")) ERR("%s: style is: style words   or   style bars", where);
    } else if (!strcmp(first, "every")) {
        r->every = atof(rest); if (r->every < 0.5) r->every = 0.5;
    } else if (!strcmp(first, "admin")) {                      /* admin: set/run as the system; admin all: reading too */
        r->admin = true;
        if (!strcmp(rest, "all")) r->admin_read = true;
        else if (*rest) ERR("%s: admin is: admin   or   admin all", where);
    }
    else if (!strcmp(first, "secret")) r->secret = true;
    else if (!strcmp(first, "confirm")) r->confirm = true;
    else if (!strcmp(first, "timeout")) {
        r->timeout = atoi(rest);
        if (r->timeout < 1 || r->timeout > 7200) { ERR("%s: timeout is in seconds, 1 to 7200", where); r->timeout = 0; }
    }
    else ERR("%s: Lantern doesn't know `%s`", where, first);
}

/* ------------------------------------------------------------------ a whole file (and the files it includes) */
/* read PATH line by line; includes go up to 8 deep */
static void read_file(Conf *c, const char *path, State *st, int depth) {
    if (depth > 8) { ERR("%s: too many includes inside includes", path); return; }
    FILE *f = fopen(path, "r");
    if (!f) { ERR("%s: can't read this file", path); return; }
    if (c->nfiles < 16) snprintf(c->files[c->nfiles++], 512, "%s", path);
    const char *base = strrchr(path, '/'); base = base ? base + 1 : path;
    char *line = NULL; size_t lcap = 0; int n = 0;
    while (getline(&line, &lcap, f) > 0) {
        n++;
        char *s = skipw(line);
        if (!*s || *s == '#' || *s == '\n') continue;
        strip_note(s);
        if (!*s) continue;
        char where[64]; snprintf(where, sizeof where, "%.48s:%d", base, n);
        one_line(c, s, where, path, st, depth);
    }
    free(line);
    fclose(f);
}

/* ------------------------------------------------------------------ after reading: what each row still needs, and sub-pages */
/* mistakes a row can't work with go to PROBLEMS; sub-pages get a row in their parent that opens them */
static void check_rows(Conf *c) {
    for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
        Row *r = &c->tabs[t].pages[p].rows[i];
        const char *k = ROW_KINDS[r->kind];
        if (r->kind == K_ACTION && !r->run) ERR("%s: %s %s: an action needs `run COMMAND`", r->where, k, r->label);
        if ((r->kind == K_TOGGLE || r->kind == K_SLIDER || r->kind == K_CHOICE || r->kind == K_TEXT) && !r->set)
            ERR("%s: %s %s: needs `set COMMAND` ({value} is where the new value goes)", r->where, k, r->label);
        if (r->kind == K_SHOW && !r->read) ERR("%s: show %s: needs `read COMMAND`", r->where, r->label);
        if (r->kind == K_CHOICE && !r->nch) ERR("%s: choice %s: needs `choices A B C`", r->where, r->label);
        if (r->kind == K_LINK && !r->to) ERR("%s: link %s: needs `to TAB / PAGE`", r->where, r->label);
        if (r->kind == K_CHOICE && r->nmarks && r->nmarks != r->nch) ERR("%s: choice %s: marks and choices go one to one", r->where, r->label);
        if (r->kind == K_TOGGLE && !r->nch) { r->nch = 2; strcpy(r->choices[0], "on"); strcpy(r->choices[1], "off"); }
        if ((r->kind == K_METER || r->kind == K_TABLE) && !r->read) ERR("%s: %s %s: needs `read COMMAND`", r->where, k, r->label);
    }
    /* sub-pages (page PARENT / NAME): the parent must be there, and gets a row that opens it (unless it has one) */
    for (int t = 0; t < c->ntabs; t++) for (int p = 0; p < c->tabs[t].npages; p++) {
        Page *sub = &c->tabs[t].pages[p];
        if (!sub->parent[0]) continue;
        Page *par = NULL;
        for (int q = 0; q < c->tabs[t].npages; q++) if (q != p && !strcasecmp(c->tabs[t].pages[q].name, sub->parent)) par = &c->tabs[t].pages[q];
        if (!par) { ERR("%s: page %s / %s: there's no page %s in %s", sub->where, sub->parent, sub->name, sub->parent, c->tabs[t].name); sub->parent[0] = 0; continue; }
        char to[200]; snprintf(to, sizeof to, "%s / %s", c->tabs[t].name, sub->name);
        bool linked = false;
        for (int i = 0; i < par->nrows; i++) if (par->rows[i].kind == K_LINK && par->rows[i].to && !strcasecmp(par->rows[i].to, to)) linked = true;
        if (linked) continue;
        par->rows = realloc(par->rows, sizeof *par->rows * (par->nrows + 1));
        Row *r = &par->rows[par->nrows++]; memset(r, 0, sizeof *r);
        r->kind = K_LINK; r->to = strdup(to); snprintf(r->label, sizeof r->label, "%s", sub->name);
        snprintf(r->where, sizeof r->where, "%s", sub->where);
        if (sub->about[0]) r->help = strdup(sub->about);
    }
}

/* ------------------------------------------------------------------ loading and freeing */
/* read lantern.conf (never fails: what's wrong is in ->errors) */
Conf *conf_load(const char *path) {
    Conf *c = calloc(1, sizeof *c);
    for (int i = 0; i < NLOOK; i++) snprintf(c->look[i], 128, "%s", LOOK[i].choices[0]);
    State st = { 0 };
    read_file(c, path, &st, 0);
    check_rows(c);
    if (!conf_menu(c, "main")) {                     /* no menu written: the starter words */
        c->menus = realloc(c->menus, sizeof *c->menus * (c->nmenus + 1));
        Menu *m = &c->menus[c->nmenus++]; memset(m, 0, sizeof *m);
        strcpy(m->name, "main");
        const char *w[][2] = { { "CONTINUE", "continue" }, { "SETTINGS", "panel" }, { "GUIDES", "info" }, { "POWER", "menu POWER" } };
        m->words = calloc(4, sizeof *m->words); m->nwords = 4;
        for (int i = 0; i < 4; i++) { strcpy(m->words[i].word, w[i][0]); strcpy(m->words[i].action, w[i][1]); }
    }
    if (!conf_menu(c, "POWER") && !conf_menu(c, "SLUMBER")) {   /* (SLUMBER: its old name) */
        c->menus = realloc(c->menus, sizeof *c->menus * (c->nmenus + 1));
        Menu *m = &c->menus[c->nmenus++]; memset(m, 0, sizeof *m);
        strcpy(m->name, "POWER");
        const char *w[][2] = { { "SLEEP", "run loginctl suspend" }, { "RESTART", "run loginctl reboot" }, { "SHUT DOWN", "run loginctl poweroff" }, { "BACK", "back" } };
        m->words = calloc(4, sizeof *m->words); m->nwords = 4;
        for (int i = 0; i < 4; i++) { strcpy(m->words[i].word, w[i][0]); strcpy(m->words[i].action, w[i][1]); }
    }
    return c;
}

/* free everything conf_load made */
void conf_free(Conf *c) {
    if (!c) return;
    for (int t = 0; t < c->ntabs; t++) {
        for (int p = 0; p < c->tabs[t].npages; p++) {
            for (int i = 0; i < c->tabs[t].pages[p].nrows; i++) {
                Row *r = &c->tabs[t].pages[p].rows[i];
                free(r->read); free(r->set); free(r->run); free(r->help); free(r->to); free(r->value0); free(r->details);
            }
            free(c->tabs[t].pages[p].rows); free(c->tabs[t].pages[p].rows_cmd); free(c->tabs[t].pages[p].do_cmd);
        }
        free(c->tabs[t].pages);
    }
    for (int m = 0; m < c->nmenus; m++) free(c->menus[m].words);
    free(c->menus); free(c->corners); free(c->tabs); free(c->binds); free(c->starts); free(c->hooks); free(c);
}

/* change one look line in the file itself, keeping every other line and note */

/* ------------------------------------------------------------------ APPEARANCE: writing one look setting back into the file */
/* the file that holds the `look` section: the main file, or the first included one that has it */
static bool has_look(const char *path) {
    FILE *f = fopen(path, "r"); if (!f) return false;
    char *line = NULL; size_t cap = 0; bool yes = false;
    while (!yes && getline(&line, &cap, f) > 0) { char *s = skipw(line); s[strcspn(s, " \t\r\n")] = 0; if (!strcmp(s, "look")) yes = true; }
    free(line); fclose(f);
    return yes;
}

int conf_write_look(const char *main_path, const char *key, const char *value) {
    char why[256]; if (conf_check_look(key, value, why, sizeof why)) return -1;
    Conf *c = conf_load(main_path);                              /* look may live in an included file: write there */
    char chosen[512]; snprintf(chosen, sizeof chosen, "%s", main_path);
    for (int i = 0; i < c->nfiles; i++) if (has_look(c->files[i])) { snprintf(chosen, sizeof chosen, "%s", c->files[i]); break; }
    conf_free(c);
    char real[4096]; const char *path = realpath(chosen, real) ? real : chosen;   /* a link: change the file it points at */
    FILE *f = fopen(path, "r");
    char **lines = NULL; int n = 0; char *buf = NULL; size_t bcap = 0;
    if (f) { while (getline(&buf, &bcap, f) > 0) { buf[strcspn(buf, "\n")] = 0; lines = realloc(lines, sizeof *lines * (n + 1)); lines[n++] = strdup(buf); } fclose(f); }
    free(buf);
    int start = -1;
    for (int i = 0; i < n; i++) { char *s = skipw(lines[i]); if (!strcmp(s, "look")) { start = i; break; } }
    char nl[256]; snprintf(nl, sizeof nl, "  %s  %s", key, value);
    int at = -1, insert = -1;
    if (start < 0) insert = 0;
    else {
        int i = start + 1;
        for (; i < n; i++) {
            char w[64] = ""; char *s = skipw(lines[i]);
            if (*s == '#') continue;
            sscanf(s, "%63s", w);
            if (!strcmp(w, "look") || !strcmp(w, "keys") || !strcmp(w, "tab") || !strcmp(w, "include") || !strcmp(w, "menu")
                || !strcmp(w, "start") || !strcmp(w, "corner") || !strcmp(w, "page") || !strcmp(w, "events")) break;
            if (!strcmp(w, key)) { at = i; break; }
        }
        if (at < 0) insert = start + 1;
    }
    char tmp[4200]; snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE *o = fopen(tmp, "w");
    if (!o) return -1;
    if (start < 0) fprintf(o, "look\n%s\n\n", nl);
    for (int i = 0; i < n; i++) {
        if (i == insert && start >= 0) fprintf(o, "%s\n", nl);
        fprintf(o, "%s\n", i == at ? nl : lines[i]);
        free(lines[i]);
    }
    if (insert == n && start >= 0) fprintf(o, "%s\n", nl);
    free(lines);
    fclose(o);
    return rename(tmp, path);
}

/* ------------------------------------------------------------------ reading values commands print */
/* on, yes, true, 1, enabled */
bool is_on(const char *s) {
    char w[16] = ""; sscanf(s ? s : "", "%15s", w);
    for (char *p = w; *p; p++) *p = tolower((unsigned char) *p);
    return !strcmp(w, "on") || !strcmp(w, "yes") || !strcmp(w, "true") || !strcmp(w, "1") || !strcmp(w, "enabled") || !strcmp(w, "y");
}

/* the first number in S */
bool number(const char *s, double *out) {
    for (; s && *s; s++) if (isdigit((unsigned char) *s) || ((*s == '-' || *s == '.') && isdigit((unsigned char) s[1]))) { *out = strtod(s, NULL); return true; }
    return false;
}

/* {value} becomes the value, safely quoted; a secret row's value only ever reaches the command as $FATE_VALUE */

/* ------------------------------------------------------------------ putting a value into a command, safely */
/* Put VALUE where {KEY} is in CMD so that the shell always takes it as plain text, wherever {KEY} sits: outside
   quotes it's put in '...'; inside "..." its \ " $ ` are escaped; inside '...' the quote is closed around it.
   With ENV (a variable's name), "$ENV" goes in instead, so the value never enters the command at all. */
static char *fill_key(const char *cmd, const char *key, const char *value, const char *env) {
    size_t klen = strlen(key), vlen = value ? strlen(value) : 0, cap = strlen(cmd) + 64, len = 0;
    for (const char *p = cmd; (p = strstr(p, key)); p += klen) cap += vlen * 4 + 32;
    char *out = malloc(cap);
    char q = 0;                                                  /* 0: outside quotes, or the quote we're inside */
    #define PUT(c) (out[len++] = (c))
    for (const char *p = cmd; *p;) {
        if (!strncmp(p, key, klen)) {
            if (env) {
                const char *f = !q ? "\"$%s\"" : q == '"' ? "${%s}" : "'\"$%s\"'";
                len += snprintf(out + len, cap - len, f, env);
            } else if (q == '"') {
                for (size_t i = 0; i < vlen; i++) { if (strchr("\\\"$`", value[i])) PUT('\\'); PUT(value[i]); }
            } else {                                             /* outside, or inside '...': both end up in '...' */
                if (!q) PUT('\'');
                for (size_t i = 0; i < vlen; i++) { if (value[i] == '\'') { PUT('\''); PUT('\\'); PUT('\''); } PUT(value[i]); }
                if (!q) PUT('\'');
            }
            p += klen; continue;
        }
        char c = *p++;
        if (q != '\'' && c == '\\' && *p) { PUT(c); PUT(*p++); continue; }   /* \x: x is plain, quote or not */
        if (!q && (c == '\'' || c == '"')) q = c;
        else if (q && c == q) q = 0;
        PUT(c);
    }
    #undef PUT
    out[len] = 0;
    return out;
}

/* {value}: as plain text, or (secret, and always for admin commands) as "$FATE_VALUE", never in the command */
char *fill(const char *cmd, const char *value, bool secret) { return fill_key(cmd, "{value}", value, secret ? "FATE_VALUE" : NULL); }

/* an admin live page's `do`: {action} goes in as {value}, so lantern-admin can approve the command itself (the
   same text whatever the action) and the action reaches it the safe way, as "$FATE_VALUE" */
char *do_as_admin(const char *do_cmd) {
    char *out = malloc(strlen(do_cmd) + 1); size_t len = 0;
    for (const char *p = do_cmd; *p;) {
        if (!strncmp(p, "{action}", 8)) { memcpy(out + len, "{value}", 7); len += 7; p += 8; }
        else out[len++] = *p++;
    }
    out[len] = 0;
    return out;
}

/* {action}: a live page's row's action, for the page's `do` command */
char *fill_action(const char *cmd, const char *action) { return fill_key(cmd, "{action}", action, NULL); }

/* S in single quotes, for building a shell command around a path */
char *shell_quote(const char *s) { return fill_key("{x}", "{x}", s, NULL); }

/* the folder for lantern's sockets and scratch files: $XDG_RUNTIME_DIR, or /tmp/lantern-UID, which must be ours and
   private (another user could otherwise make it first and listen in); NULL if neither can be had */
const char *runtime_dir(void) {
    static char dir[300];
    const char *d = getenv("XDG_RUNTIME_DIR");
    if (d && *d) { snprintf(dir, sizeof dir, "%s", d); return dir; }
    snprintf(dir, sizeof dir, "/tmp/lantern-%d", (int) getuid());
    mkdir(dir, 0700);
    struct stat st;
    if (lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077)) return NULL;
    return dir;
}

/* ------------------------------------------------------------------ naming a command (lantern-admin) */
/* FNV-1a: a short stable name for a command, so lantern-admin can find an approved one */
unsigned long long cmd_hash(const char *cmd) {
    unsigned long long h = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *) cmd; *p; p++) { h ^= *p; h *= 1099511628211ULL; }
    return h;
}
