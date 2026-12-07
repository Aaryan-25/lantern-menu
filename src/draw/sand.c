/* draw/sand.c: the sand, on the graphics card (OpenGL). Everything that touches the GPU is here.
 *   the shaders: how each grain moves, glows near the lamp, drifts away, and how the dust falls
 *   homes(): where grains settle so that together they draw a picture (a word, a page, the moon)
 *   load_grains(): send grains flying from where they are to their new homes
 *   sand_render(): draw one frame: the sand, then the sharp picture over it, the lamp, the night light */
#include "state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

/* ------------------------------------------------------------------ the shaders (from the old Golem's realm) */
static const char *VERT =
"#version 300 es\n"
"in vec3 a_from; in vec3 a_to; in vec2 a_more;\n"
"uniform float t_now, fly, slow, ink, erase, size, aspect, drift_amt, shine_amt, sand_alpha, dust_alpha;\n"
"uniform vec2 lamp; uniform float lamp_on, pulse;\n"
"uniform vec2 line_at, line_out;\n"
"out float v_amt; out float v_lit;\n"
"float rnd(float k) { return fract(sin(a_more.x * 91.7 + k * 47.3) * 43758.55); }\n"
"float ease(float x) { return x * x * (3.0 - 2.0 * x); }\n"
"void main() {\n"
"  float wait = rnd(1.0) * 0.35;\n"
"  float e = ease(clamp((fly - wait) / (1.0 - wait), 0.0, 1.0));\n"
"  vec2 p = mix(a_from.xy, a_to.xy, e);\n"
"  float bright = mix(a_from.z, a_to.z, e);\n"
"  vec2 out_dir = normalize(a_from.xy - vec2(0.5) + vec2(rnd(2.0) - 0.5, rnd(3.0) - 0.5) * 0.4 + 1e-4);\n"
"  p += out_dir * sin(3.14159 * e) * (0.02 + 0.10 * rnd(4.0)) * slow;\n"
"  p = vec2(0.5) + (p - vec2(0.5)) * (1.0 + 0.004 * sin(t_now * 0.7));\n"
"  vec2 q = vec2(p.x * aspect, p.y);\n"
"  float along = dot(q - line_at, vec2(-line_out.y, line_out.x));\n"
"  float waver = 0.08 * sin(along * 5.0 + t_now * 0.15) + 0.04 * sin(along * 13.0 - t_now * 0.1) + (rnd(5.0) - 0.5) * 0.25;\n"
"  float away = a_more.y > 1.5 ? 0.0 : a_more.y > 0.5 ? smoothstep(0.0, 0.6, dot(q - line_at, line_out) + waver)\n"
"             : (0.45 + 0.25 * rnd(13.0)) * step(0.35, rnd(10.0));\n"
"  away *= drift_amt;\n"
"  if (a_more.y < 0.5) p.y += 0.003 * sin(p.x * 38.0 - t_now * 1.6);\n"
"  float alive = 1.0;\n"
"  if (away > 0.0) {\n"
"    float life = 4.0 + 5.0 * rnd(6.0);\n"
"    float ph = fract(t_now / life + rnd(7.0));\n"
"    float stay = mix(0.9, 0.1, away);\n"
"    float gone = max(0.0, (ph - stay) / (1.0 - stay));\n"
"    vec2 swirl = vec2(sin(p.y * 9.0 + t_now + a_more.x), cos(p.x * 7.0 - t_now * 0.8 + a_more.x));\n"
"    p += (vec2(line_out.x / aspect, line_out.y) + 0.3 * swirl * vec2(1.0 / aspect, 1.0)) * 0.9 * away * gone * sqrt(gone) * (0.5 + rnd(8.0));\n"
"    alive = smoothstep(0.0, 0.06, ph) * (1.0 - smoothstep(0.35, 1.0, gone));\n"
"  }\n"
"  float a = sand_alpha;\n"
"  if (a_more.y > 2.5) {\n"
"    vec2 v = vec2(0.010 + 0.012 * rnd(14.0), -0.016 - 0.02 * rnd(15.0));\n"
"    p = fract(a_to.xy + v * t_now + 0.01 * vec2(sin(t_now * 0.7 + a_more.x * 9.0), cos(t_now * 0.5 + a_more.x * 7.0)));\n"
"    alive = smoothstep(0.0, 0.08, p.y) * smoothstep(1.0, 0.9, p.y);\n"
"    a = dust_alpha;\n"
"  }\n"
"  if (a_more.y < 0.5 && erase > 0.0) {\n"
"    float g = clamp(erase * 1.6 - rnd(11.0) * 0.6, 0.0, 1.0);\n"
"    p += vec2(0.35 / aspect, -0.12 + 0.24 * rnd(12.0)) * g * g;\n"
"    alive *= 1.0 - g;\n"
"  }\n"
"  vec2 d = vec2((p.x - lamp.x) * aspect, p.y - lamp.y);\n"
"  float r = length(d);\n"
"  float lit = lamp_on * shine_amt * exp(-r * r / 0.012) * 1.5;\n"
"  if (pulse < 1.0) {\n"
"    float ring = exp(-pow((r - pulse * 0.45) / 0.03, 2.0)) * (1.0 - pulse);\n"
"    lit += ring * 2.0;\n"
"    p += normalize(d + 1e-5) * vec2(1.0 / aspect, 1.0) * ring * 0.012;\n"
"  }\n"
"  if (a_more.y < 0.5) lit += 0.7 * shine_amt * exp(-pow((p.x - (fract(t_now / 7.0) * 1.2 - 0.1)) * aspect, 2.0) / 0.006);\n"
"  float twinkle = 0.95 + 0.4 * sin(t_now * (1.5 + 3.0 * rnd(16.0)) + a_more.x * 40.0);\n"
"  v_lit = lit;\n"
"  v_amt = bright * alive * a * twinkle;\n"
"  gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);\n"
"  gl_PointSize = size * (0.7 + 0.8 * rnd(9.0)) * (1.0 + 0.6 * min(lit, 1.0));\n"
"}\n";
static const char *FRAG =
"#version 300 es\n"
"precision highp float;\n"
"in float v_amt; in float v_lit; uniform float ink; out vec4 color;\n"
"void main() {\n"
"  float r = length(gl_PointCoord * 2.0 - 1.0);\n"
"  float a = v_amt * smoothstep(1.0, 0.2, r);\n"
"  color = ink > 0.5 ? vec4(vec3(a * 0.6 / (1.0 + 3.0 * v_lit)), 1.0)\n"
"                    : vec4(vec3(0.95, 0.94, 0.91) * a * (0.6 + 0.9 * v_lit), 1.0);\n"
"}\n";
static const char *LAMP_V =
"#version 300 es\n"
"uniform vec2 lamp; uniform float size, beat;\n"
"void main() { gl_Position = vec4(lamp.x * 2.0 - 1.0, 1.0 - lamp.y * 2.0, 0.0, 1.0); gl_PointSize = size * (1.0 + 0.06 * beat); }\n";
static const char *LAMP_F =
"#version 300 es\n"
"precision highp float;\n"
"uniform float ink, strength; out vec4 c;\n"
"void main() {\n"
"  float r = length(gl_PointCoord * 2.0 - 1.0);\n"
"  float g = (exp(-r * r * 9.0) * 0.9 + exp(-r * r * 60.0)) * strength;\n"
"  c = ink > 0.5 ? vec4(0.957, 0.957, 0.945, min(1.0, g)) : vec4(vec3(1.0, 0.98, 0.94) * g * 0.55, 1.0);\n"
"}\n";
static const char *QUAD_V =
"#version 300 es\n"
"const vec2 P[4] = vec2[](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,1));\n"
"out vec2 uv;\n"
"void main() { vec2 p = P[gl_VertexID]; uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5); gl_Position = vec4(p, 0.0, 1.0); }\n";
static const char *QUAD_F =
"#version 300 es\n"
"precision highp float;\n"
"in vec2 uv; uniform sampler2D tex; uniform float alpha, shine, aspect; uniform vec2 lamp; out vec4 c;\n"
"void main() {\n"
"  vec4 t = texture(tex, uv);\n"
"  vec2 d = vec2((uv.x - lamp.x) * aspect, uv.y - lamp.y);\n"
"  float lit = 1.0 + shine * 0.5 * exp(-dot(d, d) / 0.02);\n"
"  c = vec4(min(t.rgb * lit, vec3(1.0)), t.a * alpha);\n"
"}\n";
static const char *TINT_F =
"#version 300 es\n"
"precision highp float;\n"
"uniform vec3 tint; out vec4 c;\n"
"void main() { c = vec4(tint, 1.0); }\n";


