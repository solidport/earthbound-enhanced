/* See splash.h. */
#include "splash.h"

#include <string.h>

/* The word, in letters of our own: 5 rows, drawn 2 game pixels a dot */
typedef struct { char c; const char *rows[5]; } glyph_t;
static const glyph_t WORD[] = {
    { 's', { " ####", "#    ", " ### ", "    #", "#### " } },
    { 'o', { " ### ", "#   #", "#   #", "#   #", " ### " } },
    { 'l', { "#   ",  "#   ",  "#   ",  "#   ",  "####"  } },
    { 'i', { "###",   " # ",   " # ",   " # ",   "###"   } },
    { 'd', { "#### ", "#   #", "#   #", "#   #", "#### " } },
    { 'p', { "#### ", "#   #", "#### ", "#    ", "#    " } },
    { 'r', { "#### ", "#   #", "#### ", "#  # ", "#   #" } },
    { 't', { "#####", "  #  ", "  #  ", "  #  ", "  #  " } },
};
/* the version: 3 by 5, one game pixel a dot */
static const glyph_t SMALL[] = {
    { '0', { "###", "# #", "# #", "# #", "###" } },
    { '1', { " # ", "## ", " # ", " # ", "###" } },
    { '2', { "###", "  #", "###", "#  ", "###" } },
    { '3', { "###", "  #", "###", "  #", "###" } },
    { '4', { "# #", "# #", "###", "  #", "  #" } },
    { '5', { "###", "#  ", "###", "  #", "###" } },
    { '6', { "###", "#  ", "###", "# #", "###" } },
    { '7', { "###", "  #", "  #", "  #", "  #" } },
    { '8', { "###", "# #", "###", "# #", "###" } },
    { '9', { "###", "# #", "###", "  #", "###" } },
    { 'v', { "# #", "# #", "# #", "# #", " # " } },
    { '.', { " ",   " ",   " ",   " ",   "#"   } },
};

static const glyph_t *find(const glyph_t *set, int n, char c)
{
    for (int i = 0; i < n; i++) if (set[i].c == c) return &set[i];
    return NULL;
}

/* the logos' background, white and a mid grey, as 5-bit channels */
static const int BG[3] = { 2, 2, 2 }, INK[3] = { 30, 30, 30 }, GREY[3] = { 17, 17, 17 };

static uint16_t shade(const int rgb[3], int bright, const uint16_t *conv)
{
    if (conv) return conv[rgb[2] << 10 | rgb[1] << 5 | rgb[0]];   /* as the game's own picture shows it */
    int r = (rgb[0] * bright + 7) / 15, g = (rgb[1] * bright + 7) / 15, b = (rgb[2] * bright + 7) / 15;
    return (uint16_t)(r << 11 | (g * 2) << 5 | b);   /* 5-bit green to 6, as the game's own picture (the logos' grey stays grey) */
}

static int text_width(const glyph_t *set, int n, const char *s)
{
    int w = 0;
    for (; *s; s++) {
        const glyph_t *g = find(set, n, *s);
        if (g) w += (int)strlen(g->rows[0]) + 1;
    }
    return w > 0 ? w - 1 : 0;
}

static void draw_text(uint16_t *buf, int width, int x, int y, int scale, const glyph_t *set, int n, const char *s, uint16_t c)
{
    for (; *s; s++) {
        const glyph_t *g = find(set, n, *s);
        if (!g) continue;
        int gw = (int)strlen(g->rows[0]);
        for (int r = 0; r < 5; r++)
            for (int k = 0; k < gw; k++) {
                if (g->rows[r][k] != '#') continue;
                for (int dy = 0; dy < scale; dy++)
                    for (int dx = 0; dx < scale; dx++) {
                        int px = x + k * scale + dx, py = y + r * scale + dy;
                        if (px >= 0 && px < width && py >= 0 && py < 224) buf[py * width + px] = c;
                    }
            }
        x += (gw + 1) * scale;
    }
}

int eb_splash_brightness(int f, int skip_at)
{
    int b;
    int f0 = skip_at >= 0 && skip_at < f ? skip_at : f;          /* where it was when skipped */
    if (f0 < EB_SPLASH_FADE) b = f0 / 2;                          /* 0, 0, 1, 1, ... 15, 15 */
    else if (f0 < EB_SPLASH_FADE + EB_SPLASH_HOLD) b = 15;
    else if (f0 < EB_SPLASH_FADE * 2 + EB_SPLASH_HOLD) b = 15 - (f0 - EB_SPLASH_FADE - EB_SPLASH_HOLD) / 2;
    else b = 0;
    if (skip_at >= 0 && f > skip_at) b -= f - skip_at;            /* skipped: a step a frame */
    return b < 0 ? 0 : b > 15 ? 15 : b;
}

int eb_splash_done(int f, int skip_at)
{
    if (skip_at >= 0) {
        int b = eb_splash_brightness(skip_at, -1);
        return f > skip_at + b + EB_SPLASH_BLACK / 2;
    }
    return f >= EB_SPLASH_FADE * 2 + EB_SPLASH_HOLD + EB_SPLASH_BLACK;
}

void eb_splash_draw(uint16_t *buf, int width, int bright, const char *version, const uint16_t *conv)
{
    const int nw = (int)(sizeof WORD / sizeof WORD[0]), ns = (int)(sizeof SMALL / sizeof SMALL[0]);
    uint16_t bg = shade(BG, bright, conv);
    for (int i = 0; i < width * 224; i++) buf[i] = bg;
    if (bright <= 0) return;
    int ww = text_width(WORD, nw, "solidport") * 2;
    draw_text(buf, width, (width - ww) / 2, 112 - 5, 2, WORD, nw, "solidport", shade(INK, bright, conv));
    if (version && *version) {
        int vw = text_width(SMALL, ns, version);
        draw_text(buf, width, width - 8 - vw, 224 - 7 - 5, 1, SMALL, ns, version, shade(GREY, bright, conv));
    }
}
