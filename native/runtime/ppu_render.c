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
#include <string.h>

uint16_t g_frame[256 * 224];
/* Widescreen: the same picture rendered with extra columns on each side
 * (screen x from -margin to 255+margin). The SNES only ever showed x 0..255,
 * so anything outside comes from the parts of the tile maps and sprite list
 * the game already keeps just off screen. */
uint16_t g_frame_wide[PPU_WIDE_MAX * 224];
int g_wide_margin;

#define LB (256 + 2 * PPU_WIDE_MARGIN_MAX)      /* line buffer width */

#define R(r) (g_ppu.reg[(r) & 0x3F])

static const uint8_t bpp_for_mode[8][4] = {
    {2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {8, 0, 0, 0} };

/* line buffers: colour index 0 = transparent */
/* index i = screen x + margin */
static uint8_t bg_col[4][LB], bg_pri[4][LB];
static uint8_t obj_col[LB], obj_pri[LB], obj_math[LB];
static uint8_t win_mask[6][LB];           /* BG1-4, OBJ, colour window */
static int M, W;                           /* margin and width of this line */
static uint8_t win_used[6];

/* --------------------------------------------------------------- windows */
static void build_windows(void)
{
    uint8_t l1 = R(0x26), r1 = R(0x27), l2 = R(0x28), r2 = R(0x29);
    for (int layer = 0; layer < 6; layer++) {
        uint8_t sel = (layer < 2) ? R(0x23) >> (layer * 4) : (layer < 4) ? R(0x24) >> ((layer - 2) * 4) : R(0x25) >> ((layer - 4) * 4);
        sel &= 0x0F;
        int w1en = sel & 2, w1inv = sel & 1, w2en = sel & 8, w2inv = sel & 4;
        win_used[layer] = (w1en || w2en) ? 1 : 0;
        if (!win_used[layer]) continue;
        uint8_t logic = (layer < 4) ? (R(0x2A) >> (layer * 2)) & 3 : (R(0x2B) >> ((layer - 4) * 2)) & 3;
        for (int i = 0; i < W; i++) {
            int x = i - M;
            if (x < 0) x = 0;              /* beyond the original edges: extend the edge */
            if (x > 255) x = 255;
            int in1 = x >= l1 && x <= r1, in2 = x >= l2 && x <= r2;
            if (w1inv) in1 = !in1;
            if (w2inv) in2 = !in2;
            int v;
            if (w1en && !w2en) v = in1;
            else if (w2en && !w1en) v = in2;
            else switch (logic) {
                case 0: v = in1 | in2; break;
                case 1: v = in1 & in2; break;
                case 2: v = in1 ^ in2; break;
                default: v = !(in1 ^ in2); break;
            }
            win_mask[layer][i] = (uint8_t)v;
        }
    }
}

/* ----------------------------------------------------------- backgrounds */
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

    int x = 0;                               /* index into the line buffer */
    while (x < W) {
        int px = (x - M + hofs) & 0x3FF;
        int tx = (px / tsize) & (mapw - 1);
        uint16_t addr = map_base;
        if (tx >= 32) addr += 0x400;
        if (ty >= 32) addr += (mapw == 64) ? 0x800 : 0x400;
        addr += (uint16_t)((ty & 31) * 32 + (tx & 31));
        uint16_t entry = g_ppu.vram[addr & 0x7FFF];
        int fx_start = px % tsize;              /* first tile column on screen */
        int run = tsize - fx_start;
        if (run > W - x) run = W - x;
        /* widescreen overworld: tiles wholly outside the original screen
         * come from the game's map data, not from VRAM */
        if (M && g_wide_overworld && bg < 2 && tsize == 8 && (x + run <= M || x >= M + 256))
            entry = wide_map_entry(bg, (px >> 3) & 127, (py >> 3) & 127);
        int tile = entry & 0x3FF, pal = (entry >> 10) & 7;
        int hflip = entry & 0x4000, vflip = entry & 0x8000;
        uint8_t prio = (uint8_t)((entry >> 13) & 1);
        int fy = vflip ? tsize - 1 - fy0 : fy0;

        for (int half = 0; half < (big ? 2 : 1); half++) {
            int lo = half * 8;                   /* screen columns lo..lo+7 of this tile */
            if (lo + 8 <= fx_start || lo >= fx_start + run) continue;
            int sub = tile;
            if (big) sub = tile + (hflip ? 1 - half : half) + ((fy >= 8) ? 16 : 0);
            uint16_t taddr = (uint16_t)(chr_base + (sub & 0x3FF) * words + (fy & 7));
            uint16_t w0 = g_ppu.vram[taddr & 0x7FFF];
            uint16_t w1 = bpp >= 4 ? g_ppu.vram[(taddr + 8) & 0x7FFF] : 0;
            uint16_t w2 = bpp == 8 ? g_ppu.vram[(taddr + 16) & 0x7FFF] : 0;
            uint16_t w3 = bpp == 8 ? g_ppu.vram[(taddr + 24) & 0x7FFF] : 0;
            for (int k = 0; k < 8; k++) {
                int fx = lo + k;
                if (fx < fx_start || fx >= fx_start + run) continue;
                int xi = x + (fx - fx_start);
                int bit = hflip ? k : 7 - k;    /* hflip reads the row backwards */
                int c = ((w0 >> bit) & 1) | (((w0 >> (bit + 8)) & 1) << 1);
                if (bpp >= 4) c |= (((w1 >> bit) & 1) << 2) | (((w1 >> (bit + 8)) & 1) << 3);
                if (bpp == 8) c |= (((w2 >> bit) & 1) << 4) | (((w2 >> (bit + 8)) & 1) << 5)
                                | (((w3 >> bit) & 1) << 6) | (((w3 >> (bit + 8)) & 1) << 7);
                if (!c) { col[xi] = 0; continue; }
                col[xi] = (uint8_t)((bpp == 8) ? c : palbase + pal * palsize + c);
                pri[xi] = prio;
            }
        }
        x += run;
    }
    if (M && !(g_wide_bg_mask & (1 << bg))) {       /* keep this layer inside the original 256 */
        memset(col, 0, (size_t)M);
        memset(col + M + 256, 0, (size_t)M);
    }
}

