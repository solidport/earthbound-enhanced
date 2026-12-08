/* Looks: colour options, the day/night tint and the pixel filters.
 *
 * Colours and the tint are a grade the PPU puts into its colour tables
 * (ppu_render.c), so they cost nothing per pixel and leave the menu alone.
 * The pixel filters (Scale2x / Scale3x, also known as AdvMAME2x/3x) round
 * off the staircase edges of pixel art: a pixel's corners take the colour of
 * two matching neighbours, so only edges change and flat areas stay sharp.
 */
#include "looks.h"
#include "enhanced.h"
#include "snes_hw.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------------------------------------------------------- grade */
static int cur_colours = -1, cur_daynight = -1;
static int tint_r = 256, tint_g = 256, tint_b = 256, tint_lift;   /* x/256, and a blue lift */
static int tint_key = -1;

static inline int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static void grade(int rgb[3], int tinted)
{
    int r = rgb[0], g = rgb[1], b = rgb[2];
    int y = (r * 77 + g * 150 + b * 29) >> 8;                 /* luma */
    switch (cur_colours) {
    case EB_COLOURS_WARM:                                      /* a warm, slightly soft CRT */
        r = r * 266 / 256 + 6; g = g * 252 / 256 + 3; b = b * 224 / 256;
        break;
    case EB_COLOURS_VIVID:                                     /* more saturated */
        r = y + (r - y) * 352 / 256; g = y + (g - y) * 352 / 256; b = y + (b - y) * 352 / 256;
        break;
    case EB_COLOURS_PASTEL:                                    /* softer, lighter */
        r = (y + (r - y) * 180 / 256) * 210 / 256 + 46;
        g = (y + (g - y) * 180 / 256) * 210 / 256 + 46;
        b = (y + (b - y) * 180 / 256) * 210 / 256 + 46;
        break;
    case EB_COLOURS_SEPIA:
        r = y * 240 / 256 + 30; g = y * 212 / 256 + 18; b = y * 160 / 256 + 8;
        break;
    case EB_COLOURS_GREY:
        r = g = b = y;
        break;
    case EB_COLOURS_GAMEBOY: {                                  /* four shades of green */
        static const uint8_t shade[4][3] = { { 15, 56, 15 }, { 48, 98, 48 }, { 139, 172, 15 }, { 155, 188, 15 } };
        int k = y < 64 ? 0 : y < 128 ? 1 : y < 192 ? 2 : 3;
        r = shade[k][0]; g = shade[k][1]; b = shade[k][2];
        break;
    }
    default: break;
    }
    if (tinted) {
        r = r * tint_r / 256;
        g = g * tint_g / 256;
        b = b * tint_b / 256 + tint_lift;
    }
    rgb[0] = clamp255(r); rgb[1] = clamp255(g); rgb[2] = clamp255(b);
}

/* The tint for a time of day (minutes since midnight): red, green, blue
 * (x/256) and a blue lift, between these points. */
static const struct { int min, r, g, b, lift; } sky[] = {
    {    0, 128, 146, 220, 12 },     /* night */
    {  300, 128, 146, 220, 12 },
    {  390, 250, 214, 222,  4 },     /* dawn: pink */
    {  450, 256, 256, 256,  0 },     /* day */
    { 1020, 256, 256, 256,  0 },
    { 1110, 256, 204, 166,  0 },     /* sunset: orange */
    { 1170, 196, 172, 226,  6 },     /* dusk: purple */
    { 1260, 128, 146, 220, 12 },     /* night */
    { 1440, 128, 146, 220, 12 },
};

static int minute_of_day(void)
{
#ifndef __WIIU__
    const char *t = getenv("EB_TIME_MIN");          /* tests: a fixed time of day */
    if (t) return atoi(t) % 1440;
#endif
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    return tm ? tm->tm_hour * 60 + tm->tm_min : 720;
}

static void set_tint(int m)
{
    int i = 0;
    while (i + 1 < (int)(sizeof sky / sizeof sky[0]) - 1 && sky[i + 1].min <= m) i++;
    int span = sky[i + 1].min - sky[i].min, k = span ? (m - sky[i].min) * 256 / span : 0;
#define LERP(f) (sky[i].f + (sky[i + 1].f - sky[i].f) * k / 256)
    tint_r = LERP(r); tint_g = LERP(g); tint_b = LERP(b); tint_lift = LERP(lift);
#undef LERP
}

