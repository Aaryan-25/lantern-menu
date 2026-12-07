/* draw/plain.c: PLAIN, the way to show the screen with no sand and no OpenGL ES.
 * It uses SDL's own 2D drawing (SDL_Renderer), which works on anything SDL runs on, even with no graphics
 * driver at all (it falls back to drawing on the processor). What it shows:
 *   the screen's sharp picture, fading in and out like the sand version
 *   the lamp: a soft round glow at the cursor
 *   the night light: the whole screen tinted warmer
 * The screens don't know which way they're shown: they paint the same picture either way. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* ------------------------------------------------------------------ starting */
/* a white dot that fades out from its middle: the lamp, drawn as big as needed */
static SDL_Texture *make_glow(void) {
    const int n = 128;
    unsigned char *px = malloc((size_t) n * n * 4);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float dx = (x + 0.5f) / n * 2 - 1, dy = (y + 0.5f) / n * 2 - 1, r2 = dx * dx + dy * dy;
        float g = fminf(1, expf(-r2 * 9.0f) * 0.9f + expf(-r2 * 60.0f));      /* the same shape as the sand's lamp */
        unsigned char *p = &px[(y * n + x) * 4]; p[0] = 255; p[1] = 250; p[2] = 240; p[3] = (unsigned char) (g * 255);
    }
    SDL_Texture *t = SDL_CreateTexture(S.ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, n, n);
    if (t) { SDL_UpdateTexture(t, NULL, px, n * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); }
    free(px);
    return t;
}

/* after the window exists: SDL's 2D drawing, the picture's texture, the lamp */
bool plain_init(void) {
    S.ren = SDL_CreateRenderer(S.win, NULL);                       /* the best SDL has: GPU if it can, else processor */
    if (!S.ren) S.ren = SDL_CreateRenderer(S.win, SDL_SOFTWARE_RENDERER);
    if (!S.ren) { fprintf(stderr, "lantern-menu: can't draw at all: %s\n", SDL_GetError()); return false; }
    SDL_SetRenderVSync(S.ren, 1);
    S.ptex = SDL_CreateTexture(S.ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, S.W, S.H);
    if (!S.ptex) { fprintf(stderr, "lantern-menu: %s\n", SDL_GetError()); return false; }
    SDL_SetTextureBlendMode(S.ptex, SDL_BLENDMODE_BLEND);
    S.glow = make_glow();
    return true;
}

/* ------------------------------------------------------------------ one frame */
/* a new picture from the screen */
void plain_upload(const unsigned char *picture) {
    SDL_UpdateTexture(S.ptex, NULL, picture, S.W * 4);
}

/* clear, the lamp under the letters, the picture, then the night light / yin-yang dark */
void plain_render(void) {
    int fw, fh; SDL_GetCurrentRenderOutputSize(S.ren, &fw, &fh);
    double t = now();
    SDL_SetRenderDrawBlendMode(S.ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(S.ren, S.t_void.r, S.t_void.g, S.t_void.b, 255);
    SDL_RenderClear(S.ren);
    /* the lamp, under the letters so they stay sharp */
    if (S.glow && S.lamp_on && !S.idle && !S.alert) {
        float beat = sinf((float) (t - S.t0) * 2.2f);
        float pulse = S.ring || S.ring_once ? fmaxf(0, 1 - (float) (t - S.pulse_t0) / 0.5f) : 0;
        float size = fh * S.lamp_size * (S.mode == M_PANEL ? 0.6f : 1.0f) * (1 + 0.06f * beat);
        float strength = S.lamp_glow * (S.mode == M_PANEL ? 0.6f : 1.0f) * (1 + 1.5f * pulse) * 0.55f;
        SDL_FRect d = { S.lamp[0] * fw - size / 2, S.lamp[1] * fh - size / 2, size, size };
        SDL_SetTextureBlendMode(S.glow, S.ink ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_ADD);
        if (S.ink) SDL_SetTextureColorMod(S.glow, 140, 140, 136); else SDL_SetTextureColorMod(S.glow, 255, 255, 255);
        SDL_SetTextureAlphaModFloat(S.glow, fminf(1, strength));
        SDL_RenderTexture(S.ren, S.glow, NULL, &d);
    }
    /* the screen's picture */
    SDL_SetTextureAlphaModFloat(S.ptex, fminf(1, fmaxf(0, S.crisp_alpha)));
    SDL_RenderTexture(S.ren, S.ptex, NULL, NULL);
    /* the night light (a warm colour) and the yin-yang's dark: multiply everything by it */
    if (S.night_on || S.light < 1) {                       /* night light, and the dark of the paper turning over */
        float l = S.light, n[3] = { 1, 1, 1 };
        if (S.night_on) for (int i = 0; i < 3; i++) n[i] = S.night[i];
        SDL_SetRenderDrawBlendMode(S.ren, SDL_BLENDMODE_MOD);
        SDL_SetRenderDrawColor(S.ren, (Uint8) (n[0] * l * 255), (Uint8) (n[1] * l * 255), (Uint8) (n[2] * l * 255), 255);
        SDL_RenderFillRect(S.ren, NULL);
    }
}

/* ------------------------------------------------------------------ tests */
/* the screen as a .ppm picture (tests) */
void plain_shot(const char *path) {
    SDL_Surface *s = SDL_RenderReadPixels(S.ren, NULL);
    if (!s) return;
    SDL_Surface *rgb = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGB24);
    SDL_DestroySurface(s);
    if (!rgb) return;
    FILE *f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", rgb->w, rgb->h);
        for (int y = 0; y < rgb->h; y++) fwrite((unsigned char *) rgb->pixels + (size_t) y * rgb->pitch, 1, (size_t) rgb->w * 3, f);
        fclose(f);
    }
    SDL_DestroySurface(rgb);
}
