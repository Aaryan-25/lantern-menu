/* draw/text.c: letters. Loads the fonts and draws words into a picture in memory (on the CPU),
 * so every way of showing the screen (sand or plain) uses the same letters. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

/* ------------------------------------------------------------------ fonts */
/* a whole file into memory (N: its size); NULL if it's empty or unreadable */
static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    if (l <= 0) { fclose(f); return NULL; }
    unsigned char *d = malloc(l); if (fread(d, 1, l, f) != (size_t) l) { free(d); d = NULL; }
    fclose(f); if (n) *n = l; return d;
}

/* a font file that stb_truetype can read safely: whole, and every table it lists inside the file
   (stb_truetype trusts the file, so a cut or empty one would make it read past the end) */
static bool font_ok(const unsigned char *d, size_t n) {
    if (!d || n < 12) return false;
    size_t off = (d[0] == 't' && d[1] == 't' && d[2] == 'c' && d[3] == 'f') ? ((size_t) d[12] << 24 | d[13] << 16 | d[14] << 8 | d[15]) : 0;
    if (off + 12 > n) return false;
    size_t tables = (size_t) d[off + 4] << 8 | d[off + 5];
    if (!tables || off + 12 + tables * 16 > n) return false;
    for (size_t t = 0; t < tables; t++) {
        const unsigned char *r = d + off + 12 + t * 16;
        size_t at = (size_t) r[8] << 24 | r[9] << 16 | r[10] << 8 | r[11], len = (size_t) r[12] << 24 | r[13] << 16 | r[14] << 8 | r[15];
        if (at > n || len > n - at) return false;
    }
    return true;
}

/* the first font in PATHS that loads and checks out */
static bool load_font(stbtt_fontinfo *fi, unsigned char **data, const char *const *paths) {
    for (int i = 0; paths[i]; i++) {
        if (!*paths[i]) continue;
        size_t n = 0;
        unsigned char *d = slurp(paths[i], &n);
        if (d && font_ok(d, n) && stbtt_InitFont(fi, d, stbtt_GetFontOffsetForIndex(d, 0))) { free(*data); *data = d; return true; }
        free(d);
    }
    return false;
}

/* the main font: the look's `font` line, $LANTERN_FONT, fonts/lantern.ttf next to the program, then common ones */
void fonts(void) {
    const char *want = L("font"), *env = getenv("LANTERN_FONT");
    char mine[600]; snprintf(mine, sizeof mine, "%sfonts/lantern.ttf", base_dir());
    const char *main_paths[] = { strcmp(want, "default") ? want : "", env ? env : "", mine,
        "/usr/local/share/lantern-menu/fonts/lantern.ttf", "/usr/local/share/golem/GrenzeGotisch-Black.ttf",
        "/usr/share/fonts/TTF/DejaVuSerif-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf",
        "/usr/share/fonts/dejavu/DejaVuSerif-Bold.ttf", "/usr/share/fonts/dejavu-serif-fonts/DejaVuSerif-Bold.ttf",
        "/usr/share/fonts/truetype/DejaVuSerif-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", NULL };
    const char *fb_paths[] = { "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", "/usr/share/fonts/truetype/DejaVuSans.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", NULL };
    S.has_font = load_font(&S.font, &S.font_data, main_paths);
    S.has_fallback = load_font(&S.fallback, &S.fallback_data, fb_paths);
    if (!S.has_font && S.has_fallback) { S.font = S.fallback; S.has_font = true; }
}

/* ------------------------------------------------------------------ measuring and drawing letters */
/* the next letter of a UTF-8 string (moves *S past it) */
static int utf8(const char **s) {
    const unsigned char *p = (const unsigned char *) *s; int c = *p, n = 0;
    if (c < 0x80) n = 0; else if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; } else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; } else { c &= 0x07; n = 3; }
    p++;
    while (n-- > 0 && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 0x3F);
    *s = (const char *) p;
    return c;
}

