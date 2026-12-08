/* keys.c: the only place that decides what a key does. One part per screen:
 *   red alert   Enter or Space three times clears it
 *   menu        up/down (or W S, K J, Tab) move, Enter/Space/right choose, the back key goes back or closes;
 *               in CONTINUE's list, the close key (Delete) closes that program
 *   INFO        handed to read_key (screens/info.c)
 *   SETTINGS        Q E tabs, up/down move, right/Enter open a page (or a sub-page), left/right pick, Enter apply,
 *               back key (or left) back: from a sub-page up to its parent, from the rows to the pages, then the menu
 *   anywhere    B or I turns the paper over: shadow <-> negative (yinyang.c)
 * The back key is the look's `back_key` (Escape unless changed). */
#include "state.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* is K the key the look names (back_key, close_key)? */
static bool is_key(SDL_Keycode k, const char *name) {
    if (!strcasecmp(name, "Escape")) return k == SDLK_ESCAPE;
    if (!strcasecmp(name, "BackSpace")) return k == SDLK_BACKSPACE;
    if (!strcasecmp(name, "Delete")) return k == SDLK_DELETE;
    if (!strcasecmp(name, "grave")) return k == SDLK_GRAVE;
    if (strlen(name) == 1) return k == (SDL_Keycode) tolower((unsigned char) name[0]);
    return k == SDL_GetKeyFromName(name);
}

/* ------------------------------------------------------------------ one part per screen */
/* the red alert: Enter or Space three times */
static void alert_key(SDL_Keycode k) {
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
        if (++S.alert_presses >= 3) {
            free(S.alert); S.alert = NULL;
            const char *clear = getenv("LANTERN_ALERT_CLEAR");     /* a command that clears the alert's cause */
            if (clear && *clear) launch(clear);
        }
    }
    S.dirty = true;
}

/* the menu and SLUMBER (and CONTINUE's list) */
static void menu_key(SDL_Keycode k, bool back) {
    if (k == SDLK_UP || k == SDLK_W || k == SDLK_K) { if (S.nitems) { S.sel = (S.sel - 1 + S.nitems) % S.nitems; menu_load_sand(0.45, 0.25f, false); sound("move"); } }
    else if (k == SDLK_DOWN || k == SDLK_S || k == SDLK_J || k == SDLK_TAB) { if (S.nitems) { S.sel = (S.sel + 1) % S.nitems; menu_load_sand(0.45, 0.25f, false); sound("move"); } }
    else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE || k == SDLK_RIGHT) menu_choose();
    else if (S.in_continue && is_key(k, L("close_key")) && S.sel < S.nprogs) {   /* close that program */
        char cmd[96];
        if (under_lantern()) { snprintf(cmd, sizeof cmd, "close %s", S.prog_ids[S.sel]); free(ask_lantern(cmd)); }
        else { snprintf(cmd, sizeof cmd, "wmctrl -i -c %s", S.prog_ids[S.sel]); launch(cmd); }
        SDL_Delay(200); show_continue(); if (!S.nprogs) show_menu("main", false, 0);
    }
    else if (back) {
        if (S.in_continue || strcasecmp(S.menu_name, "main")) show_menu("main", false, 0);   /* back to the main menu */
        else if (!under_lantern() || open_programs()) leave("quit");   /* close (or hide); on Lantern only if something's behind */
    }
    S.dirty = true;
}