/* ------------------------------------------------------------------ grains: where sand sits for a picture */
static uint64_t hilbert(uint32_t x, uint32_t y, uint32_t n) {
    uint64_t d = 0;
    for (uint32_t s = n / 2; s > 0; s /= 2) {
        uint32_t rx = (x & s) > 0, ry = (y & s) > 0;
        d += (uint64_t) s * s * ((3 * rx) ^ ry);
        if (!ry) { if (rx) { x = s - 1 - x; y = s - 1 - y; } uint32_t t = x; x = y; y = t; }
    }
    return d;
}
typedef struct { uint64_t key; float x, y, v; } Grain;
static int grain_cmp(const void *a, const void *b) { uint64_t x = ((Grain *) a)->key, y = ((Grain *) b)->key; return x < y ? -1 : x > y; }

void homes(const float *img, int w, int h, int n, float *out) {
    double *cum = malloc(sizeof *cum * (size_t) w * h); double tot = 0;
    for (int i = 0; i < w * h; i++) { tot += img[i] > 0 ? pow(img[i], 1.2) : 0; cum[i] = tot; }
    if (n <= 0) { free(cum); return; }
    if (tot <= 0) { memset(out, 0, sizeof *out * 3 * n); free(cum); return; }
    Grain *g = malloc(sizeof *g * n);
    uint32_t big = 1; while (big < (uint32_t) (w > h ? w : h)) big <<= 1;
    for (int k = 0; k < n; k++) {
        double r = frand() * tot; int lo = 0, hi = w * h - 1;
        while (lo < hi) { int m = (lo + hi) / 2; if (cum[m] < r) lo = m + 1; else hi = m; }
        int px = lo % w, py = lo / w;
        g[k] = (Grain){ hilbert(px, py, big), (px + frand()) / w, (py + frand()) / h, img[lo] };
    }
    qsort(g, n, sizeof *g, grain_cmp);
    for (int k = 0; k < n; k++) { out[k * 3] = g[k].x; out[k * 3 + 1] = g[k].y; out[k * 3 + 2] = g[k].v; }
    free(g); free(cum);
}

