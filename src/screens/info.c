/* screens/info.c: GUIDES, the guide reader. A folder of shelves (sub-folders), each with guides (.md or .txt).
 * Q E change shelf, up/down choose a guide, right reads it, F finds a word in every guide.
 * The folder: the word's own (info DIR), $LANTERN_INFO, or info/ next to the program. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------------ reading the shelves */
static int cmpstr(const void *a, const void *b) { return strcmp((const char *) a, (const char *) b); }
/* a guide's title: its first "# " line, or its file name */
static void info_title(const char *path, char *out, int n) {
    FILE *f = fopen(path, "r"); char l[512];
    const char *b = strrchr(path, '/'); snprintf(out, n, "%s", b ? b + 1 : path);
    char *dot = strrchr(out, '.'); if (dot) *dot = 0;
    if (!f) return;
    while (fgets(l, sizeof l, f)) if (l[0] == '#' && l[1] == ' ') { l[strcspn(l, "\n")] = 0; snprintf(out, n, "%s", l + 2); break; }
    fclose(f);
}
/* does the file at PATH contain Q (any case)? */
static bool contains_ci(const char *path, const char *q) {
    if (!*q) return true;
    FILE *f = fopen(path, "r"); if (!f) return false;
    char l[1024]; bool hit = false;
    while (!hit && fgets(l, sizeof l, f)) if (strcasestr(l, q)) hit = true;
    fclose(f); return hit;
}
void info_list(void) {                 /* the guides on this shelf (or, while finding, on every shelf) */
    S.nguides = 0;
    for (int sh = 0; sh < S.nshelves; sh++) {
        if (!S.query[0] && sh != S.shelf) continue;
        char d[700]; snprintf(d, sizeof d, "%s/%s", S.info_dir, S.shelves[sh]);
        struct dirent **list; int n = scandir(d, &list, NULL, alphasort);   /* the shelf's files, in name order */
        for (int i = 0; i < n; i++) {
            char name[256]; snprintf(name, sizeof name, "%s", list[i]->d_name); free(list[i]);
            if (S.nguides >= 256 || (!strstr(name, ".md") && !strstr(name, ".txt"))) continue;
            snprintf(S.guides[S.nguides], 256, "%.500s/%s", d, name);
            if (!contains_ci(S.guides[S.nguides], S.query)) continue;
            info_title(S.guides[S.nguides], S.gtitle[S.nguides], 96);
            S.nguides++;
        }
        if (n > 0) free(list);
    }
    if (S.guide >= S.nguides) S.guide = 0;
}
void info_load(void) {               /* the chosen guide, wrapped to the reading column */
    for (int i = 0; i < S.nlines; i++) free(S.lines[i]);
    free(S.lines); S.lines = NULL; S.nlines = 0; S.scroll = 0;
    if (!S.nguides) return;
    FILE *f = fopen(S.guides[S.guide], "r"); if (!f) return;
    float base = ui_px() * 0.85f;
    float width = S.W * 0.58f;
    char l[4096]; bool code = false, in_table = false;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\n")] = 0;
        if (!strncmp(l, "```", 3)) { code = !code; continue; }
        char kind = code ? 'c' : l[0] == '#' ? 'h' : (l[0] == '-' || l[0] == '*') && l[1] == ' ' ? 'b' : l[0] == '|' ? 't' : 'p';
        if (kind == 't') {                              /* a table: its line of dashes goes; the first row (the
                                                         * column names) stays grey, each other row reads like a
                                                         * list item: "first — second · third" */
            if (strspn(l, "|-: ") == strlen(l)) continue;
            char row[4096] = "", *c = l + 1; int col = 0;
            if (in_table) snprintf(row, sizeof row, "- ");
            while (*c) {
                char *end = strchr(c, '|'); if (!end) end = c + strlen(c);
                while (*c == ' ' && c < end) c++;
                char *e = end; while (e > c && e[-1] == ' ') e--;
                if (e > c) { size_t n = strlen(row); snprintf(row + n, sizeof row - n, "%s%.*s", col == 0 ? "" : col == 1 ? "  —  " : "  ·  ", (int) (e - c), c); col++; }
                c = *end ? end + 1 : end;
            }
            if (in_table) kind = 'b';
            in_table = true;
            snprintf(l, sizeof l, "%s", row);
        } else in_table = false;
        char *t = l; while (*t == '#') t++; while (*t == ' ' && kind == 'h') t++;
        char clean[4096]; size_t k = 0;                 /* plain words: no ** or ` marks, links as their words */
        for (char *c = t; *c && k < sizeof clean - 1; c++) {
            if (!code && (*c == '*' || *c == '`')) continue;
            if (!code && *c == ']' && c[1] == '(') { while (*c && *c != ')') c++; if (!*c) break; continue; }
            if (!code && *c == '[') continue;
            clean[k++] = *c;
        }
        clean[k] = 0;
        if (kind == 'b') { clean[0] = 0; char tmp[4096]; snprintf(tmp, sizeof tmp, "·  %s", t + 2); k = 0; for (char *c = tmp; *c && k < sizeof clean - 1; c++) { if (*c == '*' || *c == '`') continue; clean[k++] = *c; } clean[k] = 0; }
        /* wrap by measuring words */
        char *w = clean; char cur[4096] = "";
        if (!*w) { S.lines = realloc(S.lines, sizeof *S.lines * (S.nlines + 1)); S.lines[S.nlines++] = strdup("p"); continue; }
        while (*w) {
            char word[512]; int n = 0; while (*w && *w != ' ' && n < 511) word[n++] = *w++; word[n] = 0; while (*w == ' ') w++;
            char test[4096]; snprintf(test, sizeof test, "%s%s%s", cur, *cur ? " " : "", word);
            if (*cur && text_width(test, base * (kind == 'h' ? 1.15f : 1)) > width) {
                char *ln = malloc(strlen(cur) + 2); sprintf(ln, "%c%s", kind, cur);
                S.lines = realloc(S.lines, sizeof *S.lines * (S.nlines + 1)); S.lines[S.nlines++] = ln;
                snprintf(cur, sizeof cur, "%s%s", kind == 'b' ? "   " : "", word);
            } else snprintf(cur, sizeof cur, "%s", test);
        }
        char *ln = malloc(strlen(cur) + 2); sprintf(ln, "%c%s", kind, cur);
        S.lines = realloc(S.lines, sizeof *S.lines * (S.nlines + 1)); S.lines[S.nlines++] = ln;
    }
    fclose(f);
}

