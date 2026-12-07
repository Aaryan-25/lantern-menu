/* screens/panel_draw.c: how FATE looks. One picture, painted from the top:
 *   the tabs along the top; the tab's pages on the left (sub-pages aren't there; the one you're in lights its parent);
 *   above the rows, where you are, when in a sub-page; the rows (a section, a note and a table take their own height;
 *   the list scrolls so the chosen row fits), each with its value on the row; on a wide screen, the pane on the right
 *   with the chosen row's name, help, whole value and details; at the bottom, a message and the keys.
 * What the panel does (moving, applying, reading) is in panel.c. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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
    draw_text(S.crisp, NULL, L->W, L->H, L->M, L->H * 0.06f, "LANTERN · SETTINGS", S.t_mist, L->fs, 'l', 1);
    float gap = L->LH * 1.1f, room = L->W - 2 * L->M - text_width("Q ‹    › E", L->fs) - gap;
    float w[64]; int n = S.ntabs < 64 ? S.ntabs : 64, cur = S.tab % S.ntabs;
    for (int t = 0; t < n; t++) w[t] = text_width(S.tabs[t].name, L->ft);
    int first = 0;                                       /* too many to fit: start further along, so the open one shows */
    for (;;) { float x = 0; for (int t = first; t <= cur; t++) x += w[t] + gap; if (x <= room || first >= cur) break; first++; }
    float x = L->M;
    if (first > 0) { draw_text(S.crisp, NULL, L->W, L->H, x, L->H * 0.11f, "‹", S.t_mist, L->ft, 'l', 1); x += L->ft; }
    for (int t = first; t < n; t++) {
        if (x + w[t] - L->M > room + L->ft) { draw_text(S.crisp, NULL, L->W, L->H, x, L->H * 0.11f, "›", S.t_mist, L->ft, 'l', 1); break; }
        bool on = t == cur;
        RGB c = !strcmp(S.tabs[t].name, "PROBLEMS") ? S.red : on ? S.t_pale : S.t_mist;
        float x1 = draw_text(S.crisp, NULL, L->W, L->H, x, L->H * 0.11f, S.tabs[t].name, c, L->ft, 'l', 1);
        if (on) rect((int) x, (int) (L->H * 0.11f + L->ft * 0.55f), (int) x1, (int) (L->H * 0.11f + L->ft * 0.55f) + 2, S.t_pale);
        hit_add(H_TAB, t, 0, x - L->LH * 0.5f, L->H * 0.11f - L->ft, x1 + L->LH * 0.5f, L->H * 0.11f + L->ft);
        x = x1 + gap;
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

/* "NETWORK › Wi-Fi › Networks nearby", when in a sub-page */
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
        char shown[600]; if (r->secret) { size_t k = 0; for (const char *p = lv->buf; *p && k < 590; p++) if ((*p & 0xC0) != 0x80) { memcpy(shown + k, "•", 3); k += 3; } shown[k] = 0; } else snprintf(shown, sizeof shown - 4, "%s", lv->buf);   /* room for the cursor */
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
        if (S.focus_rows && (!page->nrows || !row_selectable(&page->rows[S.row]))) {
            int i = next_row(page, S.row, 0); S.focus_rows = i >= 0; S.row = i >= 0 ? i : 0;
        }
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