void scattered(float *out, int n, float wide) {
    for (int k = 0; k < n; k++) { out[k * 3] = (frand() - 0.5f) * wide + 0.5f; out[k * 3 + 1] = (frand() - 0.5f) * wide + 0.5f; out[k * 3 + 2] = 0; }
}

/* the picture on the right: your own, or the moon (from the old Golem) */
void make_scene(void) {
    int w = S.W / 2, h = S.H / 2;
    float *a = calloc((size_t) w * h, sizeof *a);
    int bw = (int) (w * 0.42), bh = (int) (h * 0.8);
    const char *p = L("picture");
    int pw = 0, ph = 0; float *pic = NULL;
    if (strcmp(p, "moon")) {
        int iw, ih, ch;
        unsigned char *im = stbi_load(p[0] == '~' && getenv("HOME") ? p : p, &iw, &ih, &ch, 1);
        if (im) {
            float s = fminf((float) bw / iw, (float) bh / ih); pw = (int) (iw * s); ph = (int) (ih * s);
            pic = calloc((size_t) pw * ph, sizeof *pic);
            for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++) pic[y * pw + x] = im[(int) (y / s) * iw + (int) (x / s)] / 255.0f;
            stbi_image_free(im);
        }
    }
    if (!pic) {
        int s = bw < bh ? bw : bh; pw = ph = s; pic = calloc((size_t) s * s, sizeof *pic);
        for (int j = 0; j < s; j++) for (int i = 0; i < s; i++) {
            float x = -1 + 2.0f * i / (s - 1), y = -1 + 2.0f * j / (s - 1);
            float r = hypotf(x, y) / 0.8f, z = sqrtf(fmaxf(0, 1 - r * r));
            pic[j * s + i] = r < 1 ? 0.05f + 0.95f * powf(fmaxf(0, fminf(1, -0.5f * x + 0.4f * y + 0.7f * z)), 0.8f) : 0;
        }
    }
    int top = (h - ph) / 2, left = (int) (w * 0.53) + (bw - pw) / 2;
    for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++)
        if (top + y >= 0 && top + y < h && left + x >= 0 && left + x < w) a[(top + y) * w + left + x] = pic[y * pw + x];
    free(pic);
    if (!S.scene) S.scene = calloc(N_PIC * 3, sizeof *S.scene);
    if (S.sandy) homes(a, w, h, N_PIC, S.scene); else memset(S.scene, 0, sizeof *S.scene * N_PIC * 3);
    free(a);
}