/* ------------------------------------------------------------------ opening GUIDES */
/* the shelves are DIR's folders (USING first); open the first guide */
void open_info(const char *dir) {
    const char *d = dir && *dir ? dir : getenv("LANTERN_INFO");
    char mine[600]; snprintf(mine, sizeof mine, "%sinfo", base_dir());
    if (!d || !*d) d = access(mine, R_OK) == 0 ? mine : "/usr/local/share/lantern-menu/info";
    snprintf(S.info_dir, sizeof S.info_dir, "%s", d);
    S.nshelves = 0;
    DIR *dd = opendir(S.info_dir);                            /* the shelves: the folders inside */
    for (struct dirent *e; dd && (e = readdir(dd)) && S.nshelves < 8;) {
        if (e->d_name[0] == '.') continue;
        struct stat st; char full[800]; snprintf(full, sizeof full, "%s/%s", S.info_dir, e->d_name);
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) snprintf(S.shelves[S.nshelves++], 48, "%s", e->d_name);
    }
    if (dd) closedir(dd);
    qsort(S.shelves, S.nshelves, sizeof S.shelves[0], cmpstr);
    for (int i = 0; i < S.nshelves; i++) if (!strcasecmp(S.shelves[i], "USING")) { char t[48]; memcpy(t, S.shelves[0], 48); memcpy(S.shelves[0], S.shelves[i], 48); memcpy(S.shelves[i], t, 48); }
    S.mode = M_READ; S.shelf = 0; S.guide = 0; S.reading_text = false; S.query[0] = 0; S.typing_query = false;
    info_list(); info_load();
    S.crisp_goal = 1; S.sand_goal = 0; S.dirty = true;
}