/* the font that has this letter: the main one, else the fallback */
static stbtt_fontinfo *font_for(int cp) {
    if (S.has_font && stbtt_FindGlyphIndex(&S.font, cp)) return &S.font;
    if (S.has_fallback && stbtt_FindGlyphIndex(&S.fallback, cp)) return &S.fallback;
    return S.has_font ? &S.font : NULL;
}

/* how wide S is at size PX */
float text_width(const char *s, float px) {
    float w = 0; int prev = 0; stbtt_fontinfo *pf = NULL;
    while (*s) {
        int cp = utf8(&s); stbtt_fontinfo *f = font_for(cp); if (!f) continue;
        float sc = stbtt_ScaleForPixelHeight(f, px);
        int adv, lsb; stbtt_GetCodepointHMetrics(f, cp, &adv, &lsb);
        if (prev && pf == f) w += sc * stbtt_GetCodepointKernAdvance(f, prev, cp);
        w += sc * adv; prev = cp; pf = f;
    }
    return w;
}

/* the panel's and the reader's text size: grows with the screen, but never smaller than 15 pixels,
   so a small screen (480 lines) stays readable */
float ui_px(void) {
    float grown = fmaxf(11, fminf(22, S.H / 52.0f)) * S.H / 1080.0f * 1.6f;
    return fmaxf(15, grown) * S.font_scale;
}

/* ------------------------------------------------------------------ what the last picture said (tests) */
/* what the last picture said, for tests */
static char drawn_now[32768], drawn_last[32768];
void drawn_reset(void) { memcpy(drawn_last, drawn_now, sizeof drawn_now); drawn_now[0] = 0; S.scrolling = false; hit_reset(); }
void drawn_add(const char *s, float x, float y) {
    size_t n = strlen(drawn_now);
    if (n < sizeof drawn_now - 300) snprintf(drawn_now + n, sizeof drawn_now - n, "%d,%d %s\n", (int) x, (int) y, s);
}
const char *drawn_text(void) { return drawn_now[0] ? drawn_now : drawn_last; }

/* ------------------------------------------------------------------ drawing */
/* letters are only drawn between these two x positions (text_fit sets them while it draws) */
static float clip0 = -1e9f, clip1 = 1e9f;

/* draw text into an RGBA (or one-channel gray when gray != NULL) picture. anchor: 'l' left, 'r' right, 'c' centre;
   y is the middle of the line. returns the right edge. */
float draw_text(unsigned char *rgba, float *gray, int W, int H, float x, float y, const char *s, RGB col,
                float px, char anchor, float glow) {
    float w = text_width(s, px);
    if (anchor == 'r') x -= w; else if (anchor == 'c') x -= w / 2;
    drawn_add(s, gray ? x * 2 : x, gray ? y * 2 : y);
    int prev = 0; stbtt_fontinfo *pf = NULL;
    while (*s) {
        int cp = utf8(&s); stbtt_fontinfo *f = font_for(cp); if (!f) continue;
        float sc = stbtt_ScaleForPixelHeight(f, px);
        int asc, desc, gap; stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
        float base = y + (asc + desc) * sc / 2;           /* middle of the letters on y */
        if (prev && pf == f) x += sc * stbtt_GetCodepointKernAdvance(f, prev, cp);
        int adv, lsb; stbtt_GetCodepointHMetrics(f, cp, &adv, &lsb);
        int gw, gh, xo, yo;
        unsigned char *bm = stbtt_GetCodepointBitmap(f, sc, sc, cp, &gw, &gh, &xo, &yo);
        int ox = (int) lroundf(x) + xo, oy = (int) lroundf(base) + yo;
        for (int j = 0; j < gh; j++) {
            int yy = oy + j; if (yy < 0 || yy >= H) continue;
            for (int i = 0; i < gw; i++) {
                int xx = ox + i; if (xx < 0 || xx >= W || xx < clip0 || xx >= clip1) continue;
                float a = bm[j * gw + i] / 255.0f; if (a <= 0) continue;
                if (gray) { float *g = &gray[yy * W + xx]; float v = a * glow; if (v > *g) *g = v; }
                else {
                    unsigned char *d = &rgba[(yy * W + xx) * 4];
                    float da = d[3] / 255.0f, oa = a + da * (1 - a);
                    if (oa > 0) {
                        d[0] = (unsigned char) ((col.r * a + d[0] * da * (1 - a)) / oa);
                        d[1] = (unsigned char) ((col.g * a + d[1] * da * (1 - a)) / oa);
                        d[2] = (unsigned char) ((col.b * a + d[2] * da * (1 - a)) / oa);
                    }
                    d[3] = (unsigned char) (oa * 255);
                }
            }
        }
        stbtt_FreeBitmap(bm, NULL);
        x += sc * adv; prev = cp; pf = f;
    }
    return x;
}

