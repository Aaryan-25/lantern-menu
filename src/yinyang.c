/* yinyang.c: turning the paper over. B (or I) swaps the two faces, shadow (light on black) and negative
 * (ink on white paper), from the old Golem's realm: the screen dims for a moment, black and white change
 * places in the dark, and it comes back the other way round. The new face is saved in lantern.conf
 * (look → face), the same as choosing it in APPEARANCE. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FLIP_SECONDS 0.7

static double flip_t0 = -99;
static bool flip_due;

static void swap(void);
/* start turning the paper over (hidden: just turn it) */
void yinyang_flip(void) {
    if (flip_due) return;                                  /* already turning */
    if (!S.shown) { swap(); return; }                      /* hidden: just turn it, nothing to see */
    flip_t0 = now(); flip_due = true;
    sound("choose");
}

/* the other face, saved and put on, while the screen is dark */
static void swap(void) {
    const char *to = !strcmp(L("face"), "negative") ? "shadow" : "negative";
    conf_write_look(S.path, "face", to);                   /* saved; the file watch reads it in a moment */
    snprintf(S.conf->look[look_index("face")], 128, "%s", to);   /* and put on now (the rows stay as they are) */
    apply_look();
    restyle();
}

/* once a frame: how bright the screen is (1 normally; down to 0 halfway through a turn) */
float yinyang_light(void) {
    double f = (now() - flip_t0) / FLIP_SECONDS;
    if (flip_due && f >= 0.5) { flip_due = false; swap(); }
    return f >= 1 ? 1.0f : powf(fabsf(1 - 2 * (float) f), 1.5f);
}