/* ---------------------------------------------------------------- sprites */
static void render_sprites(int y)
{
    static const uint8_t sizes[8][2][2] = {
        {{8,8},{16,16}}, {{8,8},{32,32}}, {{8,8},{64,64}}, {{16,16},{32,32}},
        {{16,16},{64,64}}, {{32,32},{64,64}}, {{16,32},{32,64}}, {{16,32},{32,32}} };
    memset(obj_col, 0, sizeof obj_col);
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
                obj_pri[x] = (uint8_t)prio;
                obj_math[x] = pal >= 4;
            }
        }
    }
}

/* ------------------------------------------------------------ priorities */
static uint8_t rank_bg[4][2], rank_obj[4];

static void build_ranks(int mode, int bg3hi)
{
    memset(rank_bg, 0, sizeof rank_bg);
    if (mode == 0) {   /* back to front: BG4L BG3L S0 BG4H BG3H S1 BG2L BG1L S2 BG2H BG1H S3 */
        rank_bg[3][0] = 1; rank_bg[2][0] = 2; rank_obj[0] = 3; rank_bg[3][1] = 4; rank_bg[2][1] = 5; rank_obj[1] = 6;
        rank_bg[1][0] = 7; rank_bg[0][0] = 8; rank_obj[2] = 9; rank_bg[1][1] = 10; rank_bg[0][1] = 11; rank_obj[3] = 12;
    } else if (mode == 1) {   /* BG3L S0 BG3H BG2L BG1L S1 BG2H BG1H S2 S3 (BG3H on top if bit set) */
        rank_bg[2][0] = 1; rank_obj[0] = 2; rank_bg[2][1] = bg3hi ? 13 : 3;
        rank_bg[1][0] = 4; rank_bg[0][0] = 5; rank_obj[1] = 6; rank_bg[1][1] = 7; rank_bg[0][1] = 8;
        rank_obj[2] = 9; rank_obj[3] = 12;
    } else {                  /* BG2L S0 BG1L S1 BG2H S2 BG1H S3 */
        rank_bg[1][0] = 1; rank_obj[0] = 2; rank_bg[0][0] = 3; rank_obj[1] = 4; rank_bg[1][1] = 5;
        rank_obj[2] = 6; rank_bg[0][1] = 7; rank_obj[3] = 8;
    }
}

/* front pixel: returns layer 0-3 BG, 4 OBJ, 5 backdrop */
static inline int front(int x, uint8_t enable, uint8_t wmask_enable, int nbg, uint16_t *color, int *math_ok)
{
    int best = 5, best_rank = 0;
    for (int bg = 0; bg < nbg; bg++) {
        if (!(enable & (1 << bg)) || !bg_col[bg][x]) continue;
        if ((wmask_enable & (1 << bg)) && win_used[bg] && win_mask[bg][x]) continue;
        int rk = rank_bg[bg][bg_pri[bg][x]];
        if (rk > best_rank) { best_rank = rk; best = bg; }
    }
    if ((enable & 0x10) && obj_col[x] && !((wmask_enable & 0x10) && win_used[4] && win_mask[4][x])) {
        int rk = rank_obj[obj_pri[x]];
        if (rk > best_rank) { best_rank = rk; best = 4; }
    }
    if (best == 5) { *color = g_ppu.cgram[0]; *math_ok = 1; }
    else if (best == 4) { *color = g_ppu.cgram[obj_col[x]]; *math_ok = obj_math[x]; }
    else { *color = g_ppu.cgram[bg_col[best][x]]; *math_ok = 1; }
    return best;
}

