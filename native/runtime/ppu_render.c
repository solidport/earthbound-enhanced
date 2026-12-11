/* Native SNES picture renderer (software, per scanline, line-buffered).
 *
 * Each scanline: every enabled background is decoded once into a line
 * buffer (one tile-map read and one tile-row decode per 8 pixels), sprites
 * into another, window masks are computed once, then layers are combined
 * by priority with colour math and brightness. Called once per visible line
 * so HDMA effects land on the right lines. Output is RGB565.
 *
 * Covers what EarthBound uses: BG modes 0-3, sprites with priorities,
 * windows, colour math (add/subtract/half, fixed colour, sub screen),
 * brightness and forced blank.
 */
#include "snes_hw.h"
#include "remote.h"
#include <stdlib.h>
#include <string.h>

uint16_t g_frame[256 * 224];
/* Widescreen: the same picture rendered with extra columns on each side
 * (screen x from -margin to 255+margin). The SNES only ever showed x 0..255,
 * so anything outside comes from the parts of the tile maps and sprite list
 * the game already keeps just off screen. */
uint16_t g_frame_wide[PPU_WIDE_MAX * 224];
int g_wide_margin;

/* The 3D view drawn by the graphics chip covers the map layers (BG1, BG2):
 * when nothing will show this frame's 2D picture (the GamePad shows the
 * town map, or skips this frame), the frontend says so and they are left
 * out of it, on lines without colour maths or windows over them, except
 * every eighth line (the 3D view tells a dark place by those). Should the
 * 2D picture be needed after all (the 3D view not drawn: a battle swirl, a
 * flash), the whole frame is drawn again first: ppu_redraw_full. */
extern int g_v3_hw;
int g_ppu_skip_map;
int g_ppu_map_skipped;                 /* lines of this frame without the map layers */
static int skip_frame, redrawing;

#define LB (256 + 2 * PPU_WIDE_MARGIN_MAX)      /* line buffer width */

#define R(r) (g_ppu.reg[(r) & 0x3F])

