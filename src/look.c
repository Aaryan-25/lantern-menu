/* look.c: turns the `look` lines of lantern.conf into colours, sizes and speeds (in S).
 * Called at start and whenever the look changes. The choices for each line are listed in conf.c (LOOK).
 * Here is where AUTO picks how much sand: high, light, or none (ultra-light). */
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* on battery power right now? */
static bool on_battery(void) {
    int pct; return SDL_GetPowerInfo(NULL, &pct) == SDL_POWERSTATE_ON_BATTERY;
}

/* read every look setting into S (colours, sizes, speeds, how much sand); then the fonts and the picture */
void apply_look(void) {
    S.ink = !strcmp(L("face"), "negative");
    if (S.ink) { S.t_void = hexrgb("#f4f4f1"); S.t_shade = hexrgb("#dadad6"); S.t_mist = hexrgb("#707070"); S.t_text = hexrgb("#202020"); S.t_pale = hexrgb("#000000"); }
    else { S.t_void = hexrgb(L("void")); S.t_shade = hexrgb(L("shade")); S.t_mist = hexrgb(L("mist")); S.t_text = hexrgb(L("text")); S.t_pale = hexrgb(L("pale")); }
    snprintf(S.anim, sizeof S.anim, "%s", L("animations"));
    if (S.plain) snprintf(S.anim, sizeof S.anim, "ultra-light");          /* PLAIN: no sand, whatever the file says */
    else if (!strcmp(S.anim, "auto")) {
        /* AUTO: no sand when the processor draws (no graphics driver); less sand on a small screen or on battery;
           then one step down each time frames ran slow (main.c watches) */
        const char *r = SDL_GL_GetCurrentContext() ? (const char *) glGetString(GL_RENDERER) : NULL;
        bool soft = r && (strstr(r, "softpipe") || strstr(r, "llvmpipe") || strstr(r, "Software"));
        int level = soft ? 0 : (S.H < 600 || on_battery()) ? 1 : 2;           /* 0 ultra-light, 1 light, 2 high */
        level -= S.slow_steps; if (level < 0) level = 0;
        snprintf(S.anim, sizeof S.anim, "%s", level == 2 ? "high" : level == 1 ? "light" : "ultra-light");
    }
    S.sandy = strcmp(S.anim, "ultra-light") != 0;
    const char *d = L("drift"); S.drift = (!strcmp(d, "off") ? 0 : !strcmp(d, "strong") ? 1.2f : 0.6f) * (strcmp(S.anim, "high") ? 0 : 1);
    const char *du = L("dust"); S.n_dust = !S.sandy ? 0 : !strcmp(du, "off") ? 0 : !strcmp(du, "sparse") ? 1200 : !strcmp(du, "dense") ? 4000 : 2500;
    if (!strcmp(S.anim, "light")) S.n_dust /= 2;
    const char *tr = L("transitions");
    S.trans_mode = !strcmp(tr, "off") ? 0 : !strcmp(tr, "tabs") ? 1 : 2;
    S.trans = S.trans_mode > 0 && S.sandy;
    const char *ts = L("transition_speed"); S.trans_len = !strcmp(ts, "slow") ? 0.8f : !strcmp(ts, "fast") ? 0.25f : 0.45f;
    S.lamp_on = !strcmp(L("lamp"), "on");
    const char *ls = L("lamp_size"); S.lamp_size = !strcmp(ls, "small") ? 0.10f : !strcmp(ls, "big") ? 0.24f : 0.16f;
    const char *lg = L("lamp_glow"); S.lamp_glow = !strcmp(lg, "soft") ? 0.6f : !strcmp(lg, "bright") ? 1.6f : 1.0f;
    const char *lsp = L("lamp_speed"); S.lamp_speed = !strcmp(lsp, "slow") ? 0.07f : !strcmp(lsp, "fast") ? 0.35f : 0.15f;
    S.shine = !strcmp(L("shine"), "on") ? 1 : 0;
    S.ring = !strcmp(L("ring"), "on");
    S.diamond = !strcmp(L("diamond"), "on");
    S.fps = atoi(L("smoothness")); if (S.fps < 10) S.fps = 60;
    const char *nl = L("night_light");
    S.night_on = strcmp(nl, "off") != 0;
    if (!strcmp(nl, "warm")) { S.night[0] = 1; S.night[1] = 0.88f; S.night[2] = 0.72f; } else { S.night[0] = 1; S.night[1] = 0.78f; S.night[2] = 0.55f; }
    S.red = !strcmp(L("red_alert"), "dark-red") ? (RGB){ 150, 20, 20 } : S.t_pale;
    const char *fsz = L("font_size"); S.font_scale = !strcmp(fsz, "small") ? 0.85f : !strcmp(fsz, "big") ? 1.2f : !strcmp(fsz, "huge") ? 1.45f : 1.0f;
    fonts();
    make_picture();
    S.dirty = true;
}