static uint8_t lut5[16][32];          /* brightness scaling of a 5-bit channel */
static int lut_ready;

void ppu_render_line(int y)
{
    if (y < 1 || y > 224) return;
    if (y == 1) wide_frame_start();
    if (!lut_ready) {
        for (int b = 0; b < 16; b++) for (int v = 0; v < 32; v++) lut5[b][v] = (uint8_t)(v * b / 15);
        lut_ready = 1;
    }
    M = g_wide_margin;
    if (M < 0) M = 0;
    if (M > PPU_WIDE_MARGIN_MAX) M = PPU_WIDE_MARGIN_MAX;
    W = 256 + 2 * M;
    uint16_t *out = M ? &g_frame_wide[(y - 1) * W] : &g_frame[(y - 1) * 256];
    uint8_t inidisp = R(0x00);
    if (inidisp & 0x80) {
        memset(out, 0, (size_t)W * 2);
        if (M) memset(&g_frame[(y - 1) * 256], 0, 256 * 2);
        return;
    }
    const uint8_t *lut = lut5[inidisp & 0x0F];
    int mode = R(0x05) & 7;
    uint8_t tm = R(0x2C), ts = R(0x2D), cgwsel = R(0x30), cgadsub = R(0x31);
    int use_sub = (cgwsel & 2) && (cgadsub & 0x3F);
    uint8_t layers = (uint8_t)(tm | (use_sub ? ts : 0));

    build_ranks(mode, R(0x05) & 8);
    build_windows();
    int nbg = 0;
    for (int bg = 0; bg < 4; bg++) {
        int bpp = bpp_for_mode[mode][bg];
        if (!bpp) break;
        nbg = bg + 1;
        if (layers & (1 << bg)) render_bg_line(bg, bpp, mode, y);
        else memset(bg_col[bg], 0, (size_t)W);
    }
    if (layers & 0x10) render_sprites(y);
    else memset(obj_col, 0, sizeof obj_col);
    if (M && !(g_wide_bg_mask & 0x10)) {              /* sprites too stay inside 256 */
        memset(obj_col, 0, (size_t)M);
        memset(obj_col + M + 256, 0, (size_t)M);
    }

    uint16_t fixed = (uint16_t)(g_ppu.coldata[0] | g_ppu.coldata[1] << 5 | g_ppu.coldata[2] << 10);
    uint8_t tmw = R(0x2E), tsw = R(0x2F);
    int clip_mode = (cgwsel >> 6) & 3, prevent_mode = (cgwsel >> 4) & 3;

    for (int x = 0; x < W; x++) {
        uint16_t c; int math_ok;
        int layer = front(x, tm, tmw, nbg, &c, &math_ok);
        int in_cwin = win_used[5] ? win_mask[5][x] : 0;
        int clip = clip_mode == 3 || (clip_mode == 1 && !in_cwin) || (clip_mode == 2 && in_cwin);
        int prevent = prevent_mode == 3 || (prevent_mode == 1 && !in_cwin) || (prevent_mode == 2 && in_cwin);
        if (clip) c = 0;
        int layer_bit = layer == 5 ? 0x20 : layer == 4 ? 0x10 : (1 << layer);
        if ((cgadsub & layer_bit) && math_ok && !prevent) {
            uint16_t s;
            int half = (cgadsub & 0x40) != 0;
            if (cgwsel & 2) {
                uint16_t sc; int unused;
                int sl = front(x, ts, tsw, nbg, &sc, &unused);
                if (sl == 5) { s = fixed; half = 0; } else s = sc;
            } else {
                s = fixed;
            }
            if (clip) half = 0;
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
        int r5 = lut[c & 31], g5 = lut[(c >> 5) & 31], b5 = lut[(c >> 10) & 31];
        out[x] = (uint16_t)(r5 << 11 | (g5 << 1 | g5 >> 4) << 5 | b5);
    }
    if (M) memcpy(&g_frame[(y - 1) * 256], out + M, 256 * 2);
}