static const uint8_t bpp_for_mode[8][4] = {
    {2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {8, 0, 0, 0} };

/* line buffers: colour index 0 = transparent */
/* index i = screen x + margin */
static uint8_t bg_col[4][LB], bg_pri[4][LB];
static uint8_t obj_col[LB], obj_pri[LB], obj_math[LB], obj_idx[LB];
static uint8_t win_mask[6][LB];           /* BG1-4, OBJ, colour window */
static int M, W;                           /* margin and width of this line */
static int X0, X1;                         /* the columns drawn: all, or the middle 256 of a screen kept at 4:3 */
static uint8_t rank_bg[4][2], rank_obj[4];  /* drawing order, see build_ranks */
static uint8_t win_used[6];

/* --------------------------------------------------------------- windows */
/* window 1 or 2 as a mask over the line: inside [l, r] of the original 256
 * columns; the sides beyond take the value of the nearest edge column */
static void window_span(uint8_t *m, int l, int r)
{
    memset(m, 0, (size_t)W);
    if (l > r) return;
    int lo = l == 0 ? 0 : l + M, hi = r == 255 ? W - 1 : r + M;
    memset(m + lo, 1, (size_t)(hi - lo + 1));
}

static void build_windows(void)
{
    static uint8_t w1m[LB], w2m[LB];
    uint8_t l1 = R(0x26), r1 = R(0x27), l2 = R(0x28), r2 = R(0x29);
    uint8_t sel6[6] = { (uint8_t)(R(0x23) & 15), (uint8_t)(R(0x23) >> 4), (uint8_t)(R(0x24) & 15),
                        (uint8_t)(R(0x24) >> 4), (uint8_t)(R(0x25) & 15), (uint8_t)(R(0x25) >> 4) };
    int need1 = 0, need2 = 0;
    for (int layer = 0; layer < 6; layer++) { need1 |= sel6[layer] & 2; need2 |= sel6[layer] & 8; }
    if (need1) window_span(w1m, l1, r1);
    if (need2) window_span(w2m, l2, r2);
    for (int layer = 0; layer < 6; layer++) {
        uint8_t sel = sel6[layer];
        int w1en = sel & 2, w2en = sel & 8;
        uint8_t inv1 = (uint8_t)(sel & 1), inv2 = (uint8_t)((sel >> 2) & 1);
        win_used[layer] = (w1en || w2en) ? 1 : 0;
        if (!win_used[layer]) continue;
        uint8_t logic = (layer < 4) ? (R(0x2A) >> (layer * 2)) & 3 : (R(0x2B) >> ((layer - 4) * 2)) & 3;
        uint8_t *m = win_mask[layer];
        if (w1en && !w2en)      for (int i = 0; i < W; i++) m[i] = w1m[i] ^ inv1;
        else if (w2en && !w1en) for (int i = 0; i < W; i++) m[i] = w2m[i] ^ inv2;
        else switch (logic) {
            case 0:  for (int i = 0; i < W; i++) m[i] = (uint8_t)((w1m[i] ^ inv1) | (w2m[i] ^ inv2)); break;
            case 1:  for (int i = 0; i < W; i++) m[i] = (uint8_t)((w1m[i] ^ inv1) & (w2m[i] ^ inv2)); break;
            case 2:  for (int i = 0; i < W; i++) m[i] = (uint8_t)((w1m[i] ^ inv1) ^ (w2m[i] ^ inv2)); break;
            default: for (int i = 0; i < W; i++) m[i] = (uint8_t)(1 ^ (w1m[i] ^ inv1) ^ (w2m[i] ^ inv2)); break;
        }
    }
}

/* ----------------------------------------------------------- backgrounds */
/* expand[b]: the 8 bits of a bit plane byte spread into 8 bytes, byte k
 * holding the bit for screen column k (MSB first); expand_rev for flipped
 * tiles. Built byte by byte, so it is right on big- and little-endian CPUs. */
static uint64_t expand[256], expand_rev[256];
static int expand_ready;
static void build_expand(void)
{
    for (int b = 0; b < 256; b++) {
        uint8_t f[8], r[8];
        for (int k = 0; k < 8; k++) { f[k] = (uint8_t)((b >> (7 - k)) & 1); r[k] = (uint8_t)((b >> k) & 1); }
        memcpy(&expand[b], f, 8);
        memcpy(&expand_rev[b], r, 8);
    }
    expand_ready = 1;
}

static void render_bg_line(int bg, int bpp, int mode, int y)
{
    uint8_t *col = bg_col[bg], *pri = bg_pri[bg];
    uint8_t sc = R(0x07 + bg);
    uint16_t map_base = (uint16_t)((sc & 0xFC) << 8);
    uint8_t nba = (bg < 2) ? R(0x0B) >> (bg * 4) : R(0x0C) >> ((bg - 2) * 4);
    uint16_t chr_base = (uint16_t)((nba & 0x0F) << 12);
    int big = (R(0x05) >> (4 + bg)) & 1;
    int tsize = big ? 16 : 8;
    int mapw = (sc & 1) ? 64 : 32, maph = (sc & 2) ? 64 : 32;
    int py = (y + g_ppu.vofs[bg]) & 0x3FF;
    int ty = (py / tsize) & (maph - 1);
    int fy0 = py % tsize;
    uint16_t words = (uint16_t)(bpp * 4);
    int palbase = (bpp == 2 && mode == 0) ? bg * 32 : 0;
    int palsize = 1 << bpp;
    int hofs = g_ppu.hofs[bg];

    int x = (bg < 4 && !(g_wide_bg_mask & (1 << bg))) ? X0 : 0;   /* index into the line buffer */
    int xend = (bg < 4 && !(g_wide_bg_mask & (1 << bg))) ? X1 : W;
    while (x < xend) {
        int px = (x - M + hofs) & 0x3FF;
        int tx = (px / tsize) & (mapw - 1);
        uint16_t addr = map_base;
        if (tx >= 32) addr += 0x400;
        if (ty >= 32) addr += (mapw == 64) ? 0x800 : 0x400;
        addr += (uint16_t)((ty & 31) * 32 + (tx & 31));
        uint16_t entry = g_ppu.vram[addr & 0x7FFF];
        int fx_start = px % tsize;              /* first tile column on screen */
        int run = tsize - fx_start;
        if (run > xend - x) run = xend - x;
        /* widescreen overworld: tiles wholly outside the original screen
         * come from the game's map data, not from VRAM */
        if (M && g_wide_overworld && bg < 2 && tsize == 8 && (x + run <= M || x >= M + 256))
            entry = wide_map_entry(bg, (px >> 3) & 127, (py >> 3) & 127);
        int tile = entry & 0x3FF, pal = (entry >> 10) & 7;
        int hflip = entry & 0x4000, vflip = entry & 0x8000;
        uint8_t prio = (uint8_t)((entry >> 13) & 1);
        int fy = vflip ? tsize - 1 - fy0 : fy0;

        for (int half = 0; half < (big ? 2 : 1); half++) {
            int lo = half * 8;                   /* columns lo..lo+7 of this tile */
            if (lo + 8 <= fx_start || lo >= fx_start + run) continue;
            int sub = tile;
            if (big) sub = tile + (hflip ? 1 - half : half) + ((fy >= 8) ? 16 : 0);
            uint16_t taddr = (uint16_t)(chr_base + (sub & 0x3FF) * words + (fy & 7));
            const uint64_t *ex = hflip ? expand_rev : expand;
            uint16_t w0 = g_ppu.vram[taddr & 0x7FFF];
            uint64_t v = ex[w0 & 0xFF] | ex[w0 >> 8] << 1;
            if (bpp >= 4) {
                uint16_t w1 = g_ppu.vram[(taddr + 8) & 0x7FFF];
                v |= ex[w1 & 0xFF] << 2 | ex[w1 >> 8] << 3;
                if (bpp == 8) {
                    uint16_t w2 = g_ppu.vram[(taddr + 16) & 0x7FFF], w3 = g_ppu.vram[(taddr + 24) & 0x7FFF];
                    v |= ex[w2 & 0xFF] << 4 | ex[w2 >> 8] << 5 | ex[w3 & 0xFF] << 6 | ex[w3 >> 8] << 7;
                }
            }
            uint8_t pix[8];
            memcpy(pix, &v, 8);                  /* pix[k] = colour of column k, left to right */
            int base = (bpp == 8) ? 0 : palbase + pal * palsize;
            uint8_t rank = rank_bg[bg][prio];    /* stored instead of the priority bit */
            int k0 = fx_start > lo ? fx_start - lo : 0;
            int k1 = fx_start + run < lo + 8 ? fx_start + run - lo : 8;
            uint8_t *cp = col + x + (lo - fx_start), *pp = pri + x + (lo - fx_start);
            if (k0 == 0 && k1 == 8) {
                /* a whole tile row at once: 8 pixels in one 64-bit word
                 * (colour + base where not 0, the rank where not 0) */
                const uint64_t lo7 = 0x7F7F7F7F7F7F7F7FULL, ones = 0x0101010101010101ULL;
                uint64_t nz = (((v & lo7) + lo7) | v) & ~lo7;        /* 0x80 in each byte that is not 0 */
                uint64_t m = (nz >> 7) * 0xFF;                     /* 0xFF in each such byte */
                uint64_t cw = (v + ones * (uint64_t)(base & 0xFF)) & m, pw = ones * rank & m;
                memcpy(cp, &cw, 8);
                memcpy(pp, &pw, 8);
            } else
            for (int k = k0; k < k1; k++) {
                int c = pix[k];
                cp[k] = (uint8_t)(c ? base + c : 0);
                pp[k] = c ? rank : 0;
            }
        }
        x += run;
    }
    if (M && !(g_wide_bg_mask & (1 << bg))) {       /* keep this layer inside the original 256 */
        memset(col, 0, (size_t)M);
        memset(col + M + 256, 0, (size_t)M);
        memset(pri, 0, (size_t)M);
        memset(pri + M + 256, 0, (size_t)M);
    }
}

/* ---------------------------------------------------------------- sprites */
static void render_sprites(int y)
{
    static const uint8_t sizes[8][2][2] = {
        {{8,8},{16,16}}, {{8,8},{32,32}}, {{8,8},{64,64}}, {{16,16},{32,32}},
        {{16,16},{64,64}}, {{32,32},{64,64}}, {{16,32},{32,64}}, {{16,32},{32,32}} };
    memset(obj_col, 0, sizeof obj_col);
    memset(obj_pri, 0, sizeof obj_pri);
    uint8_t obsel = R(0x01);
    uint16_t base = (uint16_t)((obsel & 7) << 13);
    uint16_t gap = (uint16_t)(((obsel >> 3) & 3) << 12);
    /* Sprites reach into the widescreen sides only on screens that are
     * widened; elsewhere use exactly the original 256-pixel rules (so a
     * sprite parked at X=256 to hide it is still hidden and still counts
     * the same towards the 32-per-line limit). */
    int SM = (M && (g_wide_bg_mask & 0x10)) ? M : 0;
    int count = 0, extra = 0;
    for (int i = 0; i < 128 && count < 32; i++) {
        const uint8_t *o = &g_ppu.oam[i * 4];
        uint8_t hi = (uint8_t)(g_ppu.oam[0x200 + i / 4] >> ((i & 3) * 2));
        int sx = o[0] | ((hi & 1) << 8);
        if (sx >= 256 + SM) sx -= 512;       /* 9-bit X: high values are off the left */
        const uint8_t *sz = sizes[(obsel >> 5) & 7][(hi >> 1) & 1];
        int w = sz[0], h = sz[1];
        int row = (y - o[1]) & 0xFF;
        if (row >= h || sx + w <= -SM || sx >= 256 + SM) continue;
        if (sx + w <= 0 || sx >= 256) {      /* only in the widescreen sides */
            if (++extra > 32) continue;
        } else {
            count++;
        }
        int tile = o[2] | ((o[3] & 1) << 8);
        int pal = (o[3] >> 1) & 7, prio = (o[3] >> 4) & 3;
        int hflip = o[3] & 0x40, vflip = o[3] & 0x80;
        if (vflip) row = h - 1 - row;
        for (int tc = 0; tc < w / 8; tc++) {
            int tcol = ((tile & 0xF) + tc) & 0xF;
            int trow = (((tile >> 4) & 0xF) + row / 8) & 0xF;
            int tt = (tile & 0x100) | (trow << 4) | tcol;
            uint16_t addr = (uint16_t)(base + tt * 16 + ((tile & 0x100) ? gap : 0) + (row & 7));
            uint16_t w0 = g_ppu.vram[addr & 0x7FFF], w1 = g_ppu.vram[(addr + 8) & 0x7FFF];
            for (int k = 0; k < 8; k++) {
                int cx = tc * 8 + k;
                int x = sx + (hflip ? w - 1 - cx : cx) + M;
                if (x < 0 || x >= W || obj_col[x]) continue;
                int b = 7 - k;
                int c = ((w0 >> b) & 1) | (((w0 >> (b + 8)) & 1) << 1)
                      | (((w1 >> b) & 1) << 2) | (((w1 >> (b + 8)) & 1) << 3);
                if (!c) continue;
                obj_col[x] = (uint8_t)(128 + pal * 16 + c);
                obj_idx[x] = (uint8_t)i;
                obj_pri[x] = rank_obj[prio];
                obj_math[x] = pal >= 4;
            }
        }
    }
    /* other players (online play): behind the game's own sprites, in front
     * of what their priority puts them in front of, like the party */
    for (int s = 0; s < g_nremote_spr; s++) {
        const remote_spr_t *e = &g_remote_spr[s];
        int row = y - e->y;                  /* like OAM: the picture's row on this line */
        if (row < 0 || row >= e->h) continue;
        const uint8_t *px = e->pix + (size_t)row * (size_t)e->w;
        for (int cx = 0; cx < e->w; cx++) {
            uint8_t c = px[cx];
            int x = e->x + cx + M;
            if (!c || x < 0 || x >= W || obj_col[x]) continue;
            obj_col[x] = (uint8_t)(128 + c);
            obj_idx[x] = 0xFE;
            obj_pri[x] = rank_obj[e->prio & 3];
            obj_math[x] = (c >> 4) >= 4;
        }
    }
}

/* ------------------------------------------------------------ priorities */

static void build_ranks(int mode, int bg3hi)
{
    memset(rank_bg, 0, sizeof rank_bg);
    if (mode == 0) {   /* back to front: BG4L BG3L S0 BG4H BG3H S1 BG2L BG1L S2 BG2H BG1H S3 */
        rank_bg[3][0] = 1; rank_bg[2][0] = 2; rank_obj[0] = 3; rank_bg[3][1] = 4; rank_bg[2][1] = 5; rank_obj[1] = 6;
        rank_bg[1][0] = 7; rank_bg[0][0] = 8; rank_obj[2] = 9; rank_bg[1][1] = 10; rank_bg[0][1] = 11; rank_obj[3] = 12;
    } else if (mode == 1) {   /* BG3L S0 BG3H S1 BG2L BG1L S2 BG2H BG1H S3 (BG3H on top if bit set) */
        rank_bg[2][0] = 1; rank_obj[0] = 2; rank_bg[2][1] = bg3hi ? 13 : 3; rank_obj[1] = 4;
        rank_bg[1][0] = 5; rank_bg[0][0] = 6; rank_obj[2] = 7; rank_bg[1][1] = 8; rank_bg[0][1] = 9;
        rank_obj[3] = 10;
    } else {                  /* BG2L S0 BG1L S1 BG2H S2 BG1H S3 */
        rank_bg[1][0] = 1; rank_obj[0] = 2; rank_bg[0][0] = 3; rank_obj[1] = 4; rank_bg[1][1] = 5;
        rank_obj[2] = 6; rank_bg[0][1] = 7; rank_obj[3] = 8;
    }
}

/* Per-pixel ranks for one screen (main or sub): rank of the visible pixel of
 * each layer (0 = transparent or hidden by a window), so the front pixel is
 * just the highest of five bytes. */
static uint8_t zero_line[LB];
static uint8_t main_rk[5][LB], sub_rk[5][LB];

static int win_hid;                /* a window hid part of a layer on this line */
static void build_screen(uint8_t (*rk)[LB], const uint8_t **ptr, uint8_t enable, uint8_t wmask_enable, int nbg)
{
    /* bg_pri / obj_pri already hold each pixel's rank (0 = transparent);
     * copy only for layers a window hides parts of */
    for (int l = 0; l < 5; l++) {
        int bit = 1 << l;
        int present = l == 4 ? 1 : l < nbg;
        if (!present || !(enable & bit)) { ptr[l] = zero_line; continue; }
        const uint8_t *src = l == 4 ? obj_pri : bg_pri[l];
        if ((wmask_enable & bit) && win_used[l]) {
            uint8_t *r = rk[l];
            const uint8_t *m = win_mask[l];
            int hid = 0;
            for (int x = 0; x < W; x++) { hid |= m[x] && src[x]; r[x] = m[x] ? 0 : src[x]; }
            win_hid |= hid;
            ptr[l] = r;
        } else {
            ptr[l] = src;
        }
    }
}

/* front layer at x: 0-3 BG, 4 OBJ, 5 backdrop */
static inline int pick(const uint8_t **p, int x)
{
    int best = 0, layer = 5;
    if (p[0][x] > best) { best = p[0][x]; layer = 0; }
    if (p[1][x] > best) { best = p[1][x]; layer = 1; }
    if (p[2][x] > best) { best = p[2][x]; layer = 2; }
    if (p[3][x] > best) { best = p[3][x]; layer = 3; }
    if (p[4][x] > best) { layer = 4; }
    return layer;
}

static inline uint16_t layer_color(int layer, int x)
{
    if (layer == 5) return g_ppu.cgram[0];
    if (layer == 4) return g_ppu.cgram[obj_col[x]];
    return g_ppu.cgram[bg_col[layer][x]];
}

/* BGR555 -> RGB565 with the screen brightness applied, one table per
 * brightness level, built the first time that level is used. The frontend
 * can grade the colours (colour options, the day/night tint): set 1 is the
 * tinted grade, used while g_ppu_tint is set. A grade is applied before the
 * brightness, so fades still go to black. */
static uint16_t *conv_tab[2][16];
static ppu_grade_fn grade;
static unsigned grade_gen, built_gen;
int g_ppu_tint;
void ppu_set_grade(ppu_grade_fn f) { grade = f; grade_gen++; }
void ppu_grade_changed(void) { grade_gen++; }
static const uint16_t *conv_for(int bright);
const uint16_t *ppu_conv(int bright) { return conv_for(bright & 15); }
static const uint16_t *conv_for(int bright)
{
    if (built_gen != grade_gen) {                    /* a new grade: build again as needed */
        for (int s = 0; s < 2; s++)
            for (int b = 0; b < 16; b++) { free(conv_tab[s][b]); conv_tab[s][b] = NULL; }
        built_gen = grade_gen;
    }
    int set = g_ppu_tint && grade ? 1 : 0;
    if (!conv_tab[set][bright]) {
        uint16_t *t = (uint16_t *)malloc(32768 * sizeof *t);
        if (!t) return NULL;
        if (!grade) {
            for (int c = 0; c < 32768; c++) {
                int r5 = (c & 31) * bright / 15, g5 = ((c >> 5) & 31) * bright / 15, b5 = ((c >> 10) & 31) * bright / 15;
                t[c] = (uint16_t)(r5 << 11 | (g5 << 1 | g5 >> 4) << 5 | b5);
            }
        } else {
            for (int c = 0; c < 32768; c++) {
                int rgb[3] = { (c & 31) * 255 / 31, ((c >> 5) & 31) * 255 / 31, ((c >> 10) & 31) * 255 / 31 };
                grade(rgb, set);
                for (int k = 0; k < 3; k++) {
                    int v = rgb[k] * bright / 15;
                    rgb[k] = v < 0 ? 0 : v > 255 ? 255 : v;
                }
                t[c] = (uint16_t)((rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | (rgb[2] >> 3));
            }
        }
        conv_tab[set][bright] = t;
    }
    return conv_tab[set][bright];
}

/* the whole 2D picture of this frame again, map layers and all (lines 1 to
 * 223, the HDMA tables played again for them), when some were left out */
void ppu_redraw_full(void)
{
    if (!g_ppu_map_skipped || redrawing) return;
    int cap = g_v3_capture;
    g_v3_capture = 0;                                  /* (the 3D view's records stay as they are) */
    redrawing = 1;
    hw_hdma_init();
    for (unsigned y = 0; y <= 224; y++) {
        hw_hdma_line(y);
        if (y >= 1 && y < 224) ppu_render_line((int)y);
    }
    redrawing = 0;
    g_v3_capture = cap;
    g_ppu_map_skipped = 0;
    int m = g_wide_margin < 0 ? 0 : g_wide_margin > PPU_WIDE_MARGIN_MAX ? PPU_WIDE_MARGIN_MAX : g_wide_margin;
    if (m) wide_clip_frame(m, 223);
}

void ppu_render_line(int y)
{
    if (y < 1 || y > 224) return;
    if (y == 1 && !redrawing) {
        wide_frame_start(); view3d_frame_start(); remote_frame_start();
        skip_frame = g_ppu_skip_map && g_v3_capture && g_v3_hw;
        g_ppu_map_skipped = 0;
    }
    if (!expand_ready) build_expand();
    M = g_wide_margin;
    if (M < 0) M = 0;
    if (M > PPU_WIDE_MARGIN_MAX) M = PPU_WIDE_MARGIN_MAX;
    W = 256 + 2 * M;
    /* a screen kept at 4:3 (no layer widened: title, story scenes, battles
     * with backgrounds that stay 4:3) only needs its middle 256 columns:
     * the sides end up black anyway */
    X0 = 0; X1 = W;
    if (M && !(g_wide_bg_mask & 0x1F) && !g_v3_capture) { X0 = M; X1 = M + 256; }
    uint16_t *out = M ? &g_frame_wide[(y - 1) * W] : &g_frame[(y - 1) * 256];
    uint8_t inidisp = R(0x00);
    /* Line 224 often holds leftovers from the tile maps (EarthBound never
     * clears that row); TVs hid it in the overscan, the GamePad shows it. */
    if (y == 224) inidisp |= 0x80;
    if (y == 224 && M && !g_ppu_map_skipped) wide_clip_frame(M, 223);   /* lines 1-223 are drawn (map left out: when drawn again) */
    if (y == 224) {
        view3d_frame_end(M, 223);
        if (g_ppu_map_skipped && !g_v3_ready) ppu_redraw_full();      /* the 2D picture after all */
    }
    if (inidisp & 0x80) {
        if (g_v3_capture && y < 224) {
            memset(g_v3_layer + (size_t)(y - 1) * (size_t)W, 5, (size_t)W);
            memset(g_v3_owner + (size_t)(y - 1) * (size_t)W, 0xFF, (size_t)W);
            g_v3_rowtop[y - 1] = 0;
        }
        memset(out, 0, (size_t)W * 2);
        if (M) memset(&g_frame[(y - 1) * 256], 0, 256 * 2);
        return;
    }
    const uint16_t *conv = conv_for(inidisp & 0x0F);
    if (!conv) return;
    int mode = R(0x05) & 7;
    uint8_t tm = R(0x2C), ts = R(0x2D), cgwsel = R(0x30), cgadsub = R(0x31);
    int use_sub = (cgwsel & 2) && (cgadsub & 0x3F);
    uint8_t layers = (uint8_t)(tm | (use_sub ? ts : 0));

    build_ranks(mode, R(0x05) & 8);
    build_windows();
    /* the map layers left out (see g_ppu_skip_map): not on a line with
     * colour maths or a window over them, whose picture the 3D view uses */
    int skip_map = skip_frame && !redrawing && mode == 1 && (y & 7) && !(cgadsub & 0x3F) && !(cgwsel & 0xC0)
                   && !((R(0x2E) & 3) && (win_used[0] || win_used[1]));
    if (skip_map) g_ppu_map_skipped++;
    int nbg = 0;
    for (int bg = 0; bg < 4; bg++) {
        int bpp = bpp_for_mode[mode][bg];
        if (!bpp) break;
        nbg = bg + 1;
        if ((layers & (1 << bg)) && !(skip_map && bg < 2)) render_bg_line(bg, bpp, mode, y);
        else { memset(bg_col[bg], 0, (size_t)W); memset(bg_pri[bg], 0, (size_t)W); }
    }
    if (layers & 0x10) render_sprites(y);
    else { memset(obj_col, 0, sizeof obj_col); memset(obj_pri, 0, sizeof obj_pri); }
    if (M && !(g_wide_bg_mask & 0x10)) {              /* sprites too stay inside 256 */
        memset(obj_col, 0, (size_t)M);
        memset(obj_col + M + 256, 0, (size_t)M);
        memset(obj_pri, 0, (size_t)M);
        memset(obj_pri + M + 256, 0, (size_t)M);
    }

    const uint8_t *mp[5], *sp[5];
    uint8_t tmw = R(0x2E), tsw = R(0x2F);
    /* 3D view: note which layer each pixel came from and which sprite
     * covers it (shown or hidden) */
    uint8_t *cap_layer = NULL;
    if (g_v3_capture) {
        cap_layer = g_v3_layer + (size_t)(y - 1) * (size_t)W;
        g_v3_rowtop[y - 1] = 0;
        uint8_t *own = g_v3_owner + (size_t)(y - 1) * (size_t)W;
        uint8_t *objc = g_v3_objc + (size_t)(y - 1) * (size_t)W;
        for (int x = 0; x < W; x++) { own[x] = obj_col[x] ? obj_idx[x] : 0xFF; objc[x] = obj_col[x]; }
        /* 3D: only for effects that change what is seen (the game can
         * leave maths set up but prevented everywhere, as after a battle
         * won without fighting: that must not keep the map in 2D) */
        g_v3_math_regs = (uint32_t)cgadsub << 24 | (uint32_t)cgwsel << 16 | (uint32_t)tmw << 8 | R(0x2C);
        win_hid = 0;
        if (g_v3_fxrow[y - 1]) { memset(g_v3_fx + (size_t)(y - 1) * (size_t)W, 0, (size_t)W * 4); g_v3_fxrow[y - 1] = 0; }
    }
    build_screen(main_rk, mp, tm, tmw, nbg);
    if (cap_layer && win_hid) { g_v3_math = 1; g_v3_math_why |= 4; }
    int clip_mode = (cgwsel >> 6) & 3, prevent_mode = (cgwsel >> 4) & 3;

    if (!(cgadsub & 0x3F) && clip_mode == 0) {       /* no colour maths: the common case */
        if (cap_layer) {
            int top = 0;
            for (int x = 0; x < W; x++) { int l = pick(mp, x); cap_layer[x] = (uint8_t)l; top |= l == 2 || l == 4; out[x] = conv[layer_color(l, x) & 0x7FFF]; }
            g_v3_rowtop[y - 1] = (uint8_t)top;
        } else {
            for (int x = X0; x < X1; x++) out[x] = conv[layer_color(pick(mp, x), x) & 0x7FFF];
        }
    } else {
        if (cgwsel & 2) build_screen(sub_rk, sp, ts, tsw, nbg);
        uint16_t fixed = (uint16_t)(g_ppu.coldata[0] | g_ppu.coldata[1] << 5 | g_ppu.coldata[2] << 10);
        /* clip to black / prevent maths, outside (index 0) or inside (1) the colour window */
        uint8_t clip_in[2], prevent_in[2];
        for (int w = 0; w < 2; w++) {
            clip_in[w] = (uint8_t)(clip_mode == 3 || (clip_mode == 1 && !w) || (clip_mode == 2 && w));
            prevent_in[w] = (uint8_t)(prevent_mode == 3 || (prevent_mode == 1 && !w) || (prevent_mode == 2 && w));
        }
        static const uint8_t layer_bits[6] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20 };
        const uint8_t *cwin = win_used[5] ? win_mask[5] : NULL;
        int changed = 0;
        for (int x = X0; x < X1; x++) {
            int layer = pick(mp, x);
            if (cap_layer) { cap_layer[x] = (uint8_t)layer; if (layer == 2 || layer == 4) g_v3_rowtop[y - 1] = 1; }
            uint16_t c = layer_color(layer, x), c0 = c;
            int math_ok = layer == 4 ? obj_math[x] : 1;
            int in_cwin = cwin ? cwin[x] : 0;
            int clip = clip_in[in_cwin];
            int prevent = prevent_in[in_cwin];
            if (clip) c = 0;
            int layer_bit = layer_bits[layer];
            uint32_t exact = 0;                          /* for the 3D view: the fixed colour's maths as they are */
            if ((cgadsub & layer_bit) && math_ok && !prevent) {
                uint16_t sc;
                int half = (cgadsub & 0x40) != 0, sub_layer = 0;
                if (cgwsel & 2) {
                    int sl = pick(sp, x);
                    if (sl == 5) { sc = fixed; half = 0; } else { sc = layer_color(sl, x); sub_layer = 1; }
                } else {
                    sc = fixed;
                }
                if (clip) half = 0;
                if (cap_layer && !sub_layer && !clip && (fixed || half))
                    exact = fx_rgb8(fixed) | V3_FX_EXACT | (cgadsub & 0x80 ? V3_FX_SUB : 0) | (half ? V3_FX_HALF : 0);
                int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                int sr = sc & 31, sg = (sc >> 5) & 31, sb = (sc >> 10) & 31;
                if (cgadsub & 0x80) { r -= sr; g -= sg; b -= sb; if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0; }
                else { r += sr; g += sg; b += sb; }
                if (half) { r >>= 1; g >>= 1; b >>= 1; }
                if (r > 31) r = 31;
                if (g > 31) g = 31;
                if (b > 31) b = 31;
                c = (uint16_t)(r | g << 5 | b << 10);
            }
            if (exact) {
                /* for the 3D view: the game adds or subtracts its fixed
                 * colour here (the battle swirls, every colour of them, fades
                 * and tints), so the 3D picture gets exactly that, whatever
                 * colour it has here (even where the game's own pixel did not
                 * change: subtracting red from red, say) */
                changed = 1;
                g_v3_fx[(size_t)(y - 1) * (size_t)W + (size_t)x] = exact;
            } else if (cap_layer && clip && ((c ^ c0) & 0x7FFF)) {
                /* clipped to black first: the result is the same whatever
                 * colour was there, so it is laid over as it is */
                changed = 1;
                g_v3_fx[(size_t)(y - 1) * (size_t)W + (size_t)x] = fx_rgb8(c) | 255;
            } else if (cap_layer && ((c ^ c0) & 0x7FFF)) {
                /* for the 3D view: the same change as a colour k laid over it
                 * with strength a, so that c0 * (1 - a) + k * a = c here.
                 * a comes from how much darker or lighter it got, k is then
                 * worked out per channel: a darkening gives black, a tint
                 * its own colour (maths with another layer: an approximation) */
                changed = 1;
                /* the same pair of colours comes up again and again: kept */
                static uint32_t fxc_key[2048], fxc_val[2048];
                uint32_t pk = (uint32_t)(c0 & 0x7FFF) << 15 | (c & 0x7FFF);
                uint32_t slot = (pk * 2654435761u) >> 21;
                if (fxc_key[slot] == pk + 1) { g_v3_fx[(size_t)(y - 1) * (size_t)W + (size_t)x] = fxc_val[slot]; out[x] = conv[c & 0x7FFF]; continue; }
                int r0 = c0 & 31, g0 = (c0 >> 5) & 31, b0 = (c0 >> 10) & 31;
                int r1 = c & 31, g1 = (c >> 5) & 31, b1 = (c >> 10) & 31;
                int l0 = r0 * 2 + g0 * 4 + b0, l1 = r1 * 2 + g1 * 4 + b1;     /* 0..217 */
                int a;                                                  /* 0..256 */
                if (l1 < l0) a = 256 - l1 * 256 / l0;
                else if (l1 > l0) a = (l1 - l0) * 256 / (217 - l0 > 0 ? 217 - l0 : 1);
                else a = 128;                                           /* same brightness, another hue */
                if (a < 64) a = 64;                                     /* (k stays in range for a tint) */
                if (a > 256) a = 256;
                int k[3], c0c[3] = { r0, g0, b0 }, c1c[3] = { r1, g1, b1 };
                for (int ch = 0; ch < 3; ch++) {
                    int v = (c1c[ch] * 256 - c0c[ch] * (256 - a)) / a;     /* 5-bit */
                    k[ch] = v < 0 ? 0 : v > 31 ? 31 : v;
                }
                uint32_t A = (uint32_t)(a > 255 ? 255 : a);
                uint32_t fxv = (uint32_t)(k[0] << 3 | k[0] >> 2) << 24 | (uint32_t)(k[1] << 3 | k[1] >> 2) << 16 | (uint32_t)(k[2] << 3 | k[2] >> 2) << 8 | A;
                fxc_key[slot] = pk + 1; fxc_val[slot] = fxv;
                g_v3_fx[(size_t)(y - 1) * (size_t)W + (size_t)x] = fxv;
            }
            out[x] = conv[c & 0x7FFF];
        }
        if (cap_layer && changed) { g_v3_fxrow[y - 1] = 1; g_v3_math_why |= 1; }
    }
    if (M && !(g_wide_bg_mask & 0x0F)) {
        /* a screen kept at 4:3 (title, intro, story scenes): plain black
         * sides, as on a TV, not the screen's backdrop colour */
        memset(out, 0, (size_t)M * 2);
        memset(out + M + 256, 0, (size_t)M * 2);
    }
    if (M) memcpy(&g_frame[(y - 1) * 256], out + M, 256 * 2);
}