void looks_frame(int outdoors)
{
    int colours = g_settings.colours, dn = g_settings.day_night;
    int changed = colours != cur_colours || dn != cur_daynight;
    if (dn) {
        int key = minute_of_day() / 10;              /* the tint moves on every ten minutes */
        if (key != tint_key) { tint_key = key; set_tint(key * 10); changed = 1; }
    }
    if (changed) {
        cur_colours = colours;
        cur_daynight = dn;
        if (colours == EB_COLOURS_ORIGINAL && !dn) ppu_set_grade(NULL);
        else ppu_set_grade(grade);
    }
    /* the tint is for being outside; a plain daytime tint is no tint */
    g_ppu_tint = dn && outdoors && (tint_r != 256 || tint_g != 256 || tint_b != 256 || tint_lift);
}

/* --------------------------------------------------------------- filter */
static void scale2x(const uint16_t *s, int w, int h, uint16_t *d)
{
    int dw = w * 2;
    for (int y = 0; y < h; y++) {
        const uint16_t *up = s + (y > 0 ? y - 1 : y) * w, *row = s + y * w, *dn = s + (y < h - 1 ? y + 1 : y) * w;
        uint16_t *o0 = d + (y * 2) * dw, *o1 = o0 + dw;
        uint16_t D = row[0];
        for (int x = 0; x < w; x++) {
            uint16_t B = up[x], E = row[x], F = row[x < w - 1 ? x + 1 : x], H = dn[x];
            if (B != H && D != F) {
                o0[2 * x]     = D == B ? D : E;
                o0[2 * x + 1] = B == F ? F : E;
                o1[2 * x]     = D == H ? D : E;
                o1[2 * x + 1] = H == F ? F : E;
            } else {                                     /* the usual case: four of the same */
                uint32_t ee = (uint32_t)E * 0x10001u;
                memcpy(o0 + 2 * x, &ee, 4);
                memcpy(o1 + 2 * x, &ee, 4);
            }
            D = E;
        }
    }
}

static void scale3x(const uint16_t *s, int w, int h, uint16_t *d)
{
    int dw = w * 3;
    for (int y = 0; y < h; y++) {
        const uint16_t *up = s + (y > 0 ? y - 1 : y) * w, *row = s + y * w, *dn = s + (y < h - 1 ? y + 1 : y) * w;
        uint16_t *o0 = d + (y * 3) * dw, *o1 = o0 + dw, *o2 = o1 + dw;
        for (int x = 0; x < w; x++) {
            int xl = x > 0 ? x - 1 : x, xr = x < w - 1 ? x + 1 : x;
            uint16_t A = up[xl], B = up[x], C = up[xr], D = row[xl], E = row[x], F = row[xr],
                     G = dn[xl], H = dn[x], I = dn[xr];
            uint16_t *p0 = o0 + 3 * x, *p1 = o1 + 3 * x, *p2 = o2 + 3 * x;
            if (B != H && D != F) {
                p0[0] = D == B ? D : E;
                p0[1] = (D == B && E != C) || (B == F && E != A) ? B : E;
                p0[2] = B == F ? F : E;
                p1[0] = (D == B && E != G) || (D == H && E != A) ? D : E;
                p1[1] = E;
                p1[2] = (B == F && E != I) || (H == F && E != C) ? F : E;
                p2[0] = D == H ? D : E;
                p2[1] = (D == H && E != I) || (H == F && E != G) ? H : E;
                p2[2] = H == F ? F : E;
            } else {
                p0[0] = p0[1] = p0[2] = p1[0] = p1[1] = p1[2] = p2[0] = p2[1] = p2[2] = E;
            }
        }
    }
}

int looks_filter_factor(void)
{
    return g_settings.pixel_filter == EB_FILTER_2X ? 2 : g_settings.pixel_filter == EB_FILTER_3X ? 3 : 1;
}

void looks_filter(const uint16_t *src, int w, int h, uint16_t *dst)
{
    if (looks_filter_factor() == 3) scale3x(src, w, h, dst);
    else scale2x(src, w, h, dst);
}