/* ------------------------------------------------------------------ text in a limited space, and wrapping */
/* text that must stay within MAXW pixels from x. If it's longer: with scroll, it slides slowly to its end and
   back, pausing at each end (and the screen is painted again while it moves); without, it's cut with "…". */
float text_fit(float x, float y, const char *s, RGB col, float px, float maxw, bool scroll) {
    if (maxw <= px) return x;
    float w = text_width(s, px);
    if (w <= maxw) return draw_text(S.crisp, NULL, S.W, S.H, x, y, s, col, px, 'l', 1);
    if (!scroll) {
        char cut[512]; snprintf(cut, sizeof cut, "%s", s);
        size_t n = strlen(cut);
        while (n > 0) {
            do n--; while (n > 0 && (cut[n] & 0xC0) == 0x80);      /* one whole letter less */
            char tmp[520]; snprintf(tmp, sizeof tmp, "%.*s…", (int) n, cut);
            if (text_width(tmp, px) <= maxw) return draw_text(S.crisp, NULL, S.W, S.H, x, y, tmp, col, px, 'l', 1);
        }
        return x;
    }
    float over = w - maxw, speed = 40.0f, pause = 1.2f;              /* pixels a second; seconds at each end */
    float trip = over / speed, cycle = 2 * (trip + pause);
    float t = fmodf((float) (now() - S.t0), cycle), off;
    if (t < pause) off = 0;
    else if (t < pause + trip) off = (t - pause) * speed;
    else if (t < 2 * pause + trip) off = over;
    else off = over - (t - 2 * pause - trip) * speed;
    S.scrolling = true;
    clip0 = x; clip1 = x + maxw;
    draw_text(S.crisp, NULL, S.W, S.H, x - off, y, s, col, px, 'l', 1);
    clip0 = -1e9f; clip1 = 1e9f;
    return x + maxw;
}

/* break S into lines no wider than WIDTH at size PX (at its own line breaks too); returns how many (at most MAX) */
int wrap_text(const char *s, float px, float width, char (*out)[256], int max) {
    int n = 0;
    char cur[256] = "";
    while (*s && n < max) {
        if (*s == '\n') { snprintf(out[n++], 256, "%s", cur); cur[0] = 0; s++; continue; }
        char word[256]; int k = 0;
        while (*s && *s != ' ' && *s != '\n' && k < 255) word[k++] = *s++;
        word[k] = 0;
        while (*s == ' ') s++;
        char test[520]; snprintf(test, sizeof test, "%s%s%s", cur, *cur ? " " : "", word);
        if (*cur && text_width(test, px) > width) { snprintf(out[n++], 256, "%s", cur); snprintf(cur, sizeof cur, "%s", word); }
        else snprintf(cur, sizeof cur, "%.255s", test);
    }
    if (*cur && n < max) snprintf(out[n++], 256, "%s", cur);
    return n;
}

/* a filled box on the sharp picture (underlines, the chosen row's band, slider bars) */
void rect(int x0, int y0, int x1, int y1, RGB c) {
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < S.H; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < S.W; x++) {
            unsigned char *d = &S.crisp[(y * S.W + x) * 4]; d[0] = c.r; d[1] = c.g; d[2] = c.b; d[3] = 255;
        }
}
