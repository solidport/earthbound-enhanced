/* The solidport splash (frontend/splash.c): where the word and the version
 * go, the fade, and skipping. */
#include "splash.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint16_t buf[340 * 224];

/* the box around pixels of colour c */
static int box(int width, uint16_t c, int x0, int x1, int *bx0, int *by0, int *bx1, int *by1)
{
    int n = 0;
    *bx0 = *by0 = 1 << 30; *bx1 = *by1 = -1;
    for (int y = 0; y < 224; y++)
        for (int x = x0; x < x1 && x < width; x++)
            if (buf[y * width + x] == c) {
                n++;
                if (x < *bx0) *bx0 = x;
                if (x > *bx1) *bx1 = x;
                if (y < *by0) *by0 = y;
                if (y > *by1) *by1 = y;
            }
    return n;
}

int main(void)
{
    const uint16_t BG = (uint16_t)(2 << 11 | 4 << 5 | 2), WHITE = (uint16_t)(30 << 11 | 60 << 5 | 30), GREY = (uint16_t)(17 << 11 | 34 << 5 | 17);
    int x0, y0, x1, y1;

    /* 4:3: the word in the middle, the version in the bottom right corner */
    eb_splash_draw(buf, 256, 15, "v0.8.4", NULL);
    CHECK(buf[0] == BG && buf[255 * 0 + 128] == BG, "background %04X", buf[0]);
    int n = box(256, WHITE, 0, 256, &x0, &y0, &x1, &y1);
    CHECK(n > 300, "the word is there (%d pixels)", n);
    CHECK(x1 - x0 + 1 == 100 && y1 - y0 + 1 == 10, "the word is 100 by 10: %d by %d", x1 - x0 + 1, y1 - y0 + 1);
    CHECK(x0 == 78 && y0 == 107, "the word is centred: %d,%d", x0, y0);
    n = box(256, GREY, 0, 256, &x0, &y0, &x1, &y1);
    CHECK(n > 20, "the version is there (%d pixels)", n);
    CHECK(x1 == 256 - 9 && y1 == 224 - 8, "the version's corner: %d,%d", x1, y1);
    CHECK(y1 - y0 + 1 == 5, "the version is 5 high: %d", y1 - y0 + 1);

    /* 16:9: the background fills it, the word stays in the middle, the version in the corner */
    eb_splash_draw(buf, 340, 15, "v0.8.4", NULL);
    CHECK(buf[0] == BG && buf[339] == BG && buf[223 * 340] == BG, "background fills the wide picture");
    box(340, WHITE, 0, 340, &x0, &y0, &x1, &y1);
    CHECK(x0 == 120 && x1 == 219, "the word is in the middle: %d..%d", x0, x1);
    box(340, GREY, 0, 340, &x0, &y0, &x1, &y1);
    CHECK(x1 == 340 - 9, "the version in the wide corner: %d", x1);

    /* dark: all black; dim: the same picture, dimmer */
    eb_splash_draw(buf, 256, 0, "v0.8.4", NULL);
    n = 0;
    for (int i = 0; i < 256 * 224; i++) n += buf[i] != 0;
    CHECK(n == 0, "brightness 0 is black (%d pixels not)", n);
    eb_splash_draw(buf, 256, 8, "v0.8.4", NULL);
    uint16_t c = buf[(107 + 1) * 256 + 78 + 2];
    CHECK(c != 0 && c != WHITE && ((c >> 11) & 31) == 16, "half way: %04X", c);

    /* the fade: up in 16 steps of 2 frames, 2 seconds, down again, then black */
    CHECK(eb_splash_brightness(0, -1) == 0 && eb_splash_brightness(1, -1) == 0 && eb_splash_brightness(2, -1) == 1, "fade in starts");
    CHECK(eb_splash_brightness(31, -1) == 15 && eb_splash_brightness(100, -1) == 15, "full");
    int last = 0, ups = 0;
    for (int f = 0; f < EB_SPLASH_FADE; f++) { int b = eb_splash_brightness(f, -1); CHECK(b >= last && b - last <= 1, "fade in steady at %d", f); ups += b > last; last = b; }
    CHECK(ups == 15, "15 steps up: %d", ups);
    int hold = 0, frames = 0;
    for (int f = 0; !eb_splash_done(f, -1); f++) { frames++; hold += eb_splash_brightness(f, -1) == 15; }
    CHECK(hold >= 120 && hold <= 124, "about 2 seconds at full: %d frames", hold);
    CHECK(frames == EB_SPLASH_FADE * 2 + EB_SPLASH_HOLD + EB_SPLASH_BLACK, "frames: %d", frames);
    CHECK(eb_splash_brightness(frames - 1, -1) == 0 && eb_splash_brightness(frames - EB_SPLASH_BLACK - 1, -1) == 0, "ends black");

    /* skipped while at full: a step a frame down, then over */
    int s = 60, f;
    for (f = s; !eb_splash_done(f, s); f++) CHECK(eb_splash_brightness(f, s) == (15 - (f - s) > 0 ? 15 - (f - s) : 0), "skip fade at %d", f);
    CHECK(f - s >= 16 && f - s <= 24, "a skip ends soon: %d frames", f - s);
    CHECK(eb_splash_brightness(10, 5) <= eb_splash_brightness(5, -1), "skipped while fading in goes down from there");

    if (fails) { printf("splash: %d failed\n", fails); return 1; }
    printf("splash: all passed\n");
    return 0;
}
