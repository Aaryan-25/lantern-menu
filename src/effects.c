/* effects.c: things that can happen on screen, and when they happen.
 *
 * WHAT: one or more words, separated by `;`, that you can put anywhere a reaction is wanted:
 *   flip            turn the paper over (the yin-yang)          ring          a ring of light rolls out of the lamp
 *   gather          the menu's words gather out of sand          blow          the words blow away and come back
 *   notify TEXT     a note at the top of the screen              alert TEXT    the red alert
 *   run COMMAND     run something                                show, hide, settings ..., power, guides, continue
 * In a watch, {output} is replaced by what the command printed.
 *
 * WHEN (lantern.conf):
 *   events
 *     on     alert    flip                          when an alert comes (also: notify, show, hide, start, applied, failed)
 *     every  4        ring                          over and over (a heartbeat)
 *     watch  5  cat /sys/class/power_supply/AC/online  then  notify Charger {output}; ring
 *                                                   when what a command prints changes
 * Anyone can also do WHAT from outside: lantern-menu --send flip, lantern-menu --send "notify Hello; ring" (a row's
 * `set` can do it too, with "$LANTERN_SELF" --send ...). */
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------------ doing WHAT */
static int depth;                                              /* an event's WHAT can fire events: not forever */

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s); while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n')) *--e = 0;
    return s;
}

/* one word of WHAT */
static void one(char *w) {
    if (!*w) return;
    if (!strcmp(w, "flip")) yinyang_flip();
    else if (!strcmp(w, "ring")) { S.pulse_t0 = now(); S.ring_once = true; }
    else if (!strcmp(w, "gather")) { if (S.mode == M_MENU && S.sandy) menu_load_sand(2.6, 1.0f, true); }
    else if (!strcmp(w, "blow")) { if (S.mode == M_MENU && S.sandy) { S.erase_goal = 1; S.blow_until = now() + 1.6; } }
    else if (!strncmp(w, "notify ", 7) || !strcmp(w, "notify")) notify(w[6] ? w + 7 : "");
    else if (!strncmp(w, "run ", 4)) launch(w + 4);
    else command(w);                                           /* show, hide, settings ..., alert TEXT, power, guides ... */
}

void effect(const char *what, const char *output) {
    if (!what || depth > 3) return;
    depth++;
    char buf[2048] = "";                                       /* {output} filled in */
    for (const char *p = what; *p && strlen(buf) < sizeof buf - 256; ) {
        if (!strncmp(p, "{output}", 8)) { strncat(buf, output ? output : "", 255); p += 8; }
        else { size_t n = strlen(buf); buf[n] = *p++; buf[n + 1] = 0; }
    }
    for (char *save = NULL, *w = strtok_r(buf, ";", &save); w; w = strtok_r(NULL, ";", &save)) one(trim(w));
    depth--;
}

/* ------------------------------------------------------------------ when: events, every, watch */
void event(const char *name) {
    for (int i = 0; S.conf && i < S.conf->nhooks; i++) {
        Hook *h = &S.conf->hooks[i];
        if (h->kind == EV_ON && !strcasecmp(h->event, name)) effect(h->what, NULL);
    }
}

static double next_at[256];                                    /* when each `every` / `watch` is due */
static bool running[256];                                      /* a watch's command is still running */
static char *last_out[256];                                    /* each watch's last output */

/* once a frame (main.c): the `every`s that are due, and the watches to run (their commands run in threads) */
void effects_tick(void) {
    double t = now();
    if (S.blow_until > 0 && t > S.blow_until) { S.erase_goal = 0; S.blow_until = 0; }
    if (S.ring_once && t - S.pulse_t0 > 1) S.ring_once = false;
    for (int i = 0; S.conf && i < S.conf->nhooks && i < 256; i++) {
        Hook *h = &S.conf->hooks[i];
        if (h->kind == EV_ON || t < next_at[i] || running[i]) continue;
        bool first = next_at[i] == 0;
        next_at[i] = t + h->every;
        if (h->kind == EV_EVERY) { if (!first) effect(h->what, NULL); }
        else { running[i] = true; job(E_WATCH, i, h->cmd, false, false, 15, NULL); }
    }
}

/* a watch's command finished: if it printed something different from last time, do its WHAT */
void watch_done(int i, bool ok, const char *out) {
    if (i < 0 || i >= 256) return;
    running[i] = false;
    if (!S.conf || i >= S.conf->nhooks) return;
    char now_out[512]; snprintf(now_out, sizeof now_out, "%s", ok ? out : "(failed)");
    size_t n = strlen(now_out); while (n && (now_out[n - 1] == '\n' || now_out[n - 1] == ' ')) now_out[--n] = 0;
    bool changed = last_out[i] && strcmp(last_out[i], now_out);   /* the first run only remembers */
    free(last_out[i]); last_out[i] = strdup(now_out);
    if (changed) effect(S.conf->hooks[i].what, now_out);
}

/* lantern.conf was read again: the hooks may have moved, so start the counting over */
void effects_reset(void) {
    for (int i = 0; i < 256; i++) { next_at[i] = 0; running[i] = false; free(last_out[i]); last_out[i] = NULL; }
}

/* ------------------------------------------------------------------ notifications */
/* a note at the top of the screen for 5 seconds; if the menu is hidden, it waits there until it next shows */
void notify(const char *text) {
    snprintf(S.toast, sizeof S.toast, "%s", text);
    S.toast_until = S.shown ? now() + 5 : 0;                   /* 0: waiting for the menu to show */
    S.dirty = true;
    event("notify");
}
