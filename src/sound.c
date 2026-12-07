/* sound.c: the soft move and choose tones. They're made here the first time (a short .wav in runtime_dir())
 * and played with pw-play or aplay, whichever is there. Off unless `sounds on` is in the look. */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* play KIND ("move" or "choose"), making its .wav the first time */
void sound(const char *kind) {
    if (strcmp(L("sounds"), "on")) return;
    const char *d = runtime_dir(); if (!d) return;
    char path[512]; snprintf(path, sizeof path, "%s/lantern-%s.wav", d, kind);
    if (access(path, R_OK) != 0) {
        bool move = !strcmp(kind, "move"); float f0 = move ? 660 : 520, f1 = move ? 700 : 880; int ms = move ? 45 : 120;
        int n = 44100 * ms / 1000; FILE *f = fopen(path, "wb"); if (!f) return;
        int32_t sz = 36 + n * 2; int16_t one = 1, bits = 16; int32_t rate = 44100, brate = 88200, sixteen = 16; int16_t align = 2;
        fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f);
        fwrite(&one, 2, 1, f); fwrite(&one, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&brate, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
        fwrite("data", 1, 4, f); int32_t ds = n * 2; fwrite(&ds, 4, 1, f);
        for (int i = 0; i < n; i++) { int16_t v = (int16_t) (9000 * sinf(2 * M_PI * (f0 + (f1 - f0) * i / n) * i / 44100.0f) * expf(-5.0f * i / n)); fwrite(&v, 2, 1, f); }
        fclose(f);
    }
    char *q = shell_quote(path), cmd[1400]; int vol = atoi(L("sound_volume"));
    snprintf(cmd, sizeof cmd, "(command -v pw-play >/dev/null && pw-play --volume %.2f %s) || aplay -q %s 2>/dev/null", vol / 100.0, q, q);
    free(q);
    launch(cmd);
}