/* ------------------------------------------------------------------ sending grains on their way */
void load_grains(const float *from, const float *to, double length, float slow, float layer0) {
    float *buf = malloc(sizeof *buf * N_ALL * 8);
    for (int k = 0; k < N_ALL; k++) {
        const float *f, *t; float dz = 1;
        if (k < N_WORDS + N_PIC) { f = &from[k * 3]; t = &to[k * 3]; }
        else { f = t = &S.dust[(k - N_WORDS - N_PIC) * 3]; dz = (k - N_WORDS - N_PIC) < S.n_dust ? 1 : 0; }
        float layer = k < N_WORDS ? layer0 : k < N_WORDS + N_PIC ? (layer0 == 0 ? 1 : 2) : 3;
        float *o = &buf[k * 8];
        o[0] = f[0]; o[1] = f[1]; o[2] = f[2] * dz; o[3] = t[0]; o[4] = t[1]; o[5] = t[2] * dz; o[6] = S.seeds[k]; o[7] = layer;
    }
    glBindBuffer(GL_ARRAY_BUFFER, S.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof *buf * N_ALL * 8, buf);
    free(buf);
    memcpy(S.grains_cur, to, sizeof *to * (N_WORDS + N_PIC) * 3);
    S.fly_t0 = now(); S.fly_len = length > 0.01 ? length : 0.01; S.slow = slow;
}

/* ------------------------------------------------------------------ starting the GPU side */
static GLuint shader(GLenum kind, const char *src) {
    GLuint s = glCreateShader(kind); glShaderSource(s, 1, &src, NULL); glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "lantern-menu: shader: %s\n", log); }
    return s;
}
static GLuint program(const char *vs, const char *fs) {
    GLuint p = glCreateProgram(); glAttachShader(p, shader(GL_VERTEX_SHADER, vs)); glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p); return p;
}

