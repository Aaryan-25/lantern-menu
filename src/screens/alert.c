/* screens/alert.c: the red alert. The whole screen in the alert colour, the message in the middle;
 * Enter or Space three times clears it. Raised by `lantern-menu alert TEXT` or the file in $LANTERN_ALERT_FILE. */
#include "state.h"
#include <stdio.h>

unsigned char *alert_picture(void) {
    drawn_reset();
    for (int i = 0; i < S.W * S.H; i++) { unsigned char *p = &S.crisp[i * 4]; p[0] = S.red.r; p[1] = S.red.g; p[2] = S.red.b; p[3] = 255; }
    draw_text(S.crisp, NULL, S.W, S.H, S.W / 2, S.H / 2, S.alert, (RGB){ 255, 255, 255 }, S.H * 0.05f, 'c', 1);
    char b[128]; snprintf(b, sizeof b, "press Enter or Space %d more time(s)", 3 - S.alert_presses);
    draw_text(S.crisp, NULL, S.W, S.H, S.W / 2, S.H * 0.62f, b, (RGB){ 255, 220, 220 }, S.H * 0.025f, 'c', 1);
    return S.crisp;
}
