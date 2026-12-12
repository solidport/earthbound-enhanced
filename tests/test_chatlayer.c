/* The chat window's own layer (frontend/chatlayer.c): sizes on a few
 * screens, looking back, times, and where taps land. */
#include "chatlayer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    static const char *lines[30];
    static char text[30][64];
    int kinds[30];
    long long times[30];
    for (int i = 0; i < 30; i++) {
        snprintf(text[i], sizeof text[i], "Ness: line %d, a few words to wrap them now and then", i);
        lines[i] = text[i]; kinds[i] = i & 3; times[i] = 1797000000LL + i * 60;
    }
    eb_chat_view v = { lines, kinds, times, 30, 0, 0, 0, 0 };
    eb_chat_rect r, prev = { 0, 0, 0, 0 };
    int older, newer;
    /* in a battle: the same window, its bottom above the party's HP and PP (line 140) */
    for (int size = 0; size < 3; size++) {
        eb_chat_rect a, b;
        v.size = size;
        eb_chat_layer(&v, 256, 1440, 1080, NULL, &a, NULL, NULL);
        v.battle = 1;
        CHECK(eb_chat_layer(&v, 256, 1440, 1080, NULL, &b, NULL, NULL) == 1);
        v.battle = 0;
        CHECK(b.x == a.x && b.w == a.w && b.h == a.h && b.y + b.h <= 140 * 1080 / 224 && b.y >= 0);
    }
    /* every size, on a 720p and a 1080p TV and the GamePad: smaller than the
     * old window (63% of the picture's width), and growing with the size */
    static const int screens[3][2] = { { 960, 720 }, { 1440, 1080 }, { 640, 480 } };
    for (int sc = 0; sc < 3; sc++) {
        prev.w = prev.h = 0;
        for (int size = 0; size < 3; size++) {
            v.size = size;
            CHECK(eb_chat_layer(&v, 256, screens[sc][0], screens[sc][1], NULL, &r, &older, &newer) == 1);
            CHECK(r.w > 0 && r.h > 0 && r.x >= 0 && r.y >= 0);
            CHECK(r.y + r.h <= screens[sc][1]);
            CHECK(r.w * 100 / screens[sc][0] < 55);              /* (the old Small: 63%) */
            CHECK(r.w >= prev.w);
            CHECK(older && !newer);
            uint32_t *px = calloc((size_t)r.w * r.h, 4);
            CHECK(eb_chat_layer(&v, 256, screens[sc][0], screens[sc][1], px, &r, NULL, NULL) == 1);
            int ink = 0;
            for (int i = 0; i < r.w * r.h; i++) ink += (px[i] & 0xFF) == 0xFF;   /* solid: the letters */
            CHECK(ink > 50);
            CHECK(px[0] == 0);                                    /* (a rounded corner) */
            free(px);
            prev = r;
        }
    }
    /* looking back: the newest left out, an arrow to come back */
    v.size = 0;
    v.scroll = 5;
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &r, &older, &newer) == 1 && older && newer);
    v.scroll = 29;                                               /* the oldest line alone */
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &r, &older, &newer) == 1 && newer);
    v.scroll = 500;                                              /* (too far: the oldest) */
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &r, &older, &newer) == 1);
    /* typing: more lines, over the chat box (centred, above it) */
    v.scroll = 0;
    v.typing = 1;
    eb_chat_rect t;
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &t, &older, &newer) == 1);
    CHECK(t.h > r.h && t.x > 0 && t.y + t.h <= 100 * 720 / 224 + 1);
    /* where taps land: the window, its arrows */
    v.typing = 0; v.scroll = 3;
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &r, &older, &newer) == 1);
    eb_chat_layer_remember(0, &r, 256, 960, 720, older, newer);
    eb_chat_layer_remember(1, NULL, 256, 640, 480, 0, 0);
    int cx = (r.x + r.w / 3) * 256 / 960, cy = (r.y + r.h / 2) * 224 / 720;
    CHECK(eb_chat_layer_hit(0, cx, cy) == 1);
    int ax = (r.x + r.w - 4) * 256 / 960;
    CHECK(eb_chat_layer_hit(0, ax, (r.y + 4) * 224 / 720) == 2);
    CHECK(eb_chat_layer_hit(0, ax, (r.y + r.h - 4) * 224 / 720) == 3);
    CHECK(eb_chat_layer_hit(0, 250, 10) == 0);
    /* emoji in a line: drawn in their own colours (a smile's yellow) */
    {
        static const char *el[1] = { "Ness: hi \x80\x87 there" };
        int ek[1] = { 0 };
        long long et[1] = { 0 };
        eb_chat_view ev = { el, ek, et, 1, 0, 0, 1, 0 };
        eb_chat_rect er;
        CHECK(eb_chat_layer(&ev, 256, 1440, 1080, NULL, &er, NULL, NULL) == 1);
        uint32_t *px = calloc((size_t)er.w * er.h, 4);
        eb_chat_layer(&ev, 256, 1440, 1080, px, &er, NULL, NULL);
        int yellow = 0, red = 0;
        for (int i = 0; i < er.w * er.h; i++) { yellow += px[i] == 0xF8D840FFu; red += px[i] == 0xE84040FFu; }
        CHECK(yellow > 20 && red > 20);
        free(px);
    }
    /* nothing to show */
    v.n = 0;
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &r, NULL, NULL) == 0);
    /* times: hours and minutes */
    char tm[8];
    eb_chat_time_text(1797000000LL, tm);
    CHECK(strlen(tm) == 5 && tm[2] == ':');
    eb_chat_time_text(0, tm);
    CHECK(tm[0] == 0);
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("chat layer: all good\n");
    return 0;
}