/* after the window and its OpenGL context exist: shaders, the grain buffer, the picture's texture, the dust */
bool sand_init(void) {
    S.prog = program(VERT, FRAG); S.lamp_prog = program(LAMP_V, LAMP_F); S.quad_prog = program(QUAD_V, QUAD_F); S.tint_prog = program(QUAD_V, TINT_F);
    glGenVertexArrays(1, &S.vao); glGenVertexArrays(1, &S.empty_vao); glGenBuffers(1, &S.vbo);
    glBindVertexArray(S.vao); glBindBuffer(GL_ARRAY_BUFFER, S.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * N_ALL * 8, NULL, GL_DYNAMIC_DRAW);
    GLint af = glGetAttribLocation(S.prog, "a_from"), at = glGetAttribLocation(S.prog, "a_to"), am = glGetAttribLocation(S.prog, "a_more");
    glEnableVertexAttribArray(af); glVertexAttribPointer(af, 3, GL_FLOAT, GL_FALSE, 32, (void *) 0);
    glEnableVertexAttribArray(at); glVertexAttribPointer(at, 3, GL_FLOAT, GL_FALSE, 32, (void *) 12);
    glEnableVertexAttribArray(am); glVertexAttribPointer(am, 2, GL_FLOAT, GL_FALSE, 32, (void *) 24);
    glGenTextures(1, &S.crisp_tex); glBindTexture(GL_TEXTURE_2D, S.crisp_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S.W, S.H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (int i = 0; i < N_ALL; i++) S.seeds[i] = frand();
    for (int i = 0; i < N_DUST; i++) { S.dust[i * 3] = frand(); S.dust[i * 3 + 1] = frand(); S.dust[i * 3 + 2] = 0.25f + 0.45f * frand(); }
    S.grains_cur = calloc((N_WORDS + N_PIC) * 3, sizeof(float));
    scattered(S.grains_cur, N_WORDS + N_PIC, 1.6f);
    return true;
}

/* ------------------------------------------------------------------ one frame */
void sand_upload(const unsigned char *picture) {
    glBindTexture(GL_TEXTURE_2D, S.crisp_tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, S.W, S.H, GL_RGBA, GL_UNSIGNED_BYTE, picture);
}

void sand_render(void) {
    double t = now();
    int fw, fh; SDL_GetWindowSizeInPixels(S.win, &fw, &fh);
    glViewport(0, 0, fw, fh);
    glClearColor(S.t_void.r / 255.0f, S.t_void.g / 255.0f, S.t_void.b / 255.0f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);                       /* (GLES: a grain's size always comes from its shader) */
    if (S.sandy && !S.alert) {
        if (S.ink) glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR); else glBlendFunc(GL_ONE, GL_ONE);
        GLuint p = S.prog; glUseProgram(p);
        #define U(n) glGetUniformLocation(p, n)
        glUniform1f(U("t_now"), (float) (t - S.t0));
        glUniform1f(U("fly"), (float) fmin(1, (t - S.fly_t0) / S.fly_len));
        glUniform1f(U("slow"), S.slow); glUniform1f(U("ink"), S.ink); glUniform1f(U("erase"), S.erase);
        glUniform1f(U("size"), fmaxf(2.0f, 3.0f * fh / 1080.0f)); glUniform1f(U("aspect"), (float) fw / fh);
        glUniform2f(U("lamp"), S.lamp[0], S.lamp[1]);
        glUniform1f(U("lamp_on"), S.idle || !S.lamp_on ? 0 : 1);
        glUniform1f(U("pulse"), S.ring ? (float) fmin(1, (t - S.pulse_t0) / 0.6) : 1);
        glUniform2f(U("line_at"), 0.62f * fw / fh, 0.5f); glUniform2f(U("line_out"), 0.94f, -0.34f);
        glUniform1f(U("drift_amt"), S.mode == M_MENU ? S.drift : 0); glUniform1f(U("shine_amt"), S.shine);
        glUniform1f(U("sand_alpha"), S.sand_alpha); glUniform1f(U("dust_alpha"), S.mode == M_PANEL ? 0.6f : 1.0f);
        #undef U
        glBindVertexArray(S.vao); glDrawArrays(GL_POINTS, 0, N_ALL);
    }
    if (S.crisp_alpha > 0.01f) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(S.quad_prog);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, S.crisp_tex);
        glUniform1i(glGetUniformLocation(S.quad_prog, "tex"), 0);
        glUniform1f(glGetUniformLocation(S.quad_prog, "alpha"), S.crisp_alpha);
        glUniform1f(glGetUniformLocation(S.quad_prog, "shine"), S.lamp_on ? S.shine : 0);
        glUniform1f(glGetUniformLocation(S.quad_prog, "aspect"), (float) fw / fh);
        glUniform2f(glGetUniformLocation(S.quad_prog, "lamp"), S.lamp[0], S.lamp[1]);
        glBindVertexArray(S.empty_vao); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if (S.lamp_on && !S.idle && S.sandy && !S.alert) {
        glUseProgram(S.lamp_prog);
        glUniform2f(glGetUniformLocation(S.lamp_prog, "lamp"), S.lamp[0], S.lamp[1]);
        glUniform1f(glGetUniformLocation(S.lamp_prog, "size"), fh * S.lamp_size * (S.mode == M_PANEL ? 0.6f : 1.0f));
        glUniform1f(glGetUniformLocation(S.lamp_prog, "beat"), sinf((float) (t - S.t0) * 2.2f));
        glUniform1f(glGetUniformLocation(S.lamp_prog, "ink"), S.ink);
        float pulse = S.ring ? fmaxf(0, 1 - (float) (t - S.pulse_t0) / 0.5f) : 0;
        glUniform1f(glGetUniformLocation(S.lamp_prog, "strength"), S.lamp_glow * (S.mode == M_PANEL ? 0.6f : 1.0f) * (1 + 1.5f * pulse));
        if (S.ink) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); else glBlendFunc(GL_ONE, GL_ONE);
        glBindVertexArray(S.empty_vao); glDrawArrays(GL_POINTS, 0, 1);
    }
    if (S.night_on) {
        glBlendFunc(GL_DST_COLOR, GL_ZERO);
        glUseProgram(S.tint_prog);
        glUniform3f(glGetUniformLocation(S.tint_prog, "tint"), S.night[0], S.night[1], S.night[2]);
        glBindVertexArray(S.empty_vao); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

/* the screen as a .ppm picture (tests) */
void sand_shot(const char *path) {
    int fw, fh; SDL_GetWindowSizeInPixels(S.win, &fw, &fh);
    unsigned char *px = malloc((size_t) fw * fh * 4);        /* GLES reads RGBA only */
    glFinish(); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fw, fh, GL_RGBA, GL_UNSIGNED_BYTE, px);
    FILE *f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", fw, fh);
        for (int y = fh - 1; y >= 0; y--) for (int x = 0; x < fw; x++) fwrite(px + ((size_t) y * fw + x) * 4, 1, 3, f);
        fclose(f);
    }
    free(px);
}
