/* Native SNES picture renderer (software, per scanline).
 *
 * Draws the 256x224 picture from VRAM/CGRAM/OAM and the PPU registers the
 * game wrote, one line at a time so HDMA effects (gradients, wavy battle
 * backgrounds) land on the right lines. Output is RGB565.
 *
 * Covers what EarthBound uses: BG modes 0-3 (and 7 for completeness),
 * sprites with priorities, windows, colour math (add/subtract/half, fixed
 * colour, sub screen) and screen brightness.
 */
#include "snes_hw.h"
#include <string.h>

uint16_t g_frame[256 * 224];

#define R(r) (g_ppu.reg[(r) & 0x3F])

typedef struct { uint16_t color; uint8_t prio; uint8_t layer; uint8_t cmath; } px_t;  /* layer: 0-3 BG, 4 OBJ, 5 back */

/* -------------------------------------------------------------- windows */
static int window_mask(int layer, int x)
{
    /* layer 0-3 BG, 4 OBJ, 5 colour window */
    uint8_t sel = (layer < 2) ? R(0x23) >> (layer * 4) : (layer < 4) ? R(0x24) >> ((layer - 2) * 4) : R(0x25) >> ((layer - 4) * 4);
    sel &= 0x0F;
    int w1en = sel & 2, w1inv = sel & 1, w2en = sel & 8, w2inv = sel & 4;
    if (!w1en && !w2en) return 0;
    int in1 = x >= R(0x26) && x <= R(0x27);
    int in2 = x >= R(0x28) && x <= R(0x29);
    if (w1inv) in1 = !in1;
    if (w2inv) in2 = !in2;
    if (w1en && !w2en) return in1;
    if (w2en && !w1en) return in2;
    uint8_t logic = (layer < 4) ? (R(0x2A) >> (layer * 2)) & 3 : (R(0x2B) >> ((layer - 4) * 2)) & 3;
    switch (logic) {
    case 0: return in1 | in2;
    case 1: return in1 & in2;
    case 2: return in1 ^ in2;
    default: return !(in1 ^ in2);
    }
}