/* ------------------------------------------------------------------ the picture */
/* shelves along the top, the guides on the left, the open guide on the right */
unsigned char *read_picture(void) {
    int W = S.W, H = S.H;
    drawn_reset();
    memset(S.crisp, 0, (size_t) W * H * 4);
    float base = ui_px();
    float f = base, fs = base * 0.8f, ft = base * 1.15f, fr = base * 0.85f;
    int M = (int) (W * 0.06f), LH = (int) (base * 2.1f), RL = (int) (fr * 1.6f);
    /* (no title line) */
    float x = M;
    if (S.query[0] || S.typing_query) { char q[160]; snprintf(q, sizeof q, "FIND: %s%s", S.query, S.typing_query ? "▏" : ""); draw_text(S.crisp, NULL, W, H, x, H * 0.11f, q, S.t_pale, ft, 'l', 1); }
    else for (int i = 0; i < S.nshelves; i++) {
        bool on = i == S.shelf;
        float x1 = draw_text(S.crisp, NULL, W, H, x, H * 0.11f, S.shelves[i], on ? S.t_pale : S.t_mist, ft, 'l', 1);
        if (on) rect((int) x, (int) (H * 0.11f + ft * 0.55f), (int) x1, (int) (H * 0.11f + ft * 0.55f) + 2, S.t_pale);
        hit_add(H_SHELF, i, 0, x - LH * 0.5f, H * 0.11f - ft, x1 + LH * 0.5f, H * 0.11f + ft);
        x = x1 + LH * 1.1f;
    }
    int y0 = (int) (H * 0.2f), LX = M, RX = M + (int) (W * 0.28f);
    int vis = (int) (H * 0.62f) / LH;
    int top = S.guide - vis + 1 > 0 ? S.guide - vis + 1 : 0;
    for (int i = top; i < S.nguides && i < top + vis; i++) {
        int y = y0 + (i - top) * LH; bool on = i == S.guide;
        hit_add(H_GUIDE, i, 0, LX - 10, y - LH / 2, RX - 30, y + LH / 2);
        char t[64]; snprintf(t, sizeof t, "%.40s", S.gtitle[i]);
        draw_text(S.crisp, NULL, W, H, LX + (on ? 22 : 0), y, t, on ? S.t_pale : S.t_mist, f, 'l', 1);
        if (on && S.diamond) diamond(S.crisp, NULL, W, H, LX + 6, y, f * 0.22f, S.t_pale);
    }
    if (!S.nguides) draw_text(S.crisp, NULL, W, H, LX, y0, S.query[0] ? "Nothing found." : "No guides here yet.", S.t_mist, f, 'l', 1);
    int rvis = (int) (H * 0.62f) / RL;
    for (int i = S.scroll; i < S.nlines && i < S.scroll + rvis; i++) {
        const char *l = S.lines[i]; char k = l[0];
        RGB c = k == 'h' ? S.t_pale : k == 'c' || k == 't' ? S.t_mist : S.t_text;
        draw_text(S.crisp, NULL, W, H, RX, y0 + (i - S.scroll) * RL, l + 1, c, k == 'h' ? fr * 1.15f : fr, 'l', 1);
    }
    if (S.nlines > rvis) { char b[48]; snprintf(b, sizeof b, "%d%%", (S.scroll + rvis) * 100 / S.nlines > 100 ? 100 : (S.scroll + rvis) * 100 / S.nlines); draw_text(S.crisp, NULL, W, H, W - M, H * 0.84f, b, S.t_mist, fs, 'r', 1); }
    if (!S.hints) draw_text(S.crisp, NULL, W, H, W - M, H * 0.92f, "?", S.t_mist, fs, 'r', 1);   /* ? shows the keys */
    else draw_text(S.crisp, NULL, W, H, M, H * 0.92f, S.reading_text ? "↑↓ read    PgUp PgDn a page    Esc the list" : "Q E shelves    ↑↓ choose    → read    F find    Esc menu", S.t_pale, fs, 'l', 1);
    S.lamp_row[0] = S.reading_text ? RX - 20 : LX - 2; S.lamp_row[1] = S.reading_text ? y0 : y0 + (S.guide - top) * LH;
    return S.crisp;
}

/* ------------------------------------------------------------------ keys */
/* Q E shelves, up/down guides (or lines, while reading), right reads, F finds, back key back */
void read_key(SDL_Keycode k, bool back) {
    int rvis = (int) (S.H * 0.62f) / (int) (ui_px() * 0.85f * 1.6f);
    if (S.typing_query) {
        if (k == SDLK_RETURN || k == SDLK_KP_ENTER) S.typing_query = false;
        else if (k == SDLK_ESCAPE) { S.typing_query = false; S.query[0] = 0; info_list(); info_load(); }
        else if (k == SDLK_BACKSPACE && *S.query) { S.query[strlen(S.query) - 1] = 0; info_list(); info_load(); }
        S.dirty = true; return;
    }
    if (k == SDLK_F1 || k == SDLK_SLASH) { S.hints = !S.hints; S.dirty = true; return; }   /* ? or F1: the keys */
    if (S.reading_text) {
        if (k == SDLK_DOWN) S.scroll = S.scroll + 1 < S.nlines ? S.scroll + 1 : S.scroll;
        else if (k == SDLK_UP) S.scroll = S.scroll > 0 ? S.scroll - 1 : 0;
        else if (k == SDLK_PAGEDOWN || k == SDLK_SPACE) S.scroll = S.scroll + rvis < S.nlines ? S.scroll + rvis : S.scroll;
        else if (k == SDLK_PAGEUP) S.scroll = S.scroll > rvis ? S.scroll - rvis : 0;
        else if (back || k == SDLK_LEFT) S.reading_text = false;
        S.dirty = true; return;
    }
    if (k == SDLK_F || k == SDLK_SLASH) { S.typing_query = true; S.query[0] = 0; }
    else if ((k == SDLK_Q || k == SDLK_E) && S.nshelves && !S.query[0]) { S.shelf = (S.shelf + (k == SDLK_E ? 1 : -1) + S.nshelves) % S.nshelves; S.guide = 0; info_list(); info_load(); sound("move"); }
    else if ((k == SDLK_UP || k == SDLK_DOWN) && S.nguides) { S.guide = (S.guide + (k == SDLK_DOWN ? 1 : -1) + S.nguides) % S.nguides; info_load(); sound("move"); }
    else if ((k == SDLK_RIGHT || k == SDLK_RETURN || k == SDLK_KP_ENTER) && S.nlines) { S.reading_text = true; sound("choose"); }
    else if (back) { if (S.query[0]) { S.query[0] = 0; info_list(); info_load(); } else show_menu("main", false, 0); }
    S.dirty = true;
}
