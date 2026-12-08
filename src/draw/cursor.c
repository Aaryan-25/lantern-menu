/* draw/cursor.c: the cursor. Two parts:
 *   the diamond: the carved mark beside the chosen word or row (drawn into the picture)
 *   the lamp: a glow that glides towards the chosen thing. Here is where it's going and how it moves;
 *             the glow itself is drawn by the sand (sand.c), which also lights the grains near it. */
#include "state.h"
#include <math.h>

/* the carved diamond: a filled square on its point, centre CX,CY, radius R (into RGBA or GRAY) */
void diamond(unsigned char *rgba, float *gray, int W, int H, float cx, float cy, float r, RGB c) {
    for (int y = (int) (cy - r); y <= (int) (cy + r); y++) for (int x = (int) (cx - r); x <= (int) (cx + r); x++) {
        if (x < 0 || y < 0 || x >= W || y >= H) continue;
        float d = fabsf(x - cx) + fabsf(y - cy);
        if (d > r) continue;
        float a = fminf(1, r - d);
        if (gray) { if (a > gray[y * W + x]) gray[y * W + x] = a; }
        else { unsigned char *p = &rgba[(y * W + x) * 4]; p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = (unsigned char) (255 * a > p[3] ? 255 * a : p[3]); }
    }
}

/* once a frame: for 3 seconds after the mouse moves, the lamp follows the pointer; otherwise, in the menu it goes
   to the chosen word, elsewhere to where the screen last said (lamp_row) */
void cursor_follow(void) {
    if (now() - S.mouse_t < 3) { S.lamp_goal[0] = S.mouse[0]; S.lamp_goal[1] = S.mouse[1]; }
    else if (S.mode == M_MENU) {
        float y0, step; menu_layout(&y0, &step);
        S.lamp_goal[0] = menu_x() - 0.035f - menu_px() * 0.95f / S.W * 0.5f; S.lamp_goal[1] = y0 + S.sel * step + menu_px() / S.H * 0.5f;
    } else { S.lamp_goal[0] = S.lamp_row[0] / S.W; S.lamp_goal[1] = S.lamp_row[1] / S.H; }
    for (int i = 0; i < 2; i++) S.lamp[i] += (S.lamp_goal[i] - S.lamp[i]) * S.lamp_speed;
}
