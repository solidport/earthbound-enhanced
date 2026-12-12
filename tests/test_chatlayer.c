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
    eb_chat_view v = { lines, kinds, times, 30, 0, 0, 0 };
    eb_chat_rect r, prev = { 0, 0, 0, 0 };
    int older, newer;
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
        eb_chat_view ev = { el, ek, et, 1, 0, 0, 1 };
        eb_chat_rect er;
        CHECK(eb_chat_layer(&ev, 256, 1440, 1080, NULL, &er, NULL, NULL) == 1);
        uint32_t *px = calloc((size_t)er.w * er.h, 4);
        eb_chat_layer(&ev, 256, 1440, 1080, px, &er, NULL, NULL);
        int yellow = 0, red = 0;
        for (int i = 0; i < er.w * er.h; i++) { yellow += px[i] == 0xF8D840FFu; red += px[i] == 0xE84040FFu; }
        CHECK(yellow > 20 && red > 20);
        free(px);
    }
    /* typing "@P": the names to pick at the bottom, under the lines; a tap on one */
    {
        static const char *const nm[2] = { "Paula", "Poo" };
        v.scroll = 0; v.typing = 1; v.size = 1;
        v.names = nm; v.nnames = 2; v.pick = 1; v.names_hint = "Tab or Y: next   Enter: pick";
        eb_chat_rect nr;
        CHECK(eb_chat_layer(&v, 256, 1440, 1080, NULL, &nr, &older, &newer) == 1);
        CHECK(nr.nnames == 2 && nr.names_y > 0 && nr.names_y + 3 * nr.names_row <= nr.h);
        CHECK(nr.y + nr.h <= 100 * 1080 / 224 + 1);                     /* (still above the box) */
        uint32_t *px = calloc((size_t)nr.w * nr.h, 4);
        eb_chat_layer(&v, 256, 1440, 1080, px, &nr, NULL, NULL);
        int gold = 0;
        for (int i = 0; i < nr.w * nr.h; i++) gold += px[i] == 0xF8D878FFu;   /* the picked one */
        CHECK(gold > 20);
        free(px);
        eb_chat_layer_remember(0, &nr, 256, 1440, 1080, older, newer);
        int nx = (nr.x + nr.w / 3) * 256 / 1440;
        CHECK(eb_chat_layer_hit(0, nx, (nr.y + nr.names_y + nr.names_row / 2) * 224 / 1080) == 4);
        CHECK(eb_chat_layer_hit(0, nx, (nr.y + nr.names_y + nr.names_row * 3 / 2) * 224 / 1080) == 5);
        CHECK(eb_chat_layer_hit(0, nx, (nr.y + nr.names_y - nr.names_row) * 224 / 1080) == 1);
        int saved_n = v.n;
        v.n = 0;                                                 /* no lines yet: the names alone */
        CHECK(eb_chat_layer(&v, 256, 1440, 1080, NULL, &nr, NULL, NULL) == 1 && nr.nnames == 2);
        v.n = saved_n;
        v.names = NULL; v.nnames = 0; v.typing = 0;
    }
    /* a "Trade" link: the newest line, lit and underlined; a tap on its row
     * gives that line, a tap elsewhere -1 */
    {
        int saved_kind = kinds[29];
        char saved[64];
        snprintf(saved, sizeof saved, "%s", text[29]);
        snprintf(text[29], sizeof text[29], "Psst! You're close to Paula. You can Trade now. How about it?");
        kinds[29] = EB_CHAT_KIND_TRADE;
        v.scroll = 0; v.size = 1;
        eb_chat_rect lr;
        CHECK(eb_chat_layer(&v, 256, 1440, 1080, NULL, &lr, &older, &newer) == 1);
        CHECK(lr.nlinks == 1 && lr.link_line[0] == 29);
        uint32_t *px = calloc((size_t)lr.w * lr.h, 4);
        CHECK(eb_chat_layer(&v, 256, 1440, 1080, px, &lr, NULL, NULL) == 1);
        int lit = 0;
        for (int i = 0; i < lr.w * lr.h; i++) lit += px[i] == ((112u << 24) | (232u << 16) | (255u << 8) | 255u);
        CHECK(lit > 20);                                         /* (the link's colour, and its line) */
        free(px);
        eb_chat_layer_remember(0, &lr, 256, 1440, 1080, older, newer);
        int lx = (lr.x + lr.w / 2) * 256 / 1440;
        CHECK(eb_chat_layer_link(0, lx, (lr.y + lr.link_y[0] + lr.row_h / 2) * 224 / 1080) == 29);
        CHECK(eb_chat_layer_link(0, lx, (lr.y + lr.link_y[0] - lr.row_h * 2) * 224 / 1080) == -1);
        CHECK(eb_chat_layer_link(0, 250, 10) == -1);
        snprintf(text[29], sizeof text[29], "%s", saved);
        kinds[29] = saved_kind;
        CHECK(eb_chat_layer(&v, 256, 1440, 1080, NULL, &lr, NULL, NULL) == 1 && lr.nlinks == 0);
    }
    /* nothing to show */
    v.n = 0;
    CHECK(eb_chat_layer(&v, 256, 960, 720, NULL, &r, NULL, NULL) == 0);
    /* a line from a New Game+ player: their name in its colour (9: gold),
     * the rest as usual (white) */
    {
        static const char *one[1] = { "Ness: hi there" };
        int k1[1] = { EB_CHAT_NAMED(0, 9, 4) };
        eb_chat_view nv = { one, k1, NULL, 1, 0, 0, 0 };
        eb_chat_rect nr;
        CHECK(eb_chat_layer(&nv, 256, 960, 720, NULL, &nr, NULL, NULL) == 1);
        uint32_t *px = calloc((size_t)nr.w * nr.h, 4);
        eb_chat_layer(&nv, 256, 960, 720, px, &nr, NULL, NULL);
        int gold = 0, white = 0;
        for (int i = 0; i < nr.w * nr.h; i++) {
            gold += px[i] == ((uint32_t)255 << 24 | 176u << 16 | 32u << 8 | 255u);
            white += px[i] == ((uint32_t)248 << 24 | 248u << 16 | 248u << 8 | 255u);
        }
        CHECK(gold > 10 && white > 10);
        free(px);
        k1[0] = 0;                                               /* the original game: no colour */
        px = calloc((size_t)nr.w * nr.h, 4);
        eb_chat_layer(&nv, 256, 960, 720, px, &nr, NULL, NULL);
        gold = 0;
        for (int i = 0; i < nr.w * nr.h; i++) gold += px[i] == ((uint32_t)255 << 24 | 176u << 16 | 32u << 8 | 255u);
        CHECK(gold == 0);
        free(px);
    }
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