/* ------------------------------------------------------------ backgrounds */
static const uint8_t bpp_for_mode[8][4] = {
    {2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {8, 0, 0, 0} };

static int bg_pixel(int bg, int bpp, int x, int y, uint8_t *prio_out)
{
    uint8_t sc = R(0x07 + bg);
    uint16_t map_base = (uint16_t)((sc & 0xFC) << 8);          /* word address */
    uint8_t nba = (bg < 2) ? R(0x0B) >> (bg * 4) : R(0x0C) >> ((bg - 2) * 4);
    uint16_t chr_base = (uint16_t)((nba & 0x0F) << 12);
    int big = (R(0x05) >> (4 + bg)) & 1;                        /* 16x16 tiles */
    int tsize = big ? 16 : 8;
    int px = (x + g_ppu.hofs[bg]) & 0x3FF;
    int py = (y + g_ppu.vofs[bg]) & 0x3FF;
    int tx = px / tsize, ty = py / tsize;
    int mapw = (sc & 1) ? 64 : 32, maph = (sc & 2) ? 64 : 32;
    tx &= mapw - 1; ty &= maph - 1;
    uint16_t addr = map_base;
    if (tx >= 32) addr += 0x400;
    if (ty >= 32) addr += (mapw == 64) ? 0x800 : 0x400;
    addr += (uint16_t)((ty & 31) * 32 + (tx & 31));
    uint16_t entry = g_ppu.vram[addr & 0x7FFF];
    int tile = entry & 0x3FF, pal = (entry >> 10) & 7;
    int hflip = entry & 0x4000, vflip = entry & 0x8000;
    *prio_out = (entry >> 13) & 1;
    int fx = px % tsize, fy = py % tsize;
    if (hflip) fx = tsize - 1 - fx;
    if (vflip) fy = tsize - 1 - fy;
    if (big) { tile += (fx >= 8) + (fy >= 8) * 16; fx &= 7; fy &= 7; }
    uint16_t words = (uint16_t)(bpp * 4);                       /* words per tile */
    uint16_t taddr = (uint16_t)(chr_base + (tile & 0x3FF) * words);
    int color = 0;
    for (int p = 0; p < bpp / 2; p++) {
        uint16_t w = g_ppu.vram[(taddr + fy + p * 8) & 0x7FFF];
        color |= ((w >> (7 - fx)) & 1) << (p * 2);
        color |= ((w >> (15 - fx)) & 1) << (p * 2 + 1);
    }
    if (!color) return -1;
    if (bpp == 8) return color;
    if (bpp == 2 && (R(0x05) & 7) == 0) return bg * 32 + pal * 4 + color;
    return pal * (1 << bpp) + color;
}

/* ---------------------------------------------------------------- sprites */
static px_t obj_line[256];

static void render_sprites(int y)
{
    static const uint8_t sizes[8][2][2] = {
        {{8,8},{16,16}}, {{8,8},{32,32}}, {{8,8},{64,64}}, {{16,16},{32,32}},
        {{16,16},{64,64}}, {{32,32},{64,64}}, {{16,32},{32,64}}, {{16,32},{32,32}} };
    for (int x = 0; x < 256; x++) obj_line[x].layer = 0xFF;
    uint8_t obsel = R(0x01);
    uint16_t base = (uint16_t)((obsel & 7) << 13);
    uint16_t gap = (uint16_t)(((obsel >> 3) & 3) << 12);
    int count = 0;
    for (int i = 0; i < 128 && count < 32; i++) {
        const uint8_t *o = &g_ppu.oam[i * 4];
        uint8_t hi = (uint8_t)(g_ppu.oam[0x200 + i / 4] >> ((i & 3) * 2));
        int sx = o[0] | ((hi & 1) << 8);
        if (sx >= 256) sx -= 512;
        const uint8_t *sz = sizes[(obsel >> 5) & 7][(hi >> 1) & 1];
        int w = sz[0], h = sz[1];
        int sy = o[1];
        int row = (y - sy) & 0xFF;
        if (row >= h) continue;
        if (sx + w <= 0 || sx >= 256) continue;
        count++;
        int tile = o[2] | ((o[3] & 1) << 8);
        int pal = (o[3] >> 1) & 7, prio = (o[3] >> 4) & 3;
        int hflip = o[3] & 0x40, vflip = o[3] & 0x80;
        if (vflip) row = h - 1 - row;
        for (int cx = 0; cx < w; cx++) {
            int x = sx + cx;
            if (x < 0 || x >= 256 || obj_line[x].layer != 0xFF) continue;
            int fx = hflip ? w - 1 - cx : cx;
            int t = tile;
            int trow = (t >> 4) & 0xF, tcol = t & 0xF;
            tcol = (tcol + fx / 8) & 0xF;
            trow = (trow + row / 8) & 0xF;
            int tt = (t & 0x100) | (trow << 4) | tcol;
            uint16_t addr = (uint16_t)(base + tt * 16 + ((t & 0x100) ? gap : 0));
            int px = fx & 7, py = row & 7;
            int color = 0;
            for (int p = 0; p < 2; p++) {
                uint16_t wv = g_ppu.vram[(addr + py + p * 8) & 0x7FFF];
                color |= ((wv >> (7 - px)) & 1) << (p * 2);
                color |= ((wv >> (15 - px)) & 1) << (p * 2 + 1);
            }
            if (!color) continue;
            obj_line[x].color = (uint16_t)(128 + pal * 16 + color);
            obj_line[x].prio = (uint8_t)prio;
            obj_line[x].layer = 4;
            obj_line[x].cmath = pal >= 4;
        }
    }
}

/* --------------------------------------------------------- compositing */
/* Priority rank: higher draws in front. Index: [layer][prio] for BGs,
 * OBJ uses 4 + prio. Built per mode. */
static int rank_bg[4][2], rank_obj[4];

static void build_ranks(int mode, int bg3hi)
{
    memset(rank_bg, 0, sizeof rank_bg);
    if (mode == 0) {
        /* explicit table (back to front): BG4L BG3L S0 BG4H BG3H S1 BG2L BG1L S2 BG2H BG1H S3 */
        rank_bg[3][0] = 1; rank_bg[2][0] = 2; rank_obj[0] = 3; rank_bg[3][1] = 4; rank_bg[2][1] = 5; rank_obj[1] = 6;
        rank_bg[1][0] = 7; rank_bg[0][0] = 8; rank_obj[2] = 9; rank_bg[1][1] = 10; rank_bg[0][1] = 11; rank_obj[3] = 12;
    } else if (mode == 1) {
        /* back to front: BG3L S0 BG3H(if !bg3hi) BG2L BG1L S1 BG2H BG1H S2 S3 BG3H(if bg3hi) */
        rank_bg[2][0] = 1; rank_obj[0] = 2; rank_bg[2][1] = bg3hi ? 13 : 3;
        rank_bg[1][0] = 4; rank_bg[0][0] = 5; rank_obj[1] = 6; rank_bg[1][1] = 7; rank_bg[0][1] = 8;
        rank_obj[2] = 9; rank_obj[3] = 12;
    } else {
        /* back to front: BG2L S0 BG1L S1 BG2H S2 BG1H S3 */
        rank_bg[1][0] = 1; rank_obj[0] = 2; rank_bg[0][0] = 3; rank_obj[1] = 4; rank_bg[1][1] = 5;
        rank_obj[2] = 6; rank_bg[0][1] = 7; rank_obj[3] = 8;
    }
}

static px_t compose(int x, int y, uint8_t enable, int mode, int sub)
{
    px_t best = { g_ppu.cgram[0], 0, 5, 0 };
    int best_rank = 0;
    for (int bg = 0; bg < 4; bg++) {
        int bpp = bpp_for_mode[mode][bg];
        if (!bpp || !(enable & (1 << bg))) continue;
        if (window_mask(bg, x) && (R(sub ? 0x2F : 0x2E) & (1 << bg))) continue;
        uint8_t prio;
        int c = bg_pixel(bg, bpp, x, y, &prio);
        if (c < 0) continue;
        int rk = rank_bg[bg][prio];
        if (rk > best_rank) { best_rank = rk; best.color = g_ppu.cgram[c & 0xFF]; best.layer = (uint8_t)bg; best.cmath = 1; }
    }
    if ((enable & 0x10) && obj_line[x].layer == 4 && !(window_mask(4, x) && (R(sub ? 0x2F : 0x2E) & 0x10))) {
        int rk = rank_obj[obj_line[x].prio];
        if (rk > best_rank) { best_rank = rk; best.color = g_ppu.cgram[obj_line[x].color]; best.layer = 4; best.cmath = obj_line[x].cmath; }
    }
    if (sub && best.layer == 5) {
        uint8_t r = g_ppu.coldata[0], gg = g_ppu.coldata[1], b = g_ppu.coldata[2];
        best.color = (uint16_t)(r | gg << 5 | b << 10);
    }
    return best;
}

static uint16_t to565(uint16_t c, int bright)
{
    int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    r = r * bright / 15; g = g * bright / 15; b = b * bright / 15;
    return (uint16_t)(r << 11 | (g << 1 | g >> 4) << 5 | b);
}

void ppu_render_line(int y)
{
    if (y < 1 || y > 224) return;
    uint16_t *out = &g_frame[(y - 1) * 256];
    uint8_t inidisp = R(0x00);
    if (inidisp & 0x80) { memset(out, 0, 256 * 2); return; }   /* forced blank */
    int bright = inidisp & 0x0F;
    int mode = R(0x05) & 7;
    build_ranks(mode, R(0x05) & 8);
    render_sprites(y);
    uint8_t tm = R(0x2C), ts = R(0x2D), cgwsel = R(0x30), cgadsub = R(0x31);
    for (int x = 0; x < 256; x++) {
        px_t m = compose(x, y, tm, mode, 0);
        uint16_t c = m.color;
        /* colour math */
        int layer_bit = m.layer == 5 ? 0x20 : m.layer == 4 ? 0x10 : (1 << m.layer);
        int in_cwin = window_mask(5, x);
        int clip_main = ((cgwsel >> 6) & 3) == 3 || (((cgwsel >> 6) & 3) == 1 && !in_cwin) || (((cgwsel >> 6) & 3) == 2 && in_cwin);
        int prevent = ((cgwsel >> 4) & 3) == 3 || (((cgwsel >> 4) & 3) == 1 && !in_cwin) || (((cgwsel >> 4) & 3) == 2 && in_cwin);
        if (clip_main) c = 0;
        if ((cgadsub & layer_bit) && m.cmath && !prevent) {
            uint16_t s;
            int half = cgadsub & 0x40;
            if (cgwsel & 2) {
                px_t sp = compose(x, y, ts, mode, 1);
                s = sp.color;
                if (sp.layer == 5) half = 0 | (cgadsub & 0x40 ? 1 : 0);
            } else {
                s = (uint16_t)(g_ppu.coldata[0] | g_ppu.coldata[1] << 5 | g_ppu.coldata[2] << 10);
            }
            if (clip_main) half = 0;
            int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
            int sr = s & 31, sg = (s >> 5) & 31, sb = (s >> 10) & 31;
            if (cgadsub & 0x80) { r -= sr; g -= sg; b -= sb; if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0; }
            else { r += sr; g += sg; b += sb; }
            if (half) { r >>= 1; g >>= 1; b >>= 1; }
            if (r > 31) r = 31;
            if (g > 31) g = 31;
            if (b > 31) b = 31;
            c = (uint16_t)(r | g << 5 | b << 10);
        }
        out[x] = to565(c, bright);
    }
}