/* SETTINGS: typing in a text row, tabs, pages, rows, picking and applying */
static void panel_key(SDL_Keycode k, bool back) {
    Page *page = cur_page();
    Row *r = S.focus_rows && page && page->nrows ? &page->rows[S.row] : NULL;
    Live *lv = r ? live(r) : NULL;
    if (lv && lv->buf) {                                          /* typing in a text row */
        if (k == SDLK_RETURN || k == SDLK_KP_ENTER) { setstr(&lv->pick, lv->buf); setstr(&lv->buf, NULL); apply_row(r); }
        else if (k == SDLK_ESCAPE) setstr(&lv->buf, NULL);
        else if (k == SDLK_BACKSPACE && *lv->buf) { size_t n = strlen(lv->buf); while (n && (lv->buf[n - 1] & 0xC0) == 0x80) n--; if (n) n--; lv->buf[n] = 0; }
        S.dirty = true;
        return;
    }
    if (k == SDLK_F1 || k == SDLK_SLASH) { S.hints = !S.hints; S.dirty = true; return; }   /* ? or F1: keys and the help pane */
    if (k == SDLK_Q || k == SDLK_E || k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) {   /* tabs */
        int d = (k == SDLK_E || k == SDLK_PAGEDOWN) ? 1 : -1;
        S.tab = (S.tab + d + S.ntabs) % S.ntabs; S.page = 0; S.row = 0; S.focus_rows = false;
        sound("move"); page_change(false, true); return;
    }
    if (!S.focus_rows) {                                          /* on the pages */
        Tab *t = cur_tab();
        if ((k == SDLK_UP || k == SDLK_DOWN) && t->npages) { S.page = next_page(S.page, k == SDLK_DOWN ? 1 : -1); S.row = 0; sound("move"); page_change(false, false); }
        else if ((k == SDLK_RIGHT || k == SDLK_RETURN || k == SDLK_KP_ENTER) && page && page->nrows) { focus_first_row(); if (S.focus_rows) sound("choose"); }
        else if (back) show_menu("main", false, 0);
        return;
    }
    /* on the rows */
    if ((k == SDLK_UP || k == SDLK_DOWN) && page && page->nrows) {
        int i = next_row(page, S.row, k == SDLK_DOWN ? 1 : -1); if (i >= 0) S.row = i;
        sound("move"); S.dirty = true; return;
    }
    if (k == SDLK_RIGHT && r && r->kind == K_LINK) { apply_row(r); return; }        /* → goes deeper, like Enter */
    bool pickable = r && (r->kind == K_TOGGLE || r->kind == K_CHOICE || r->kind == K_SLIDER);
    if ((k == SDLK_LEFT || k == SDLK_RIGHT) && pickable) {
        int st = k == SDLK_RIGHT ? 1 : -1;
        if (r->kind == K_SLIDER) {
            double b = lv->pick ? atof(lv->pick) : r->lo, v = fmin(r->hi, fmax(r->lo, b + st * r->step));
            char s[64]; snprintf(s, sizeof s, "%g", v); setstr(&lv->pick, s);
        } else {
            int i = -1; for (int c = 0; c < r->nch; c++) if (lv->pick && !strcmp(lv->pick, r->choices[c])) i = c;
            i = i < 0 ? 0 : (i + st + r->nch) % r->nch;
            setstr(&lv->pick, r->choices[i]);
        }
        lv->touched = true; setstr(&lv->msg, NULL); sound("move"); S.dirty = true;
        return;
    }
    if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && r) {
        if (r->kind == K_TEXT) { setstr(&lv->buf, r->secret || !lv->value ? "" : lv->value); S.dirty = true; }
        else if (r->kind == K_SHOW || r->kind == K_METER || r->kind == K_ERROR) read_row(r);
        else if (r->kind == K_TOGGLE && !lv->touched && lv->value) {   /* nothing picked: Enter flips it */
            int i = 0; for (int c = 0; c < r->nch; c++) if (!strcmp(lv->value, r->choices[c])) i = c;
            setstr(&lv->pick, r->choices[(i + 1) % r->nch]); apply_row(r);
        } else apply_row(r);
        return;
    }
    if (back || k == SDLK_LEFT) panel_up();                 /* a sub-page: up to its parent; otherwise to the pages */
}

/* ------------------------------------------------------------------ every key comes in here */
/* first the alert, waking from idle and the yin-yang; then the open screen's part */
static void key_do(SDL_Keycode k, bool force_back) {
    S.last_key = now();
    if (S.alert) { alert_key(k); return; }
    if (S.idle) { S.erase_goal = 0; S.idle = false; return; }       /* any key brings the words back */
    S.footer[0] = 0;
    Page *tp = S.mode == M_PANEL && S.focus_rows ? cur_page() : NULL;   /* typing in a text row: B and I are letters */
    bool typing = (tp && S.row < tp->nrows && live(&tp->rows[S.row])->buf) || (S.mode == M_READ && S.typing_query);
    if (!typing && (k == SDLK_B || k == SDLK_I)) { yinyang_flip(); return; }    /* turn the paper over (yinyang.c) */
    bool back = force_back || is_key(k, L("back_key"));
    if (S.mode == M_MENU) menu_key(k, back);
    else if (S.mode == M_READ) read_key(k, back);
    else panel_key(k, back);
}

void key(SDL_Keycode k) { key_do(k, false); }
void key_back(void) { key_do(SDLK_UNKNOWN, true); }
