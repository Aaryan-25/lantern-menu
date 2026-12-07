/* screens/picture.c: the picture on the right of the menu. The look's `picture` line says where it comes from:
 *   moon                 the moon, drawn here (the old Golem's)
 *   /path/to/file.png    any PNG or JPEG: made grey and fitted into the picture's space
 *   run COMMAND          a script: the first line it prints is the path of the picture to show
 * Whatever the source, the result is the same: one grey picture (S.pic, half the screen's size, 0 dark .. 1 bright).
 * With sand, draw/sand.c turns it into grains; without, paint_picture() paints it sharp.
 * A new source only has to fill S.pic: neither way of showing it needs to change. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stb_image.h"

/* the picture's space: right of the words, 42% of the width, 80% of the height, centred */
#define BOX_LEFT 0.53f
#define BOX_W 0.42f
#define BOX_H 0.80f

static float *moon(int s) {
    float *pic = calloc((size_t) s * s, sizeof *pic);
    for (int j = 0; j < s; j++) for (int i = 0; i < s; i++) {
        float x = -1 + 2.0f * i / (s - 1), y = -1 + 2.0f * j / (s - 1);
        float r = hypotf(x, y) / 0.8f, z = sqrtf(fmaxf(0, 1 - r * r));
        pic[j * s + i] = r < 1 ? 0.05f + 0.95f * powf(fmaxf(0, fminf(1, -0.5f * x + 0.4f * y + 0.7f * z)), 0.8f) : 0;
    }
    return pic;
}

/* an image file, grey, fitted into bw x bh; NULL if it can't be read */
static float *from_file(const char *path, int bw, int bh, int *pw, int *ph) {
    char full[600];
    if (path[0] == '~' && getenv("HOME")) snprintf(full, sizeof full, "%s%s", getenv("HOME"), path + 1);
    else snprintf(full, sizeof full, "%s", path);
    int iw, ih, ch;
    unsigned char *im = stbi_load(full, &iw, &ih, &ch, 1);
    if (!im) return NULL;
    float s = fminf((float) bw / iw, (float) bh / ih); *pw = (int) (iw * s); *ph = (int) (ih * s);
    float *pic = calloc((size_t) *pw * *ph, sizeof *pic);
    for (int y = 0; y < *ph; y++) for (int x = 0; x < *pw; x++) pic[y * *pw + x] = im[(int) (y / s) * iw + (int) (x / s)] / 255.0f;
    stbi_image_free(im);
    return pic;
}

void make_picture(void) {
    int w = S.W / 2, h = S.H / 2;
    free(S.pic); S.pic = calloc((size_t) w * h, sizeof *S.pic); S.pic_w = w; S.pic_h = h;
    int bw = (int) (w * BOX_W), bh = (int) (h * BOX_H);
    const char *src = L("picture");
    int pw = 0, ph = 0; float *pic = NULL;
    if (!strncmp(src, "run ", 4)) {                           /* a script that says which picture */
        char *out = NULL;
        if (run_cmd(src + 4, false, false, 8, NULL, &out)) { char first[512] = ""; sscanf(out, "%511[^\n]", first); pic = from_file(first, bw, bh, &pw, &ph); }
        free(out);
    } else if (strcmp(src, "moon")) pic = from_file(src, bw, bh, &pw, &ph);
    if (!pic) { pw = ph = bw < bh ? bw : bh; pic = moon(pw); }   /* the moon, also when the file or script fails */
    int top = (h - ph) / 2, left = (int) (w * BOX_LEFT) + (bw - pw) / 2;
    for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++)
        if (top + y >= 0 && top + y < h && left + x >= 0 && left + x < w) S.pic[(top + y) * w + left + x] = pic[y * pw + x];
    free(pic);
    if (!S.scene) S.scene = calloc(N_PIC * 3, sizeof *S.scene);
    if (S.sandy) homes(S.pic, w, h, N_PIC, S.scene); else memset(S.scene, 0, sizeof *S.scene * N_PIC * 3);
}

/* paint it sharp (no sand): the bright colour, as strong as the picture is bright */
void paint_picture(unsigned char *rgba) {
    if (!S.pic) return;
    RGB c = S.t_pale;
    for (int y = 0; y < S.H; y++) {
        const float *row = &S.pic[(y / 2 < S.pic_h ? y / 2 : S.pic_h - 1) * S.pic_w];
        for (int x = 0; x < S.W; x++) {
            float a = row[x / 2 < S.pic_w ? x / 2 : S.pic_w - 1] * 0.6f;
            if (a <= 0.004f) continue;
            unsigned char *d = &rgba[((size_t) y * S.W + x) * 4];
            float da = d[3] / 255.0f, oa = a + da * (1 - a);
            d[0] = (unsigned char) ((c.r * a + d[0] * da * (1 - a)) / oa);
            d[1] = (unsigned char) ((c.g * a + d[1] * da * (1 - a)) / oa);
            d[2] = (unsigned char) ((c.b * a + d[2] * da * (1 - a)) / oa);
            d[3] = (unsigned char) (oa * 255);
        }
    }
}
