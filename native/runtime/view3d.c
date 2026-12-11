/* 3D view (milestone M4): a tilted 2.5D picture of the same game.
 *
 * Nothing about the game changes. Each frame the normal picture is drawn
 * as always (the GamePad option, fades, menus, battles and story scenes use
 * it); while the player walks around the overworld a second picture is
 * made from the same frame:
 *
 *  - The ground: the map itself (BG1 and BG2, the layer over the player),
 *    from the game's own world map in ROM and tile arrangements in WRAM,
 *    laid out as a plane and seen through a camera: tilted overhead, third
 *    person (behind, looking north) or first person (facing Ness's way).
 *  - The characters: every sprite the game draws through
 *    RENDER_SPRITE_TO_OAM belongs to an entity drawn at a screen position;
 *    the hook in that routine notes it. Each entity becomes a billboard
 *    standing at that spot, made of the finished 2D pixels where its sprite
 *    is (so a tree top or roof that hides part of Ness in 2D hides the same
 *    part here).
 *  - Windows and anything else (text, menus, unanchored sprites) stay where
 *    they are, on top.
 *
 * Indoors, only the room the camera is in is shown: the darkness between
 * rooms (wholly blank tiles) bounds a flood fill from the camera's tile.
 * Screens using window or colour-maths effects (the battle swirl, fades to
 * colour) are shown in 2D for those frames.
 */
#include "snes_hw.h"
#include "cpu65.h"
#include "remote.h"

#include <string.h>
#include <stdio.h>
#ifndef __WIIU__
#define V3_DEBUG(...) fprintf(stderr, __VA_ARGS__)       /* tests only (EB_TURNTEST) */
#else
#define V3_DEBUG(...) ((void)0)
#endif

int g_v3_mode;                 /* 0 off, 1 tilted overhead, 2 third person, 3 first person */
int g_v3_smooth = 1;           /* smooth the distant ground */
int g_v3_turn_test, g_v3_turned;            /* tests: turned pictures even facing north (they must match the game's) */
int g_v3_shadows = 1;          /* shadows under characters */
float g_v3_yaw;                /* camera heading, radians, 0 = north (third and first person) */
int g_v3_face = -1;
uint64_t (*g_v3_clock)(void);
uint64_t g_v3_ticks;
uint64_t g_ppu_ticks;
float g_v3_pitch;              /* first person: looking up (-) or down (+), radians, added to the camera's */
int g_v3_capture;              /* this frame records layers and sprite owners */
int g_v3_scripted;             /* the game moves its camera itself (a story scene): nobody walks by the stick */
int g_v3_pick_heading;         /* the frontend: choose a heading afresh (the map is back after a while away) */
int g_v3_heading_picked;       /* a heading was chosen (g_v3_yaw): the frontend takes it */
float g_v3_cam_back;           /* third person: the camera's distance behind Ness this frame */
int g_v3_math;                 /* this frame used windows or colour maths */
int g_v3_math_why;             /* tests: why (1 maths, 2 colour window, 4 layer windows) */
uint32_t g_v3_math_regs;
int g_v3_ready;                /* g_v3_frame holds this frame's 3D picture */
int g_v3_leader_x, g_v3_leader_y, g_v3_have_leader;   /* last camera target (world), for the frontend */
uint8_t g_v3_layer[PPU_WIDE_MAX * 224];
uint8_t g_v3_owner[PPU_WIDE_MAX * 224];
uint8_t g_v3_objc[PPU_WIDE_MAX * 224];
uint16_t g_v3_frame[PPU_WIDE_MAX * 224];
uint8_t g_v3_rowtop[224];      /* a row has text, windows (BG3) or a sprite in front */
/* colour effects on the 2D picture (the battle swirl, flashes) carried over
 * to the 3D view: per pixel a colour to blend over it (RGBA, 0: none) */
uint32_t g_v3_fx[PPU_WIDE_MAX * 224];
uint8_t g_v3_fxrow[224];


/* small maths of our own: the engine may only use library functions every
 * launcher has, and those do not include sinf/cosf/floorf/sqrtf */
static inline int ifloor(float v) { int i = (int)v; return (v < (float)i) ? i - 1 : i; }
static inline int iceil(float v) { int i = (int)v; return (v > (float)i) ? i + 1 : i; }
static float v3_sin(float x)
{
    const float PI = 3.14159265f;
    while (x > PI) x -= 2 * PI;
    while (x < -PI) x += 2 * PI;
    /* fold to [-pi/2, pi/2], then the Taylor series (good to ~1e-5) */
    if (x > PI / 2) x = PI - x;
    else if (x < -PI / 2) x = -PI - x;
    float x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}
static float v3_cos(float x) { return v3_sin(x + 1.57079633f); }

static inline uint16_t wram16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

/* ------------------------------------------------------------ anchors */
#define OAM1 0x0500
#define OAM2 0x0800
#define SPRITE_BASE_X 0x009B
#define SPRITE_BASE_Y 0x009D
typedef struct { int16_t bx, by; uint8_t x, tile; uint32_t frame; } anchor_t;
static anchor_t anc[2][128];

/* From the widescreen hook in RENDER_SPRITE_TO_OAM: cpu.X is the OAM
 * buffer entry being written (direct page is $0000), its X and tile are
 * already stored. */
void view3d_note_oam(void)
{
    uint16_t at = cpu.X;
    int buf = at >= OAM1 && at < OAM1 + 0x200 ? 0 : at >= OAM2 && at < OAM2 + 0x200 ? 1 : -1;
    if (buf < 0) return;
    anchor_t *a = &anc[buf][(at - (buf ? OAM2 : OAM1)) >> 2];
    a->bx = (int16_t)wram16(SPRITE_BASE_X);
    a->by = (int16_t)wram16(SPRITE_BASE_Y);
    a->x = g_wram[at];
    a->tile = g_wram[at + 2];
    a->frame = g_hw.frame;
}

#define GS_CAMERA_MODE (0x97F5 + 176)          /* GAME_STATE::camera_mode */
void view3d_frame_start(void)
{
    /* only on the map with a save loaded: not in the title screen's demo.
     * Story scenes stay 3D too. The game's camera modes are 0 (it follows
     * Ness), 1 (it moves by itself), 2 (it follows someone else, as when an
     * officer leads you through the police station: FOCUS_CAMERA_ON_NPC_ID,
     * which also puts the party where that person is) and 3 (the short pause
     * as an enemy encounter begins). In each, GAME_STATE's leader position is
     * where the game's camera looks, and the 3D view looks there too. */
    int slot = g_wram[0xB4A1];                       /* CURRENT_SAVE_SLOT: 0 in the title demo */
    int cam = wram16(GS_CAMERA_MODE);
    g_v3_capture = g_v3_mode && g_wide_overworld && cam <= 3 && slot >= 1 && slot <= 3;
    g_v3_scripted = cam == 1 || cam == 2;
    g_v3_math = 0; g_v3_math_why = 0;
}

/* -------------------------------------------------------------- ground */
extern const uint16_t *ppu_conv(int bright);
uint16_t wide_map_entry(int bg, int tx, int ty);

/* ------------------------------------------------- the whole world map
 * The game keeps only the map blocks around the camera in WRAM. Further
 * away the 3D view reads the world map from the ROM the same way
 * LOAD_MAP_BLOCK does (blocks are 4x4 tiles; the map is 256 x 320 blocks).
 * Only blocks drawn with the tile set now in VRAM can be shown
 * (GLOBAL_MAP_TILESETPALETTE_DATA, per sector of 8 x 4 blocks). */
#define ROM_TILESET_DATA 0xD7A800
#define ROM_BLOCK_HI_A   0xD75000
#define ROM_BLOCK_HI_B   0xD78000
#define ROM_BLOCK_CHUNKS 0xC42F64           /* 8 pointers to the low bytes */
#define WR_TILE_COMBO    0x436E             /* LOADED_MAP_TILE_COMBO */
#define ARRANGEMENTS_W   0x18000            /* $7F:8000 */
static inline uint8_t rom8(uint32_t a) { return g_rom[a & 0x3FFFFF]; }

static int rom_block(int bx, int by)          /* block number, or -1: nothing to show */
{
    if (bx < 0 || by < 0 || bx >= 256 || by >= 320) return -1;
    if ((rom8(ROM_TILESET_DATA + (uint32_t)((by & ~3) * 8 + (bx >> 3))) >> 3) != wram16(WR_TILE_COMBO)) return -1;
    uint32_t y = (uint32_t)((by >> 3) << 8 | bx);
    uint32_t hi_at = ((by & 4) ? ROM_BLOCK_HI_B : ROM_BLOCK_HI_A) + y;
    int hi = ((rom8(hi_at) | rom8(hi_at + 1) << 8) >> ((by & 3) * 2)) & 3;
    uint32_t cp = ROM_BLOCK_CHUNKS + (uint32_t)(by & 7) * 4;
    uint32_t chunk = (uint32_t)(rom8(cp) | rom8(cp + 1) << 8 | rom8(cp + 2) << 16);
    return hi << 8 | rom8(chunk + y);
}

/* tile map entry of BG1 (bg 0) or BG2 (bg 1) at world tile (tx, ty) */
static uint16_t world_entry(int bg, int tx, int ty, int *ok)
{
    int b = rom_block(tx >> 2, ty >> 2);
    if (b < 0) { *ok = 0; return 0; }
    *ok = 1;
    uint32_t idx = (uint32_t)b * 16 + (uint32_t)((ty & 3) * 4 + (tx & 3));
    uint16_t e = wram16(ARRANGEMENTS_W + ((idx * 2) & 0x7FFF));
    if (bg == 0) return e;
    if (g_wram[0xB4EF]) return 0;               /* PHOTO_MAP_MODE */
    return (uint16_t)(((e & 0x3FF) < 384) ? (e | 0x2000) : 0);
}

/* Collision byte of world tile (tx, ty), as LOAD_COLLISION_ROW builds it:
 * each map block's 16 tile bytes (4x4) from the tile set's collision
 * arrangements; -1 where the map cannot be shown. */
#define ROM_COLLISION_ARR 0xD80000
#define TILE_COLLISION_W  0x1F800            /* $7F:F800, per block number */
static int world_collision(int tx, int ty)
{
    int b = rom_block(tx >> 2, ty >> 2);
    if (b < 0) return -1;
    uint16_t off = wram16(TILE_COLLISION_W + (uint32_t)b * 2);
    return rom8(ROM_COLLISION_ARR + off + (uint32_t)((ty & 3) * 4 + (tx & 3)));
}

/* For tests: how many tiles around the camera the ROM lookup gets the same
 * as the game's own cache. */
/* BG1's scroll is the camera's world position, but only its low 10 bits
 * reach the PPU: the full position is in BG1_X_POS / BG1_Y_POS. */
static int world_scroll(int reg, uint32_t full_at)
{
    int full = (int16_t)wram16(full_at), w = (full & ~0x3FF) | (reg & 0x3FF);
    if (w - full > 512) w -= 1024;
    if (w - full < -512) w += 1024;
    return w;
}
#define BG1_X_POS 0x0031
#define BG1_Y_POS 0x0033

int view3d_check_world(int *total)
{
    int left = world_scroll(g_ppu.hofs[0], BG1_X_POS) >> 3, top = world_scroll(g_ppu.vofs[0], BG1_Y_POS) >> 3, same = 0, n = 0, ok;
    for (int ty = top; ty < top + 28; ty++)
        for (int tx = left; tx < left + 32; tx++, n++)
            same += world_entry(0, tx, ty, &ok) == wide_map_entry(0, tx, ty) && ok;
    *total = n;
    return same;
}

static uint16_t chr1, chr2;
static int bg2_on;

/* Decoded map tiles: the CGRAM index of each of the 64 pixels of a map
 * tile with BG1 and BG2 already put in mode 1 order (0 = nothing drawn).
 * Kept from frame to frame, keyed by the two tile map entries, and decoded
 * again only when the tile graphics under them change. */
typedef struct { uint32_t key; uint16_t chr1, chr2, gen1, gen2; uint8_t used, pix[64]; } dtile_t;
#define DT_SIZE 4096
static dtile_t dt[DT_SIZE];

static void decode_bg(int bg, uint16_t e, uint8_t *idx, uint8_t *pri)
{
    uint16_t base = (uint16_t)((bg ? chr2 : chr1) + (e & 0x3FF) * 16);
    uint8_t pal = (uint8_t)(((e >> 10) & 7) * 16), p = (uint8_t)((e >> 13) & 1);
    for (int r = 0; r < 8; r++) {
        int sr = (e & 0x8000) ? 7 - r : r;
        uint16_t w0 = g_ppu.vram[(base + sr) & 0x7FFF], w1 = g_ppu.vram[(base + sr + 8) & 0x7FFF];
        for (int k = 0; k < 8; k++) {
            int b = (e & 0x4000) ? k : 7 - k;
            int c = ((w0 >> b) & 1) | (((w0 >> (b + 8)) & 1) << 1) | (((w1 >> b) & 1) << 2) | (((w1 >> (b + 8)) & 1) << 3);
            idx[r * 8 + k] = c ? (uint8_t)(pal + c) : 0;
            pri[r * 8 + k] = p;
        }
    }
}

static const uint8_t *decoded(uint16_t e1, uint16_t e2)
{
    uint32_t key = (uint32_t)e1 << 16 | e2;
    uint16_t g1 = g_vram_gen[((chr1 + (e1 & 0x3FF) * 16) & 0x7FFF) >> 4];
    uint16_t g2 = g_vram_gen[((chr2 + (e2 & 0x3FF) * 16) & 0x7FFF) >> 4];
    uint32_t h = (key * 2654435761u) >> 20;          /* 12 bits */
    for (int probe = 0; probe < 8; probe++, h = (h + 1) & (DT_SIZE - 1)) {
        dtile_t *d = &dt[h];
        if (d->used && d->key != key) continue;
        if (!d->used || d->chr1 != chr1 || d->chr2 != chr2 || d->gen1 != g1 || d->gen2 != g2) {
            uint8_t i1[64], p1[64], i2[64], p2[64];
            decode_bg(0, e1, i1, p1);
            if (bg2_on) decode_bg(1, e2, i2, p2);
            else { memset(i2, 0, sizeof i2); memset(p2, 0, sizeof p2); }
            for (int k = 0; k < 64; k++) {
                int c;
                if (i1[k] && p1[k]) c = i1[k];
                else if (i2[k] && p2[k]) c = i2[k];
                else if (i1[k]) c = i1[k];
                else c = i2[k];
                d->pix[k] = (uint8_t)c;
            }
            d->key = key; d->chr1 = chr1; d->chr2 = chr2; d->gen1 = g1; d->gen2 = g2; d->used = 1;
        }
        return d->pix;
    }
    /* table crowded here: reuse the first slot */
    h = (key * 2654435761u) >> 20;
    dt[h].used = 0;
    return decoded(e1, e2);
}

/* The map tiles around the camera, looked up once per frame when first
 * needed: a window of TW x TW tiles (512 pixels each way from the camera). */
#define TW 128
static const uint8_t *tptr[TW * TW];
static uint32_t tstamp[TW * TW];
static int tw_x0, tw_y0;                  /* world tile at the window's corner */
static uint32_t tframe;
/* What the map says at a tile (its tile map entries, its wall) does not
 * change from frame to frame, only when the game loads another tile set:
 * kept between frames, slot by world tile (wrapping), and looked up again
 * when the map's "epoch" changes (another tile set, BG2 on or off, the
 * tile graphics moved) or every 64 frames anyway. The tile's pixels are
 * still checked every frame (animated tiles). */
static uint32_t tkey[TW * TW], tepoch[TW * TW];
static uint16_t te1[TW * TW], te2[TW * TW];
static uint8_t tok[TW * TW];
static uint32_t w_epoch;
static uint32_t w_map = 0x40000000u;        /* changes only with the map (tile set, BG2): the GPU path's walls */

static inline int slot(int tx, int ty) { return (ty & (TW - 1)) * TW + (tx & (TW - 1)); }
static inline uint32_t tile_key(int tx, int ty) { return (uint32_t)(tx & 0xFFFF) << 16 | (uint32_t)(ty & 0xFFFF); }

static const uint8_t *tile_slow(int tx, int ty, int n);
static inline const uint8_t *tile_pixels(int tx, int ty)
{
    int i = tx - tw_x0, j = ty - tw_y0;
    if ((unsigned)i >= TW || (unsigned)j >= TW) return NULL;
    int n = slot(tx, ty);
    return tstamp[n] == tframe ? tptr[n] : tile_slow(tx, ty, n);
}
static const uint8_t *tile_slow(int tx, int ty, int n)
{
    {
        uint32_t key = tile_key(tx, ty);
        if (tkey[n] != key || tepoch[n] != w_epoch) {
            int ok1, ok2 = 1;
            uint16_t e1 = world_entry(0, tx, ty, &ok1), e2 = bg2_on ? world_entry(1, tx, ty, &ok2) : 0;
            tkey[n] = key; tepoch[n] = w_epoch;
            te1[n] = e1; te2[n] = e2; tok[n] = (uint8_t)ok1;
        }
        tptr[n] = tok[n] ? decoded(te1[n], te2[n]) : NULL;
        tstamp[n] = tframe;
    }
    return tptr[n];
}

static int tile_blank(const uint8_t *p)
{
    if (!p) return 1;
    for (int k = 0; k < 64; k++) if (p[k] && (g_ppu.cgram[p[k]] & 0x7FFF)) return 0;
    return 1;
}

/* ------------------------------------------------------------- walls */
/* First and third person stand the map's solid places up. The game's collision map
 * says where nothing can walk (buildings, trees, cliffs, room walls); each
 * run of solid tiles going north becomes a box over exactly that ground,
 * as tall as the art drawn there (the solid tiles plus the walk-behind
 * tiles above them, like a tree's crown), and its faces show that art
 * standing up: what the original draws above a building's front line is
 * the building seen from the front. So the walls are where the game's
 * walls are, and Ness walks right up to them. */
#define WALL_MAX 96                              /* tallest wall, in pixels */
static uint8_t wh[TW * TW];                      /* height in pixels, 0 = walkable */
static int16_t wbot[TW * TW];                    /* bottom (south) tile row of the run */
static uint8_t wrun[TW * TW];                    /* solid tiles in the run (its depth on the ground) */
static uint8_t wcrown[TW * TW];                  /* walk-behind tiles above the run (a tree's crown) */
static uint32_t wstamp[TW * TW];
static uint8_t wfig[TW * TW];                    /* 1: a figure painted into the map (see figure_tile) */
static int w_indoors;
static int inroom_tile(int tx, int ty);
static int person_in_room(float wx, float wy);

/* Rivers and lakes: the game marks water you can't cross as plain solid
 * ground (no water bit), so collision alone can't tell a river from a
 * cliff. Its tiles give it away: one plain tile of a single colour (a
 * glint or two at most) repeated over a wide stretch of solid ground. Once
 * per map epoch, outdoors, the solid tiles around the camera are counted by
 * tile; a tile found 48 times or more whose picture is near enough one
 * colour is taken as water, and solid tiles drawn with it lie flat. So are
 * the river's other tiles: mostly that colour, or mostly the water's other
 * shades (the bluish colours in the same colour group: lighter water,
 * ripples, glints). What is found stays found while the map does: a look
 * taken while the picture fades (a battle starting, a door) sees grey and
 * finds nothing, and must not stand the river up again. */
#define LQ_R 64                                     /* how far the scan looks, in tiles each way */
static uint8_t liquid[1024];
static uint8_t lq_col[256];                         /* the water's own colours (palette entries), this map */
static int liquid_any;
static uint32_t liquid_sig;
static uint32_t liquid_epoch = 0xFFFFFFFFu;
static uint32_t liquid_map = 0xFFFFFFFFu;
static const uint8_t *decoded(uint16_t e1, uint16_t e2);
static int world_collision(int tx, int ty);
void (*g_v3_note)(const char *line);       /* the frontend's log (set by it), for what the 3D view decides */
static int bluish(uint16_t c)                       /* water is blue or purple: more blue than green, not much redder than blue */
{
    int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return b > g + 2 && r <= b + 3;
}
static void liquid_scan(int cx, int cy)
{
    static uint16_t count[1024], sample[1024];
    memset(count, 0, sizeof count);
    if (liquid_map != w_map) {                      /* another map: what was found there is forgotten */
        memset(liquid, 0, sizeof liquid);
        memset(lq_col, 0, sizeof lq_col);
        liquid_any = 0;
        liquid_map = w_map;
    }
    for (int ty = cy - LQ_R; ty < cy + LQ_R; ty++)
        for (int tx = cx - LQ_R; tx < cx + LQ_R; tx++) {
            int c = world_collision(tx, ty), ok;
            if (c < 0 || !(c & 0x80) || (c & 0x08)) continue;
            uint16_t e = world_entry(0, tx, ty, &ok);
            if (!ok) continue;
            int t = e & 0x3FF;
            if (count[t] < 0xFFFF) count[t]++;
            sample[t] = e;
        }
    uint8_t *wcol = lq_col;                        /* the water's colours */
    char why[200];                                 /* the log: the commonest solid tiles, and what they look like */
    int wk = 0, wn = 0;
    why[0] = 0;
    for (int t = 0; t < 1024; t++) {
        if (count[t] < 48) continue;
        const uint8_t *px = decoded(sample[t], 0);
        int best = 0, bc = 0;
        for (int k = 0; k < 64; k++) {
            int n = 0;
            for (int j = 0; j < 64; j++) n += px[j] == px[k];
            if (n > best) { best = n; bc = px[k]; }
            if (best >= 56) break;
        }
        /* water is blue or purple: more blue than green, and not much
         * redder than blue (a plain beige or grey wall is not water) */
        uint16_t c = g_ppu.cgram[bc & 0xFF];
        int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        if (best >= 56 && bluish(c)) { liquid[t] = 1; liquid_any = 1; wcol[bc] = 1; }
        if (wn < 8 && wk < (int)sizeof why - 40) {
            wk += snprintf(why + wk, sizeof why - (size_t)wk, " %03X:%dx,%d/64,%d.%d.%d", t, count[t], best, r, g, b);
            wn++;
        }
    }
    /* its edges and its other tiles: solid tiles at least half in the
     * water's own colours (its colour, and the copies of it a shimmering
     * river cycles through), or mostly in its shades with some of its
     * colour too: the bluish colours of the same group close to a water
     * colour, or to such a shade (lighter water, ripples along a bank,
     * glints). A roof or a white wall has none of the water's own colour */
    char near[160];
    int nk = 0, nn = 0;
    near[0] = 0;
    if (liquid_any) {
        uint8_t core[256], ext[256], prev[256];
        memcpy(core, wcol, sizeof core);
        for (int c = 0; c < 256; c++)
            if (wcol[c])
                for (int k = 1; k < 16; k++) {             /* (colour 0 of a group: see-through) */
                    int i = (c & 0xF0) | k;
                    if ((g_ppu.cgram[i] & 0x7FFF) == (g_ppu.cgram[c] & 0x7FFF)) core[i] = 1;
                }
        memcpy(ext, core, sizeof ext);
        for (int round = 0; round < 2; round++) {
            memcpy(prev, ext, sizeof prev);
            for (int c = 0; c < 256; c++)
                if (prev[c])
                    for (int k = 1; k < 16; k++) {
                        int i = (c & 0xF0) | k;
                        uint16_t a = g_ppu.cgram[i], w = g_ppu.cgram[c];
                        int dr = (a & 31) - (w & 31), dg = ((a >> 5) & 31) - ((w >> 5) & 31), db = ((a >> 10) & 31) - ((w >> 10) & 31);
                        int d = (dr < 0 ? -dr : dr) + (dg < 0 ? -dg : dg) + (db < 0 ? -db : db);
                        if (bluish(a) && d <= 16) ext[i] = 1;
                    }
        }
        for (int t = 0; t < 1024; t++) {
            if (liquid[t] || !count[t]) continue;
            const uint8_t *px = decoded(sample[t], 0);
            int n = 0, m = 0;
            for (int k = 0; k < 64; k++) { n += core[px[k]]; m += ext[px[k]]; }
            if (n >= 32 || (m >= 40 && n >= 8)) liquid[t] = 1;
            else if (m >= 24 && count[t] >= 3 && nn < 8 && nk < (int)sizeof near - 20) {   /* (the log: what nearly was) */
                nk += snprintf(near + nk, sizeof near - (size_t)nk, " %03X:%d/%d", t, n, m);
                nn++;
            }
        }
    }
    uint32_t sig = 2166136261u;
    for (int t = 0; t < 1024; t++) if (liquid[t]) sig = (sig ^ (uint32_t)t) * 16777619u;
    uint32_t was = liquid_sig;
    liquid_sig = liquid_any ? sig : 0;
    static uint32_t noted_map;                     /* (the log: also once on each map) */
    if (g_v3_note && (liquid_sig != was || noted_map != w_map)) {
        noted_map = w_map;
        char line[160];
        int n = 0, k = snprintf(line, sizeof line, "3d: water tiles now at tile %d,%d:", cx, cy);
        for (int t = 0; t < 1024 && k < (int)sizeof line - 6; t++)
            if (liquid[t]) { k += snprintf(line + k, sizeof line - (size_t)k, " %03X", t); n++; }
        if (!n) snprintf(line + k, sizeof line - (size_t)k, " none");
        g_v3_note(line);
        char l2[240];
        snprintf(l2, sizeof l2, "3d: solid tiles seen most (tile:count,one colour/64,r.g.b):%s", why[0] ? why : " none");
        g_v3_note(l2);
        if (near[0]) {
            snprintf(l2, sizeof l2, "3d: nearly water, left standing (tile:water colour/shades of 64):%s", near);
            g_v3_note(l2);
        }
    }
}
static int tile_liquid(int tx, int ty)
{
    if (!liquid_any || w_indoors) return 0;
    int ok;
    uint16_t e = world_entry(0, tx, ty, &ok);
    return ok && liquid[e & 0x3FF];
}

static int bare_floor(int tx, int ty);
static int coll_solid(int tx, int ty)
{
    int c = world_collision(tx, ty);
    if (c < 0 || !(c & 0x80)) return 0;
    if (bare_floor(tx, ty)) return 0;            /* (an invisible fence between painted figures: the ground) */
    if (c & 0x08) return 0;                      /* water (shallow or deep): the ground, not a wall */
    if (tile_liquid(tx, ty)) return 0;           /* a river the game marks solid */
    if (w_indoors && !inroom_tile(tx, ty)) return 0;
    return 1;
}

/* People painted into the map: a few crowds (the blue cultists in Happy
 * Happy Village's hall) are part of the room's art, not characters, and the
 * game marks them solid. Stood up like walls, figures one behind another
 * joined into tall towers. Each stands instead as a flat card at its own
 * feet, FIG_STEP rows of art tall (the next one behind starts that far
 * back), its floor colours see-through, with the floor under it. By tile
 * set: the tiles that draw them, and which colours of a palette row are
 * the floor showing around them. */
#define FIG_STEP 2
#define FIG_H    (FIG_STEP * 8)
#define FIG_FLOOR_SHADE 200                      /* the floor under one: a soft shadow */
static const struct { uint16_t tileset, lo, hi, floor; } painted[] = {
    { 16, 0x001, 0x01C, 0x7000 },                /* the cult's hall: colours 12-14 are the floor */
};
#define WR_TILESET 0x4372                        /* LOADED_MAP_TILESET */
static int fig_set = -1;                         /* the loaded tile set's entry in painted[], -1 none */
static int figure_tile(int tx, int ty)
{
    if (fig_set < 0) return 0;
    int ok;
    uint16_t e = world_entry(0, tx, ty, &ok);
    int t = e & 0x3FF;
    return ok && t >= painted[fig_set].lo && t <= painted[fig_set].hi;
}
/* With painted figures: a solid tile drawn as nothing but the floor (the
 * game fences the crowd in with plain floor tiles) */
static int bare_floor(int tx, int ty)
{
    if (fig_set < 0) return 0;
    const uint8_t *p = tile_pixels(tx, ty);
    if (!p) return 0;
    unsigned m = painted[fig_set].floor;
    for (int k = 0; k < 64; k++) if (!((m >> (p[k] & 15)) & 1)) return 0;
    return 1;
}
/* the open floor nearest a painted figure in its column (the floor's
 * pattern goes by column): its row, or -1. The room's own floor: past the
 * front row of the crowd is the dark outside the room, which is no floor
 * (taken for one, the ground under the front figures showed black) */
static int open_floor(int tx, int y)
{
    if (coll_solid(tx, y) || figure_tile(tx, y)) return 0;
    if (w_indoors && !inroom_tile(tx, y)) return 0;
    return !tile_blank(tile_pixels(tx, y));
}
static int figure_floor(int tx, int ty)
{
    for (int d = 1; d <= 8; d++) if (open_floor(tx, ty + d)) return ty + d;
    for (int d = 1; d <= 8; d++) if (open_floor(tx, ty - d)) return ty - d;
    return -1;
}

static uint32_t wkey[TW * TW];
static uint32_t wcur;                            /* this frame's stamp: outdoors the map's epoch (walls last
                                                  * while the map does), indoors the frame (the room decides) */
static int wall_fill(int tx, int ty, int n)
{
    wkey[n] = tile_key(tx, ty);
    wstamp[n] = wcur;
    wh[n] = 0; wbot[n] = (int16_t)ty; wrun[n] = 0; wfig[n] = 0;
    if (coll_solid(tx, ty) && figure_tile(tx, ty)) {
        /* a painted figure: the run of them in this column, cut every
         * FIG_STEP rows from the front; this tile's figure stands at sb */
        int b = ty;
        while (b - ty < 16 && coll_solid(tx, b + 1) && figure_tile(tx, b + 1)) b++;
        int sb = b - ((b - ty) / FIG_STEP) * FIG_STEP, t = ty;
        while (t > sb - FIG_STEP + 1 && coll_solid(tx, t - 1) && figure_tile(tx, t - 1)) t--;
        wrun[n] = (uint8_t)(sb - t + 1);
        wh[n] = FIG_H; wbot[n] = (int16_t)sb; wcrown[n] = 0; wfig[n] = 1;
        return wh[n];
    }
    if (coll_solid(tx, ty)) {
        int b = ty, t = ty;
        while (b - ty < 16 && coll_solid(tx, b + 1) && !figure_tile(tx, b + 1)) b++;
        while (b - t < 16 && coll_solid(tx, t - 1) && !figure_tile(tx, t - 1)) t--;
        wrun[n] = (uint8_t)(b - t + 1);
        int t_solid = t;
        for (int k = 0; k < 8; k++) {              /* walk-behind art above (a tree's crown) */
            int c = world_collision(tx, t - 1);
            if (c < 0 || (c & 0x80) || !(c & 0x03)) break;
            if (c & 0x08) break;                   /* water hides a wader's legs: it lies flat, never stands up */
            t--;
        }
        int h = (b - t + 1) * 8;
        wcrown[n] = (uint8_t)(t_solid - t);
        /* a single row of art above that the game marks as hiding only the
         * legs of whoever stands there (a shop or hotel counter's top, a
         * low fence): low, so only the solid part stands up and that art
         * lies on top of it. Whoever stands behind shows from the waist
         * up, as in the original; stood up it was taller than them */
        if (wrun[n] <= 2 && wcrown[n] == 1 && (world_collision(tx, t_solid - 1) & 0x03) == 0x01) {
            h = wrun[n] * 8;
            wcrown[n] = 0;
        }
        wh[n] = (uint8_t)(h > WALL_MAX ? WALL_MAX : h);
        wbot[n] = (int16_t)b;
    }
    return wh[n];
}
static inline int wall_at(int tx, int ty, int *bot)
{
    int i = tx - tw_x0, j = ty - tw_y0;
    if ((unsigned)i >= TW || (unsigned)j >= TW) return 0;
    int n = slot(tx, ty);
    int h = (wkey[n] == tile_key(tx, ty) && wstamp[n] == wcur) ? wh[n] : wall_fill(tx, ty, n);
    *bot = wbot[n];
    return h;
}

/* -------------------------------------------------------------- rooms */
/* Indoors: tiles reachable from the camera's tile without crossing a wholly
 * blank tile, within RW x RW tiles around the camera. Worked out again when
 * the camera moves to another tile, or every 16 frames (doors open). */
#define RW 64
static uint8_t room[RW * RW];             /* 1 = part of the room */
static int rw_x0, rw_y0;
/* the tiles whose room membership changed since the walls were last built
 * (indoors only those parts are built again, not every wall every frame) */
static int rd_x0 = 1 << 30, rd_y0, rd_x1, rd_y1;
static void room_dirty(int tx, int ty)
{
    if (rd_x0 == 1 << 30) { rd_x0 = rd_x1 = tx; rd_y0 = rd_y1 = ty; return; }
    if (tx < rd_x0) rd_x0 = tx;
    if (tx > rd_x1) rd_x1 = tx;
    if (ty < rd_y0) rd_y0 = ty;
    if (ty > rd_y1) rd_y1 = ty;
}

static void build_room(int ctx, int cty)
{
    static uint16_t stack[RW * RW];
    static uint8_t tblank[RW * RW];
    static int last_x = -99999, last_y;
    static uint32_t last_frame;
    if (ctx == last_x && cty == last_y && tframe - last_frame < 16) return;
    last_x = ctx; last_y = cty; last_frame = tframe;
    static uint8_t prev[RW * RW];
    static int px0, py0, have_prev;
    memcpy(prev, room, sizeof prev);
    px0 = rw_x0; py0 = rw_y0;
    rw_x0 = ctx - RW / 2; rw_y0 = cty - RW / 2;
    memset(room, 0, sizeof room);
    for (int j = 0; j < RW; j++)
        for (int i = 0; i < RW; i++) tblank[j * RW + i] = (uint8_t)tile_blank(tile_pixels(rw_x0 + i, rw_y0 + j));
    int start = (RW / 2) * RW + RW / 2, sp = 0;
    if (tblank[start]) {                       /* standing on a dark tile: look a little around */
        int found = 0;
        for (int d = 1; d < 4 && !found; d++)
            for (int k = 0; k < 4 && !found; k++) {
                int i = RW / 2 + (k == 0 ? d : k == 1 ? -d : 0), j = RW / 2 + (k == 2 ? d : k == 3 ? -d : 0);
                if (!tblank[j * RW + i]) { start = j * RW + i; found = 1; }
            }
        if (!found) {
            for (int j = 0; j < RW; j++)
                for (int i = 0; i < RW; i++) if (prev[j * RW + i]) room_dirty(px0 + i, py0 + j);
            return;
        }
    }
    room[start] = 1;
    stack[sp++] = (uint16_t)start;
    while (sp) {
        int p = stack[--sp], i = p % RW, j = p / RW;
        static const int di[4] = { 1, -1, 0, 0 }, dj[4] = { 0, 0, 1, -1 };
        for (int k = 0; k < 4; k++) {
            int ni = i + di[k], nj = j + dj[k];
            if (ni < 0 || nj < 0 || ni >= RW || nj >= RW) continue;
            int q = nj * RW + ni;
            if (room[q] || tblank[q]) continue;
            room[q] = 1;
            stack[sp++] = (uint16_t)q;
        }
    }
    /* what changed, in map tiles */
    for (int j = 0; j < RW; j++)
        for (int i = 0; i < RW; i++) {
            int ax = rw_x0 + i, ay = rw_y0 + j, oi = ax - px0, oj = ay - py0;
            int was = have_prev && (unsigned)oi < RW && (unsigned)oj < RW && prev[oj * RW + oi];
            if (was != room[j * RW + i]) room_dirty(ax, ay);
        }
    if (have_prev)
        for (int j = 0; j < RW; j++)
            for (int i = 0; i < RW; i++) {
                if (!prev[j * RW + i]) continue;
                int ax = px0 + i, ay = py0 + j;
                if ((unsigned)(ax - rw_x0) >= RW || (unsigned)(ay - rw_y0) >= RW) room_dirty(ax, ay);   /* left the window */
            }
    have_prev = 1;
}

/* The most common colour of a ground tile: the walkable ground in front of
 * a wall. The same colour in the wall's art is that ground showing between
 * things (grass around a tree's crown), so it is left out of the wall. */
static uint8_t gk[TW * TW];
static uint32_t gkstamp[TW * TW];
static uint32_t gkkey[TW * TW];
static int ground_key(int tx, int ty)
{
    int i = tx - tw_x0, j = ty - tw_y0;
    if ((unsigned)i >= TW || (unsigned)j >= TW) return -1;
    int n = slot(tx, ty);
    uint32_t key = tile_key(tx, ty);
    if (gkstamp[n] != tframe || gkkey[n] != key) {
        gkstamp[n] = tframe; gkkey[n] = key;
        gk[n] = 0;
        const uint8_t *p = tile_pixels(tx, ty);
        if (p) {
            uint8_t cnt[256];
            memset(cnt, 0, sizeof cnt);
            int best = 0;
            for (int k = 0; k < 64; k++) if (++cnt[p[k]] > cnt[best]) best = p[k];
            if (cnt[best] >= 24) gk[n] = (uint8_t)best;      /* a plain ground, not a pattern */
        }
    }
    return gk[n] ? gk[n] : -1;
}

/* a tile's most common colour index (-1: no tile) and how many of its 64
 * pixels have it */
static int dominant(int tx, int ty, int *count)
{
    const uint8_t *p = tile_pixels(tx, ty);
    *count = 0;
    if (!p) return -1;
    uint8_t cnt[256];
    memset(cnt, 0, sizeof cnt);
    int best = 0;
    for (int k = 0; k < 64; k++) if (++cnt[p[k]] > cnt[best]) best = p[k];
    *count = cnt[best];
    return best;
}

/* A wall the camera keeps out of: a building, a cliff, a row of trees, a
 * room's wall (deep on the ground). Small things (a sign, a post, a lone
 * tree, a hedge) are not: the camera passes them, and between it and Ness
 * they are not drawn, as before. */
#define HARD_RUN 4
#define OPAQUE_RUN 3                       /* a wall this deep is drawn solid below its top row */
#define OPAQUE_FEW 12                      /* art with fewer ground-coloured pixels than this is drawn solid */
static inline int wall_hard(int tx, int ty)
{
    int bot, h = wall_at(tx, ty, &bot);
    if (h <= 0) return 0;
    return wrun[slot(tx, ty)] >= HARD_RUN;
}
int view3d_collision_at(int tx, int ty) { return world_collision(tx, ty); }
int view3d_entry_at(int tx, int ty) { int ok; uint16_t e = world_entry(0, tx, ty, &ok); return ok ? e : -1; }   /* for tests: BG1's map entry */
int view3d_wall_at(int tx, int ty, int *bot)       /* for tests, after a 3D frame */
{
    return wall_at(tx, ty, bot);
}
int view3d_wall_kind(int tx, int ty)               /* for tests: 0 none, 1 passed by the camera, 2 kept out of */
{
    int bot;
    return wall_at(tx, ty, &bot) <= 0 ? 0 : wall_hard(tx, ty) ? (wcrown[slot(tx, ty)] ? 3 : 2) : 1;
}

static int inroom_tile(int tx, int ty)
{
    int i = tx - rw_x0, j = ty - rw_y0;
    return (unsigned)i < RW && (unsigned)j < RW && room[j * RW + i];
}

/* ------------------------------------------------------------ cameras */
/* height above the ground, distance behind the target, pitch (radians down
 * from level), focal length (pixels), screen row of the target */
typedef struct { float height, back, pitch, focal, cy; } camera_t;
static const camera_t cams[4] = {
    { 0, 0, 0, 0, 0 },
    { 230.0f, 160.0f, 0.96f, 280.0f, 128.0f },      /* tilted overhead: ~55 degrees */
    { 70.0f, 120.0f, 0.32f, 210.0f, 126.0f },       /* third person: low behind Ness, looking north */
    { 22.0f, 0.0f, 0.06f, 170.0f, 104.0f },         /* first person: Ness's eye height (grown-ups are taller), facing his way */
};

/* ------------------------------------------------ the camera and walls
 * Third person: the camera keeps out of buildings (and cliffs, rows of
 * trees, a room's walls: wall_hard). From Ness's middle back along the view
 * to where the camera wants to be, the first such wall reaching up to near
 * that line stops it, and the camera comes in to just before it, on the
 * same line (Ness stays where he is on the screen, only nearer). Buildings
 * are then never between the camera and Ness, so they are drawn whole
 * right up to the camera (CAM_NEAR) and look solid from every side; small
 * things in between (a sign, a lone tree) are left out, as always. With
 * less room than CAM_MIN the camera stays at CAM_MIN in the wall, and
 * everything between it and Ness is left out (a narrow path in the woods).
 * First person: the eye keeps a little way from a wall in front. Walls are
 * the boxes of wall_at (each run of solid tiles, as tall as its art). */
#define CAM_MID    16.0f                 /* the line starts at Ness's middle */
#define CAM_ROOM    4.0f                 /* kept clear around the camera's line, pixels */
#define CAM_OVER   10.0f                 /* a wall this far below the line lets it pass over */
#define CAM_NEAR    3.0f                 /* third person: nothing nearer the camera is drawn (< CAM_ROOM) */
#define CAM_MIN    64.0f                 /* third person: the camera comes no nearer Ness than this */
#define FP_ROOM    12.0f                 /* first person: the eye keeps this far from a wall in front */
#define FP_BACK    10.0f                 /* first person: the eye at the back of Ness's head, so whoever he faces is in view */
#define FP_NEAR     8.0f                 /* first person: nobody nearer than this to the eye is drawn */
static int v3_hide_leader;                       /* this frame: Ness is not drawn (first person) */
/* third person: Ness this frame, where he is drawn: his feet's distance
 * ahead of the camera and to its side, and half his width. The camera aims
 * at his middle, which is not where his feet are once it is turned */
static float v3_lead_half = 8.0f, v3_lead_d = 120.0f, v3_lead_side = 0.0f;
static int v3_in_wall;                           /* the camera is in a building (too little room behind Ness): its walls covering him are left out too */
/* does something at this distance ahead of the camera and this far to the
 * side (own: half its width) cover Ness on the screen? Only those are left
 * out; beside him they stay */
static inline int covers_ness(float ahead, float side, float own)
{
    float k = (ahead > 0 ? ahead : 0) / v3_lead_d, d = side - v3_lead_side * k;
    if (d < 0) d = -d;
    return d < own + (v3_lead_half + 2.0f) * k;
}
/* ...and does a wall this tall, its far side `far` ahead, reach up past the
 * line from the camera (h above the ground) to Ness's feet? Lower ones
 * show below him on the screen (a low fence or hedge), so they stay */
static inline int reaches_up(float top, float far, float h)
{
    if (far >= v3_lead_d) return 1;
    return top + 2.0f > h * (1.0f - far / v3_lead_d);
}
#define TILE_HALF 5.7f                           /* half a tile's width, seen from any side */

static int stop_tx, stop_ty, stop_h, stop_run;     /* the log: the wall that last stopped the camera */
static int wall_near(float x, float y, float top, int hard_only)
{
    int x0 = ifloor((x - CAM_ROOM) * 0.125f), x1 = ifloor((x + CAM_ROOM) * 0.125f);
    int y0 = ifloor((y - CAM_ROOM) * 0.125f), y1 = ifloor((y + CAM_ROOM) * 0.125f);
    for (int ty = y0; ty <= y1; ty++)
        for (int tx = x0; tx <= x1; tx++) {
            if (w_indoors && !inroom_tile(tx, ty)) return 1;   /* indoors: the camera stays in the room */
            int bot, h = wall_at(tx, ty, &bot);
            if (h > 0 && (float)h >= top && (!hard_only || wall_hard(tx, ty))) {
                stop_tx = tx; stop_ty = ty; stop_h = h; stop_run = wrun[slot(tx, ty)];
                if (g_v3_turn_test == 9) V3_DEBUG("F%u camera stopped by %d,%d (height %d, run %d) at %.0f,%.0f\n", (unsigned)g_hw.frame, tx, ty, h, wrun[slot(tx, ty)], x, y);
                return 1;
            }
        }
    return 0;
}

/* third person: how far behind (tx, ty), looking along (fx, fy), the
 * camera can be, up to `want` (its line rising from CAM_MID to `height`) */
static float cam_free(float tx, float ty, float fx, float fy, float want, float height)
{
    for (float s = 8.0f; s <= want + 0.01f; s += 4.0f) {
        float z = CAM_MID + (height - CAM_MID) * s / want;
        if (wall_near(tx - fx * s, ty - fy * s, z - CAM_OVER, 1)) return s - 4.0f > 0 ? s - 4.0f : 0;
    }
    return want;
}

/* first person: how far ahead of (x, y) the first wall taller than the eye
 * is, up to `want` */
static float eye_free(float x, float y, float fx, float fy, float want, float eye)
{
    for (float s = 0.0f; s <= want + 0.01f; s += 2.0f)
        if (wall_near(x + fx * s, y + fy * s, eye - CAM_OVER, 0)) return s;
    return want;
}

/* A heading to start from after a door, a battle or a load: a right angle
 * (north, east, south or west) with room for the camera. Ness's own way
 * first (the nearer two for a diagonal), then a quarter turn either side
 * (the roomier first), then the other way round; else the roomiest. */
static float pick_heading(float tx, float ty, int facing)
{
    const camera_t *cm = &cams[g_v3_mode];
    int order[4], n = 0;
    float room[8];
    for (int d = 0; d < 8; d += 2) {
        float yw = (float)d * 0.785398163f, fx = v3_sin(yw), fy = -v3_cos(yw);
        room[d] = g_v3_mode == 3 ? eye_free(tx, ty, fx, fy, 48.0f, cm->height) : cam_free(tx, ty, fx, fy, cm->back, cm->height);
    }
    facing &= 7;
    if (facing & 1) {                                  /* a diagonal: the two right angles beside it */
        int a = (facing + 7) & 7, b = (facing + 1) & 7;
        if (room[b] > room[a]) { int t = a; a = b; b = t; }
        order[n++] = a; order[n++] = b; order[n++] = (a + 4) & 7; order[n++] = (b + 4) & 7;
    } else {
        int a = (facing + 2) & 7, b = (facing + 6) & 7;
        if (room[b] > room[a]) { int t = a; a = b; b = t; }
        order[n++] = facing; order[n++] = a; order[n++] = b; order[n++] = (facing + 4) & 7;
    }
    float want = g_v3_mode == 3 ? 48.0f : cm->back;
    int best = order[0];
    for (int i = 0; i < n; i++) {
        if (room[order[i]] >= want - 0.5f) return (float)order[i] * 0.785398163f;
        if (room[order[i]] > room[best]) best = order[i];
    }
    return (float)best * 0.785398163f;
}

/* c blended towards f: k 0..256, 256 = c unchanged */
static inline uint16_t mix565(uint16_t c, uint16_t f, int k)
{
    /* the three channels spread apart in one 32-bit word, so a mix is two
     * multiplies (k in 32nds) */
    uint32_t a = (c | (uint32_t)c << 16) & 0x07E0F81Fu, b = (f | (uint32_t)f << 16) & 0x07E0F81Fu;
    uint32_t k5 = (uint32_t)k >> 3;
    uint32_t r = ((a * k5 + b * (32 - k5)) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(r | r >> 16);
}

static inline int haze_k(float d, float d0, float d1)
{
    return d <= d0 ? 256 : d >= d1 ? 0 : (int)(256.0f * (d1 - d) / (d1 - d0));
}

/* ------------------------------------------------------------- frame */
#define MAX_GROUPS 64
#define GS_LEADER_X (0x97F5 + 130)                 /* GAME_STATE::leader_x_coord */
#define GS_LEADER_Y (0x97F5 + 134)
#define GS_LEADER_DIR (0x97F5 + 138)               /* GAME_STATE::leader_direction, 0 = up, clockwise */
typedef struct { int bx, by, x0, y0, x1, y1; float depth, sx, sy, scale, ahead; int leader, pal, img, rx0, ry0, rx1, ry1, vehicle, remote; } group_t;   /* vehicle: 1 + its direction (GPU: drawn as a box); remote: 1 + another player's number (online) */
static inline float half_w(const group_t *G)     /* half someone's width on the screen, 4 to 16 */
{
    float w = (float)(G->x1 - G->x0 + 1) * 0.5f;
    return w < 4.0f ? 4.0f : w > 16.0f ? 16.0f : w;
}
/* 3D: where a character stands is where its feet are in the 2D picture,
 * the bottom of its sprites, and it stands up from there. The game's own
 * point for it (bx, by) is higher up the sprite (8 pixels for most people):
 * standing on that point sank everyone 8 pixels into the floor, so people
 * looked short and vanished behind shop counters. Pixels from that point
 * down to the feet (vehicles keep their point: drawn as boxes). */
static inline int g_foot(const group_t *G)
{
    if (G->vehicle || G->ry1 < G->by) return 0;
    int f = G->ry1 + 1 - G->by;
    return f > 32 ? 32 : f;
}

/* What a ground row needs from the camera */
/* ------------------------------------------------- turned characters
 * The game draws each character facing its direction on the map (up is
 * north). When the camera looks another way, a character facing away from
 * the camera should show its back: the picture for the direction it faces
 * as seen from the camera is taken from the ROM, the way the game's
 * UPDATE_ENTITY_SPRITE_FRAME_CURRENT picks one: the entity's pointer array
 * (8 directions x 2 steps), each pointer to rows of 4bpp tiles in the
 * entity's sprite bank; the pointer's bit 0 asks for the mirrored layout. */
#define ENT_ABS_X        0x0B8E
#define ENT_ABS_Y        0x0BCA
#define ENT_SCRIPT       0x0A62
#define ENT_ANIM_FRAME   0x10F2
#define ENT_DIRECTION    0x2AF6
#define ENT_GFX_LOW      0x29CA
#define ENT_GFX_HIGH     0x2A06
#define ENT_GFX_BANK     0x2A42
#define ENT_BYTE_WIDTH   0x2A7E
#define ENT_TILE_HEIGHT  0x2ABA
#define ENT_SURFACE      0x2BAA
#define ENT_MAX          30
#define TURN_IMG_MAX     (64 * 64)
static uint8_t turn_img[48][TURN_IMG_MAX];             /* sprite colours (palette * 16 + colour), 0 = see-through */
static int turn_w[48], turn_h[48];
static uint32_t ok_frame[ENT_MAX];                     /* last frame a character's picture matched the game's */
static uint16_t ok_sprite[ENT_MAX];
static uint8_t last_side[ENT_MAX];                    /* the side each character showed last, to hold it near a middle */
static uint16_t last_side_sprite[ENT_MAX];
static uint32_t last_side_frame[ENT_MAX];

/* First person: the party members following Ness (GAME_STATE's
 * party_entities, after the leader) walk right behind the camera, where
 * they would fill the view when you look back; they are left out. */
static int entity_at(int wx, int wy);
static int party_follower(int wx, int wy)
{
    int e = entity_at(wx, wy);
    if (e < 0) return 0;
    int n = g_wram[0x97F5 + 174];                              /* party_count */
    for (int i = 1; i < n && i < 6; i++)
        if (wram16(0x97F5 + 162 + i * 2) == e) return 1;
    return 0;
}

/* How many frame pointers a sprite group has (8: four directions, 16: all
 * eight), from where the next group starts in the ROM; 0 if unsure */
#define SPRITE_GROUPS      464
#define SPRITE_GROUP_PTRS  0xEF133F
static int group_frames(int id)
{
    static int16_t count[SPRITE_GROUPS];
    static int done;
    if (!done) {
        done = 1;
        static uint32_t addr[SPRITE_GROUPS];
        for (int i = 0; i < SPRITE_GROUPS; i++) {
            uint32_t p = SPRITE_GROUP_PTRS + (uint32_t)i * 4;
            addr[i] = (uint32_t)(rom8(p) | rom8(p + 1) << 8 | rom8(p + 2) << 16);
        }
        for (int i = 0; i < SPRITE_GROUPS; i++) {
            uint32_t next = 0xFFFFFFFF;
            for (int j = 0; j < SPRITE_GROUPS; j++) if (addr[j] > addr[i] && addr[j] < next) next = addr[j];
            int n = next == 0xFFFFFFFF || (next >> 16) != (addr[i] >> 16) ? 0 : (int)(next - addr[i] - 9) / 2;
            count[i] = (int16_t)(n < 0 ? 0 : n);
        }
    }
    return id >= 0 && id < SPRITE_GROUPS ? count[id] : 0;
}

/* The sprites on screen were placed a frame before the entities moved on,
 * so a walking character is a pixel or two from where its sprite says:
 * the nearest entity within a few pixels */
/* a sprite whose up, right and down pictures are one and the same, and
 * left is that one mirrored: a vehicle seen only from its side */
static int side_only(int e)
{
    uint32_t arr = (uint32_t)(g_wram[ENT_GFX_HIGH + e * 2]) << 16 | wram16(ENT_GFX_LOW + e * 2);
    uint16_t p[4];
    for (int i = 0; i < 4; i++) p[i] = (uint16_t)(rom8(arr + (uint32_t)i * 4) | rom8(arr + (uint32_t)i * 4 + 1) << 8);
    return (p[0] & ~1) == (p[1] & ~1) && (p[1] & ~1) == (p[2] & ~1) && (p[3] & ~1) == (p[1] & ~1) && p[3] != p[1];
}

static int entity_at(int wx, int wy)
{
    int best = -1, bd = 5;
    for (int e = 0; e < ENT_MAX; e++) {
        if (wram16(ENT_SCRIPT + e * 2) == 0xFFFF) continue;
        int dx = (int16_t)wram16(ENT_ABS_X + e * 2) - wx, dy = (int16_t)wram16(ENT_ABS_Y + e * 2) - wy;
        int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        if (d < bd) { bd = d; best = e; if (!d) break; }
    }
    return best;
}

/* entity e drawn facing direction d (0 up, clockwise) into slot k: a w x h
 * picture of colour indices over the box the game drew it in (its sprites,
 * unclipped). Laid out the game's way: the frame's rows of tiles go to the
 * entity's VRAM (16 tiles a row), and the entity's spritemap (the mirrored
 * one when the frame asks for it) places its sprites. */
#define ENT_SMAP_LOW     0x112E
#define ENT_SMAP_SIZE    0x2916
#define ENT_VRAM         0x298E
#define ENT_SHOWN        0x341A                   /* ENTITY_CURRENT_DISPLAYED_SPRITES */
static int turned_picture(int e, int d, int k, int w, int h, int obsel, int check_pose)
{
    static const uint8_t map8[8] = { 0, 4, 1, 5, 2, 6, 3, 7 };   /* SPRITE_DIRECTION_MAPPING_8_DIRECTION */
    static const uint8_t sizes[8][2] = { {8,16}, {8,32}, {8,64}, {16,32}, {16,64}, {32,64}, {16,32}, {16,32} };
    /* in water or deep grass the game draws only part of the character:
     * keep its own picture. Bits 0-1 only send the character behind the
     * foreground (a fence, a hedge, a roof edge); its picture is the same */
    if (wram16(ENT_SURFACE + e * 2) & ~3) return 0;
    if (w * h > TURN_IMG_MAX || w < 8 || h < 8) return 0;
    int bw = wram16(ENT_BYTE_WIDTH + e * 2), th = wram16(ENT_TILE_HEIGHT + e * 2);
    int tw = bw / 32;                                           /* tiles a row */
    if (tw < 1 || tw > 16 || th < 1 || th > 16 || (bw & 31)) return 0;
    (void)tw;
    uint32_t arr = (uint32_t)(g_wram[ENT_GFX_HIGH + e * 2]) << 16 | wram16(ENT_GFX_LOW + e * 2);
    int anim = wram16(ENT_ANIM_FRAME + e * 2);
    /* walkers step 0 and 2 (byte offsets of the two pointers); vehicles
     * count 0 and 1 over a single picture: their 1 is their 0 */
    if (anim == 1) anim = 0;
    if (anim != 0 && anim != 2) return 0;
    /* only a character showing its ordinary walking frame for its own
     * direction can be turned (not one a script poses) */
    uint32_t pn = arr + map8[g_wram[ENT_DIRECTION + e * 2] & 7] * 4 + anim;
    if (check_pose && (uint16_t)(rom8(pn) | rom8(pn + 1) << 8) != wram16(ENT_SHOWN + e * 2)) return 0;
    uint32_t pa = arr + map8[d & 7] * 4 + anim;
    uint16_t ptr = (uint16_t)(rom8(pa) | rom8(pa + 1) << 8);
    uint32_t src = (uint32_t)g_wram[ENT_GFX_BANK + e * 2] << 16 | (ptr & 0xFFFE);
    if (src < 0xC00000) return 0;
    uint16_t sm = wram16(ENT_SMAP_LOW + e * 2);
    if (ptr & 1) sm = (uint16_t)(sm + wram16(ENT_SMAP_SIZE + e * 2));
    /* the frame's rows of tiles into a private copy of VRAM, the way the
     * game's UPDATE_SPRITE_TILE_ROW lays them out (a row may be split at a
     * $100-word line; rows go in pairs for 16-pixel sprites) */
    static uint8_t vsh[0x10000];
    static uint32_t vstamp[0x8000], vgen;
    vgen++;
    {
        uint16_t dest = wram16(ENT_VRAM + e * 2);
        uint32_t s0 = src;
        int size = bw;
        for (int r = 0; r < th; r++) {
            uint16_t parts_dest[2]; int parts_len[2], np = 1;
            if ((((size >> 1) + dest - 1) ^ dest) & 0x100) {
                uint16_t nd = (uint16_t)((dest + 0x100) & 0xFF00);
                int l1 = (nd - dest) * 2;
                parts_dest[0] = dest; parts_len[0] = l1;
                parts_dest[1] = (uint16_t)(nd + 0x100); parts_len[1] = size - l1;
                np = 2;
            } else { parts_dest[0] = dest; parts_len[0] = size; }
            uint32_t sp = s0;
            for (int q = 0; q < np; q++) {
                for (int i = 0; i < parts_len[q]; i++) {
                    uint32_t wa = (uint32_t)(parts_dest[q] & 0x7FFF) * 2 + (uint32_t)i;
                    vsh[wa & 0xFFFF] = rom8(sp + (uint32_t)i);
                    vstamp[(wa >> 1) & 0x7FFF] = vgen;
                }
                sp += (uint32_t)parts_len[q];
            }
            if (!(dest & 0x100)) dest = (uint16_t)(dest + 0x100);
            else {
                uint16_t t = (uint16_t)(dest + (((size + 0x20) & 0xFFC0) >> 1));
                dest = ((t ^ dest) & 0x100) ? t : (uint16_t)(t - 0x100);
            }
            s0 += (uint32_t)size;
        }
    }
    uint32_t namebase = (uint32_t)(obsel & 7) << 13;              /* OBJ tiles start (words) */
    uint32_t gap = (uint32_t)(((obsel >> 3) & 3) + 1) << 12;      /* the second table's offset */
    /* the spritemap's extent, to put it on the box */
    int minx = 1 << 30, miny = 1 << 30, n;
    for (n = 0; n < 16; n++) {
        const uint8_t *m = &g_wram[sm + n * 5];
        if (m[0] == 0x80) return 0;                             /* a chained map: leave it to the game */
        if ((int8_t)m[3] < minx) minx = (int8_t)m[3];
        if ((int8_t)m[0] < miny) miny = (int8_t)m[0];
        if (m[4] & 0x80) { n++; break; }
    }
    uint8_t *img = turn_img[k];
    memset(img, 0, (size_t)(w * h));
    for (int i = 0; i < n; i++) {
        const uint8_t *m = &g_wram[sm + i * 5];
        int attr = m[2], sz = sizes[(obsel >> 5) & 7][m[4] & 1];
        int ox = (int8_t)m[3] - minx, oy = (int8_t)m[0] - miny;
        for (int y = 0; y < sz; y++)
            for (int x = 0; x < sz; x++) {
                int px = ox + x, py = oy + y;
                if (px < 0 || px >= w || py < 0 || py >= h) continue;
                int sx = attr & 0x40 ? sz - 1 - x : x, sy = attr & 0x80 ? sz - 1 - y : y;
                int t = (m[1] + (sx >> 3) + (sy >> 3) * 16) & 0xFF;       /* wraps in its table, as the PPU does */
                uint32_t wa = (namebase + ((attr & 1) ? gap : 0) + (uint32_t)t * 16) & 0x7FFF;
                if (vstamp[wa] != vgen) continue;                          /* not part of this frame */
                const uint8_t *tl = &vsh[wa * 2];
                int r = sy & 7, bit = 7 - (sx & 7);
                int c = ((tl[r * 2] >> bit) & 1) | ((tl[r * 2 + 1] >> bit) & 1) << 1
                      | ((tl[16 + r * 2] >> bit) & 1) << 2 | ((tl[16 + r * 2 + 1] >> bit) & 1) << 3;
                if (c) img[py * w + px] = (uint8_t)(((attr >> 1) & 7) * 16 + c);   /* the sprite's own palette */
            }
    }
    turn_w[k] = w;
    turn_h[k] = h;
    return 1;
}

static float g_cy;
typedef struct {
    float camx, camy, fx, fy, rx, ry, cp, spch, H, F, cx;
    int W, indoors;
    uint16_t blank;
    const uint16_t *pal;
} ground_ctx;
static ground_ctx gc;

/* the ray through screen row yf: distance along it to the ground (t) and
 * the distance ahead of the camera */
static void ground_ray(float yf, float *t, float *dist)
{
    float vy = (yf - g_cy) / gc.F;
    float dz = -gc.spch - vy * gc.cp, along = gc.cp - vy * gc.spch;
    *t = dz < -0.0005f ? gc.H / -dz : 1e9f;
    *dist = *t * along;
}

/* the ground's art at a tile: a painted figure's is the floor of its column
 * (the figure stands up as a card) */
static const uint8_t *ground_pixels(int tx, int ty)
{
    if (fig_set >= 0 && figure_tile(tx, ty) && coll_solid(tx, ty)) {
        int fy = figure_floor(tx, ty);
        if (fy >= 0) return tile_pixels(tx, fy);
    }
    return tile_pixels(tx, ty);
}
/* one row of ground: screen row yf (may be between rows), starting xoff
 * of a pixel to the right */
static void ground_row(uint16_t *out, float yf, float xoff)
{
    float vy = (yf - g_cy) / gc.F;
    float dz = -gc.spch - vy * gc.cp, along = gc.cp - vy * gc.spch;
    float t = dz < -0.0005f ? gc.H / -dz : 1e9f;
    float k0 = (xoff - gc.cx) / gc.F;
    float gx0 = gc.camx + t * (gc.fx * along + gc.rx * k0), gy0 = gc.camy + t * (gc.fy * along + gc.ry * k0);
    int32_t gx = (int32_t)(gx0 * 65536.0f), gy = (int32_t)(gy0 * 65536.0f);
    int32_t sx = (int32_t)(t * gc.rx / gc.F * 65536.0f), sy = (int32_t)(t * gc.ry / gc.F * 65536.0f);
    int last_tx = 1 << 30, last_ty = 0, W = gc.W, indoors = gc.indoors;
    const uint8_t *tp = NULL;
    const uint16_t *pal = gc.pal;
    int inroom = 1;
    uint16_t blank = gc.blank;
    if (sy == 0) {
        /* camera facing north (tilted, third person): the row is one map
         * row, so only x moves */
        int wy = gy >> 16, cty2 = wy >> 3, row = (wy & 7) * 8;
        for (int x = 0; x < W; x++, gx += sx) {
            int wx = gx >> 16, ctx2 = wx >> 3;
            if (ctx2 != last_tx) {
                last_tx = ctx2;
                tp = ground_pixels(ctx2, cty2);
                if (indoors) inroom = inroom_tile(ctx2, cty2);
                if (!inroom) tp = NULL;
            }
            out[x] = tp ? pal[tp[row + (wx & 7)]] : (inroom ? blank : 0);
        }
    } else {
        for (int x = 0; x < W; x++, gx += sx, gy += sy) {
            int wx = gx >> 16, wy = gy >> 16, ctx2 = wx >> 3, cty2 = wy >> 3;
            if (ctx2 != last_tx || cty2 != last_ty) {        /* a new tile */
                last_tx = ctx2; last_ty = cty2;
                tp = ground_pixels(ctx2, cty2);
                if (indoors) inroom = inroom_tile(ctx2, cty2);
                if (!inroom) tp = NULL;
            }
            out[x] = tp ? pal[tp[(wy & 7) * 8 + (wx & 7)]] : (inroom ? blank : 0);
        }
    }
}

/* ===================================================== 3D view on a GPU
 * The same frame as a scene for a graphics chip (v3scene.h). The ground and
 * the walls come from one texture holding the map around the camera (one
 * texel per map pixel, kept from frame to frame and rewritten only where a
 * tile changes); the walls are built once per chunk of the map; the people
 * are drawn into a sprite atlas each frame and stand as billboards. */
#include "v3scene.h"
const v3backend *g_v3_backend;
int g_v3_hw;
v3scene g_v3_scene;

typedef struct {
    int M, W, lines, hofs, vofs, indoors, dark;
    float camx, camy, H, F, cx, cy, fx, fy, rx, ry, cp, spch, cut, D0, D1;
    uint16_t fog, sky_top, land;
    const uint16_t *pal, *src;
    group_t *gr; int ng; const int8_t *gid;
    const camera_t *cm;
    float soft_cut;                 /* third person: small walls (not wall_hard) nearer than this are not drawn */
} scene_in;

static inline uint32_t to8888(uint16_t c)
{
    uint32_t r = c >> 11, g = (c >> 5) & 63, b = c & 31;
    return ((r << 3 | r >> 2) << 24) | ((g << 2 | g >> 4) << 16) | ((b << 3 | b >> 2) << 8) | 0xFF;
}
static inline uint32_t texel(uint16_t c, int opaque) { return opaque ? to8888(c) : (to8888(c) & 0xFFFFFF00u); }

/* ---- the world texture: per tile slot what was written there */
static uint32_t wt_key[TW * TW], wt_sig[TW * TW];
static uint8_t wt_rows[TW * TW];               /* palette rows the tile uses */
static int16_t wt_akey[TW * TW];               /* colour index made see-through (wall art), -1 none */
static uint16_t wt_amask[TW * TW];             /* also see-through: these colours of any palette row (a painted figure's floor) */
static uint32_t wt_akey_key[TW * TW], wt_akey_epoch[TW * TW];
static uint32_t row_sig[8];

static uint32_t chunk_stamp;                   /* outdoors the map, indoors the frame (the room) */
static uint32_t mix32(uint32_t h, uint32_t v) { h ^= v + 0x9E3779B9u + (h << 6) + (h >> 2); return h; }

static void wt_write(int tx, int ty, int n, const uint8_t *p, int ak, int am, int inroom, const uint16_t *pal, uint16_t land)
{
    const v3backend *b = g_v3_backend;
    int x0 = (tx & (TW - 1)) * 8, y0 = (ty & (TW - 1)) * 8;
    uint32_t t[64];
    uint8_t rows = 0;
    for (int k = 0; k < 64; k++) {
        if (!p) { t[k] = inroom ? texel(land, 1) : texel(0, 1); continue; }   /* (land: the haze, steady) */
        int ci = p[k];
        rows |= (uint8_t)(1u << ((ci >> 4) & 7));
        t[k] = texel(pal[ci], ci != ak && !((am >> (ci & 15)) & 1));
    }
    wt_rows[n] = rows;
    /* level 0, then each smaller level averaged from the one above */
    uint32_t *w0 = b->world[0];
    int pitch = b->world_pitch[0];
    for (int y = 0; y < 8; y++) {
        memcpy(&w0[(size_t)(y0 + y) * pitch + x0], &t[y * 8], 32);
        b->flush(&w0[(size_t)(y0 + y) * pitch + x0], 32);
    }
    uint32_t cur[64]; memcpy(cur, t, sizeof cur);
    int size = 8;
    for (int l = 1; l < V3_WORLD_MIPS && size > 1; l++) {
        int ns = size / 2;
        uint32_t nx[16];
        for (int y = 0; y < ns; y++)
            for (int x = 0; x < ns; x++) {
                uint32_t r = 0, g = 0, bl = 0, a = 0;
                for (int k = 0; k < 4; k++) {
                    uint32_t c = cur[(y * 2 + (k >> 1)) * size + x * 2 + (k & 1)];
                    r += c >> 24; g += (c >> 16) & 255; bl += (c >> 8) & 255; a += c & 255;
                }
                nx[y * ns + x] = (r / 4) << 24 | (g / 4) << 16 | (bl / 4) << 8 | (a / 4);
            }
        uint32_t *wl = b->world[l];
        int lp = b->world_pitch[l], lx = x0 >> l, ly = y0 >> l;
        for (int y = 0; y < ns; y++) {
            memcpy(&wl[(size_t)(ly + y) * lp + lx], &nx[y * ns], (size_t)ns * 4);
            b->flush(&wl[(size_t)(ly + y) * lp + lx], (size_t)ns * 4);
        }
        memcpy(cur, nx, (size_t)ns * ns * 4);
        size = ns;
    }
}

static int akey_valid(uint32_t e);
static int g_v3_recent_load;                    /* a new map in the last second: its building is spread out */
#define WT_ROWS 16                             /* rows of the world texture looked at a frame after a door */
static void world_texture(const scene_in *in)
{
    /* each palette row's colours as the screen shows them */
    for (int r = 0; r < 8; r++) {
        uint32_t h = 0x811C9DC5u;
        for (int i = 0; i < 16; i++) h = mix32(h, in->pal[r * 16 + i]);
        row_sig[r] = h;
    }
    uint32_t landsig = in->land;
    /* a palette change (a fade, a flash) shows at once everywhere: indoors
     * any; outdoors one of nearly every row (a fade in or out at a door, or
     * after a win with no battle). Outdoors a row or two (water, lights)
     * changes eighth by eighth: across the whole map each frame costs too much */
    static uint32_t last_row_sig[8], last_land;
    int rows_changed = 0;
    for (int r = 0; r < 8; r++) rows_changed += last_row_sig[r] != row_sig[r];
    int pal_changed = in->indoors ? (rows_changed > 0 || last_land != landsig) : rows_changed >= 6;
    {
        /* outdoors, a fade lasts well under a second; colours that keep
         * changing all over (a place's own colour cycling) go eighth by
         * eighth after that, as before */
        static int busy;                              /* 4 a frame with such a change, less 1 a frame without */
        if (!in->indoors && pal_changed) { busy += 4; if (busy > 160) { busy = 160; pal_changed = 0; } }
        else if (busy > 0) busy--;
    }
    memcpy(last_row_sig, row_sig, sizeof row_sig); last_land = landsig;
    /* which tiles to look at: all of them when the map changed or the
     * window jumped; else the rows and columns that came into the window,
     * and an eighth of the rows each frame (palette changes, animated tiles) */
    static int last_x0 = 1 << 30, last_y0, last_stamp;
    /* a new map (a door) or a jump: every row, but spread over the next
     * frames, the rows nearest the camera first (WT_ROWS a frame); all at
     * once cost the Wii U a tenth of a second or more at every door. A
     * palette change (a fade) still does every row at once */
    static uint8_t pend[TW];                       /* by the row's slot: still to look at */
    static int npend;
    int load = last_x0 == (1 << 30) || last_stamp != (int)chunk_stamp
           || tw_x0 - last_x0 > 8 || last_x0 - tw_x0 > 8 || tw_y0 - last_y0 > 8 || last_y0 - tw_y0 > 8;
    static int since_load = 1 << 20;            /* frames since a new map */
    since_load = load ? 0 : since_load + 1;
    if (load) { memset(pend, 1, sizeof pend); npend = TW; }
    int all = pal_changed;
    if (all && since_load < 60) {
        /* the new map's palette coming in (a door's fade): spread too */
        memset(pend, 1, sizeof pend); npend = TW; all = 0;
    }
    if (all) { memset(pend, 0, sizeof pend); npend = 0; }
    uint8_t pick[TW];
    memset(pick, 0, sizeof pick);
    for (int k = 0, n = 0; k < TW && n < WT_ROWS && npend > 0; k++) {
        int j = TW / 2 + ((k & 1) ? -(k + 1) / 2 : k / 2);   /* the middle row, then out either way */
        int r = (tw_y0 + j) & (TW - 1);
        if (pend[r]) { pend[r] = 0; npend--; pick[j] = 1; n++; }
    }
    int nx0 = tw_x0 < last_x0 ? tw_x0 : last_x0 + TW, nx1 = tw_x0 < last_x0 ? last_x0 : tw_x0 + TW;   /* new columns [nx0, nx1) */
    int ny0 = tw_y0 < last_y0 ? tw_y0 : last_y0 + TW, ny1 = tw_y0 < last_y0 ? last_y0 : tw_y0 + TW;
    if (tw_x0 == last_x0) nx0 = nx1 = 0;
    if (tw_y0 == last_y0) ny0 = ny1 = 0;
    last_x0 = tw_x0; last_y0 = tw_y0; last_stamp = (int)chunk_stamp;
    int phase = (int)(g_hw.frame & 7);
    for (int j = 0; j < TW; j++) {
        int ty = tw_y0 + j;
        if (pend[ty & (TW - 1)]) continue;            /* its turn comes */
        int row_all = all || pick[j] || (ty & 7) == phase || (ty >= ny0 && ty < ny1)
                      || (in->indoors && rd_x0 != 1 << 30 && ty >= rd_y0 - WALL_MAX / 8 - 1 && ty <= rd_y1);   /* the room changed here (and the art above) */
        for (int i = 0; i < TW; i++) {
            int tx = tw_x0 + i;
            if (!row_all) {
                if (nx1 <= nx0) break;                  /* nothing new in this row */
                if (tx < nx0) { i = nx0 - tw_x0 - 1; continue; }
                if (tx >= nx1) break;
            }
            int n = slot(tx, ty);
            uint32_t key = tile_key(tx, ty);
            const uint8_t *p = tile_pixels(tx, ty);
            int inroom = in->indoors ? inroom_tile(tx, ty) : 1;
            int av = wt_akey_key[n] == key && akey_valid(wt_akey_epoch[n]);
            int ak = av ? wt_akey[n] : -1, am = av ? wt_amask[n] : 0;
            uint32_t sig = mix32(mix32(key, (uint32_t)(uintptr_t)p), (uint32_t)(ak + 1) | (uint32_t)inroom << 16);
            if (am) sig = mix32(sig, (uint32_t)am);
            if (p) {
                const dtile_t *d = (const dtile_t *)(p - offsetof(dtile_t, pix));
                sig = mix32(mix32(sig, d->key), (uint32_t)d->gen1 << 16 | d->gen2);
                sig = mix32(sig, (uint32_t)d->chr1 << 16 | d->chr2);
                if (wt_key[n] == key)
                    for (int r = 0; r < 8; r++) if (wt_rows[n] & (1u << r)) sig = mix32(sig, row_sig[r]);
            } else {
                sig = mix32(sig, landsig);
            }
            if (wt_key[n] == key && wt_sig[n] == sig) continue;
            if (g_v3_turn_test == 5) V3_DEBUG("F%u wt %d,%d %s p=%d ak=%d sig %08x was %08x land %04x inroom %d\n", (unsigned)g_hw.frame, tx, ty, wt_key[n] == key ? "CHANGED" : "new", p != NULL, ak, sig, wt_sig[n], in->land, inroom);
            wt_write(tx, ty, n, p, ak, am, inroom, in->pal, in->land);
            if (p && wt_key[n] != key) {                  /* the rows are known now: sign with them */
                for (int r = 0; r < 8; r++) if (wt_rows[n] & (1u << r)) sig = mix32(sig, row_sig[r]);
            }
            wt_key[n] = key; wt_sig[n] = sig;
        }
    }
}

/* ---- walls, built per chunk of CH x CH tiles and kept while the map is
 * the same (outdoors; indoors the room decides, so every frame) */
#define CH 16
#define NCH (TW / CH)                          /* the window spans NCH + 1 chunks each way */
#define RING 16                                /* chunk slots each way (> NCH + 1, a power of two) */
typedef struct { int cx, cy, ox, oy; uint32_t stamp, gen; v3vert *v; int nface, nroof, nfloor, cap, partial, built;
                 uint16_t fo[CH * CH + 1], ro[CH * CH + 1]; } chunk_t;   /* gen: builds so far; fo, ro: where each tile's faces and roof start */
static const uint16_t *chunk_pal;              /* colours for the ground patches */
/* the ground under scenery that now stands up (a sign, a post box, a
 * hedge's crown) is darkened like a shadow: it reads as the object's own
 * shade rather than a patch of different ground */
#define PATCH_SHADE 92
static chunk_t chunks[RING * RING];

static inline void vtx(v3vert *o, float x, float y, float z, float u, float v, int shade)
{
    o->x = x; o->y = y; o->z = z;
    o->u = u * (1.0f / V3_WORLD); o->v = v * (1.0f / V3_WORLD);
    o->r = o->g = o->b = (uint8_t)(shade > 255 ? 255 : shade); o->a = 255;
}
/* a quad a-b-c-d as two triangles */
static inline v3vert *quad4(v3vert *o, const v3vert *a, const v3vert *b, const v3vert *c, const v3vert *d)
{
    o[0] = *a; o[1] = *b; o[2] = *c; o[3] = *a; o[4] = *c; o[5] = *d;
    return o + 6;
}

static int akey_valid(uint32_t e)
{
    const chunk_t *c = &chunks[(e >> 24) % (RING * RING)];
    return (c->gen & 0xFFFFFF) == (e & 0xFFFFFF) && c->v != NULL;
}

/* how far (in tiles) the part of chunk cx,cy inside the window has moved
 * since it was built with the window at ox,oy: 0 when it is the same */
#define EDGE_LAG 2
#define EDGE_LAG_MAX 6
#define EDGE_BUDGET 6
#define MAP_BUDGET 10
static int edge_lag(int cx, int cy, int ox, int oy)
{
#define CLAMP_(a, lo, hi) ((a) < (lo) ? (lo) : (a) > (hi) ? (hi) : (a))
    int x0 = cx * CH, y0 = cy * CH, x1 = x0 + CH, y1 = y0 + CH;
    int d[4] = { CLAMP_(tw_x0, x0, x1) - CLAMP_(ox, x0, x1), CLAMP_(tw_x0 + TW, x0, x1) - CLAMP_(ox + TW, x0, x1),
                 CLAMP_(tw_y0, y0, y1) - CLAMP_(oy, y0, y1), CLAMP_(tw_y0 + TW, y0, y1) - CLAMP_(oy + TW, y0, y1) };
#undef CLAMP_
    int lag = 0;
    for (int k = 0; k < 4; k++) { int a = d[k] < 0 ? -d[k] : d[k]; if (a > lag) lag = a; }
    return lag;
}

static int build_chunk(chunk_t *c, int cx, int cy)
{
    c->gen++;                                  /* the art keys of its last build no longer count */
    /* count first, then fill */
    static v3vert face[CH * CH * 4 * 6], roof[CH * CH * 6], floor_[CH * CH * 2 * 6];
    int nf = 0, nr = 0, nl = 0;
    for (int j = 0; j < CH; j++)
        for (int i = 0; i < CH; i++) {
            int tx = cx * CH + i, ty = cy * CH + j, bot;
            c->fo[j * CH + i] = (uint16_t)nf; c->ro[j * CH + i] = (uint16_t)nr;
            int h = wall_at(tx, ty, &bot);
            if (h <= 0) continue;
            if (wfig[slot(tx, ty)]) {
                v3vert q[4];
                if (ty == bot) {
                    /* its art: the floor around it see-through */
                    for (int k = 0; k < h / 8; k++) {
                        int n = slot(tx, bot - k);
                        wt_akey[n] = -1; wt_amask[n] = painted[fig_set].floor; wt_akey_key[n] = tile_key(tx, bot - k);
                        wt_akey_epoch[n] = (uint32_t)(c - chunks) << 24 | (c->gen & 0xFFFFFF);
                    }
                    /* one upright card at its feet (seen from both sides) */
                    float x0 = (float)(tx * 8), y1 = (float)(ty * 8 + 8), vb = (float)(bot * 8 + 8), top = (float)h;
                    vtx(&q[0], x0, y1, 0, x0, vb, 256); vtx(&q[1], x0 + 8, y1, 0, x0 + 8, vb, 256);
                    vtx(&q[2], x0 + 8, y1, top, x0 + 8, vb - top, 256); vtx(&q[3], x0, y1, top, x0, vb - top, 256);
                    quad4(&face[nf], &q[0], &q[1], &q[2], &q[3]); nf += 6;
                }
                /* the floor under it: the nearest open floor of its column, in its shadow */
                int fy = figure_floor(tx, ty);
                if (fy >= 0 && nl + 6 <= (int)(sizeof floor_ / sizeof floor_[0])) {
                    float px0 = (float)(tx * 8), py0 = (float)(ty * 8), dv = (float)((fy - ty) * 8);
                    vtx(&q[0], px0, py0, 0.05f, px0, py0 + dv, FIG_FLOOR_SHADE);
                    vtx(&q[1], px0 + 8, py0, 0.05f, px0 + 8, py0 + dv, FIG_FLOOR_SHADE);
                    vtx(&q[2], px0 + 8, py0 + 8, 0.05f, px0 + 8, py0 + 8 + dv, FIG_FLOOR_SHADE);
                    vtx(&q[3], px0, py0 + 8, 0.05f, px0, py0 + 8 + dv, FIG_FLOOR_SHADE);
                    quad4(&floor_[nl], &q[0], &q[1], &q[2], &q[3]); nl += 6;
                }
                continue;
            }
            int base = bot * 8 + 7, bt;
            /* the art above this run is wall art: its ground colour shows through */
            if (ty == bot) {
                int key = ground_key(tx, bot + 1), run = wrun[slot(tx, bot)];
                for (int k = 0; k < h / 8; k++) {
                    int n = slot(tx, bot - k);
                    /* opaque: the body of a building or a cliff (below its
                     * top row, whose outline meets the sky), and art that
                     * only here and there has the ground's colour (brick
                     * mortar, a sign's letters); see-through where the art
                     * is mostly ground (a fence's gaps, around a crown) */
                    int ak = key;
                    if (key >= 0) {
                        if (run >= OPAQUE_RUN && k < run - 1) ak = -1;
                        else {
                            const uint8_t *tp = tile_pixels(tx, bot - k);
                            int m = 0;
                            if (tp) for (int q = 0; q < 64; q++) m += tp[q] == key;
                            if (m < OPAQUE_FEW) ak = -1;
                        }
                    }
                    wt_akey[n] = (int16_t)ak; wt_amask[n] = 0; wt_akey_key[n] = tile_key(tx, bot - k);
                    wt_akey_epoch[n] = (uint32_t)(c - chunks) << 24 | (c->gen & 0xFFFFFF);   /* valid while this build of the chunk is */
                    /* the art above the solid part (a tree's crown, a sign's
                     * face) now stands up. The ground under it continues
                     * the ground in front of it, in shadow (PATCH_SHADE): the first plain open tile
                     * (mostly one colour, not a dark shadow or kerb line) in
                     * front, beside or further in front; else the tile in
                     * front as it is */
                    int bt2, ay = bot - k;
                    if (wall_at(tx, ay, &bt2) == 0 && nl + 6 <= (int)(sizeof floor_ / sizeof floor_[0])) {
                        static const int8_t cand[5][2] = { { 0, 1 }, { -1, 0 }, { 1, 0 }, { 0, 2 }, { 0, 3 } };
                        int bx = tx, by = bot + 1, bt4;
                        for (int q = 0; q < 5; q++) {
                            int cx2 = tx + cand[q][0], cy2 = cand[q][0] ? ay : bot + cand[q][1], n2;
                            if (wall_at(cx2, cy2, &bt4) != 0) continue;
                            if (cand[q][0] && wall_at(cx2, bot, &bt4) != 0) continue;   /* the art of a wall beside */
                            int d = dominant(cx2, cy2, &n2);
                            if (d < 0 || n2 < 40) continue;                              /* a pattern, a line */
                            if (chunk_pal) {
                                uint16_t c = chunk_pal[d];
                                int luma = (c >> 11) * 2 + ((c >> 5) & 63) * 2 + (c & 31) * 1;   /* 0..279 */
                                if (luma < 70) continue;                                 /* a shadow */
                            }
                            bx = cx2; by = cy2;
                            if (g_v3_turn_test == 7) V3_DEBUG("patch %d,%d from %d,%d (choice %d, dominant %d of 64)\n", tx, ay, cx2, cy2, q, n2);
                            break;
                        }
                        if (wall_at(bx, by, &bt4) == 0) {
                            v3vert q[4];
                            float px0 = (float)(tx * 8), py0 = (float)(ay * 8);
                            float du = (float)((bx - tx) * 8), dv = (float)((by - ay) * 8);
                            vtx(&q[0], px0, py0, 0.05f, px0 + du, py0 + dv, PATCH_SHADE);
                            vtx(&q[1], px0 + 8, py0, 0.05f, px0 + 8 + du, py0 + dv, PATCH_SHADE);
                            vtx(&q[2], px0 + 8, py0 + 8, 0.05f, px0 + 8 + du, py0 + 8 + dv, PATCH_SHADE);
                            vtx(&q[3], px0, py0 + 8, 0.05f, px0 + du, py0 + 8 + dv, PATCH_SHADE);
                            quad4(&floor_[nl], &q[0], &q[1], &q[2], &q[3]); nl += 6;
                        }
                    }
                }
            }
            float x0 = (float)(tx * 8), x1 = x0 + 8, y0 = (float)(ty * 8), y1 = y0 + 8, top = (float)h;
            int hs = wall_at(tx, ty + 1, &bt), hn = wall_at(tx, ty - 1, &bt), hw = wall_at(tx - 1, ty, &bt), he = wall_at(tx + 1, ty, &bt);
            if (fig_set >= 0) {                                 /* (a painted figure beside is a card, not a block) */
                if (hs && wfig[slot(tx, ty + 1)]) hs = 0;
                if (hn && wfig[slot(tx, ty - 1)]) hn = 0;
                if (hw && wfig[slot(tx - 1, ty)]) hw = 0;
                if (he && wfig[slot(tx + 1, ty)]) he = 0;
            }
            v3vert a, b, cc, d;
            float vb = (float)(base + 1);
            if (hs < h) {                                       /* front (south) */
                float z0 = (float)hs;
                vtx(&a, x0, y1, z0, x0, vb - z0, 256); vtx(&b, x1, y1, z0, x1, vb - z0, 256);
                vtx(&cc, x1, y1, top, x1, vb - top, 256); vtx(&d, x0, y1, top, x0, vb - top, 256);
                quad4(&face[nf], &a, &b, &cc, &d); nf += 6;
            }
            if (hn < h) {                                       /* back (north), a little darker */
                float z0 = (float)hn;
                vtx(&a, x1, y0, z0, x1, vb - z0, 224); vtx(&b, x0, y0, z0, x0, vb - z0, 224);
                vtx(&cc, x0, y0, top, x0, vb - top, 224); vtx(&d, x1, y0, top, x1, vb - top, 224);
                quad4(&face[nf], &a, &b, &cc, &d); nf += 6;
            }
            /* sides: a slice of the front art next to the corner, darker */
            int dd = (base - (ty * 8 + 7)) & 15;
            if (hw < h) {
                float z0 = (float)hw, u0 = x0 + (float)dd, u1 = u0 + 8;
                vtx(&a, x0, y0, z0, u1, vb - z0, 200); vtx(&b, x0, y1, z0, u0, vb - z0, 200);
                vtx(&cc, x0, y1, top, u0, vb - top, 200); vtx(&d, x0, y0, top, u1, vb - top, 200);
                quad4(&face[nf], &a, &b, &cc, &d); nf += 6;
            }
            if (he < h) {
                float z0 = (float)he, u0 = x1 - (float)dd, u1 = u0 - 8;
                vtx(&a, x1, y1, z0, u0, vb - z0, 200); vtx(&b, x1, y0, z0, u1, vb - z0, 200);
                vtx(&cc, x1, y0, top, u1, vb - top, 200); vtx(&d, x1, y1, top, u0, vb - top, 200);
                quad4(&face[nf], &a, &b, &cc, &d); nf += 6;
            }
            /* the top: the art drawn h pixels further up */
            vtx(&a, x0, y0, top, x0, y0 - top, 256); vtx(&b, x1, y0, top, x1, y0 - top, 256);
            vtx(&cc, x1, y1, top, x1, y1 - top, 256); vtx(&d, x0, y1, top, x0, y1 - top, 256);
            quad4(&roof[nr], &a, &b, &cc, &d); nr += 6;
        }
    c->fo[CH * CH] = (uint16_t)nf; c->ro[CH * CH] = (uint16_t)nr;
    int need = nf + nr + nl;
    if (need > c->cap) {
        if (c->v) g_v3_backend->free_later(c->v);
        c->cap = need + 64;
        c->v = g_v3_backend->alloc(sizeof(v3vert) * (size_t)c->cap, 0x40);
        if (!c->v) { c->cap = 0; c->nface = c->nroof = c->nfloor = 0; return 0; }
    } else if (c->v && need) {
        /* the GPU may still be drawing the old one: a fresh buffer */
        g_v3_backend->free_later(c->v);
        c->v = g_v3_backend->alloc(sizeof(v3vert) * (size_t)c->cap, 0x40);
        if (!c->v) { c->cap = 0; c->nface = c->nroof = c->nfloor = 0; return 0; }
    }
    if (need) {
        memcpy(c->v, face, sizeof(v3vert) * (size_t)nf);
        memcpy(c->v + nf, roof, sizeof(v3vert) * (size_t)nr);
        memcpy(c->v + nf + nr, floor_, sizeof(v3vert) * (size_t)nl);
        g_v3_backend->flush(c->v, sizeof(v3vert) * (size_t)need);
    }
    c->nface = nf; c->nroof = nr; c->nfloor = nl;
    return 1;
}

static void add_draw(const v3vert *v, int count, int tex, int alpha, int blend, int depth, int screen, int keep_near)
{
    v3scene *s = &g_v3_scene;
    if (count <= 0 || s->ndraw >= V3_MAX_DRAWS) return;
    v3draw *d = &s->draw[s->ndraw++];
    d->v = v; d->count = count; d->tex = (uint8_t)tex; d->alpha_test = (uint8_t)alpha; d->blend = (uint8_t)blend;
    d->depth = (uint8_t)depth; d->screen = (uint8_t)screen; d->keep_near = (uint8_t)keep_near;
}

/* the camera's depth of a point: w in clip space */
static float cam_w[4];
static inline float depth_of(const v3vert *v) { return cam_w[0] * v->x + cam_w[1] * v->y + cam_w[2] * v->z + cam_w[3]; }

/* A polygon cut to the part at least 1 unit in front of the camera, as
 * triangles at o. For geometry drawn with keep_near (its depth clamped so
 * the near plane does not cut it): a corner behind the camera would be
 * clamped wrongly and the GPU's far plane would then cut away the part near
 * the camera (the ground vanishing at the bottom of the picture). */
static v3vert *poly_in_front(v3vert *o, const v3vert *in, int n)
{
    v3vert a[12];
    int m = 0;
    for (int i = 0; i < n; i++) {
        const v3vert *p = &in[i], *q = &in[(i + 1) % n];
        float dp = depth_of(p) - 1.0f, dq = depth_of(q) - 1.0f;
        if (dp >= 0) a[m++] = *p;
        if ((dp >= 0) != (dq >= 0) && m < 12) {
            float t = dp / (dp - dq);
            v3vert c = *p;
            c.x = p->x + (q->x - p->x) * t; c.y = p->y + (q->y - p->y) * t; c.z = p->z + (q->z - p->z) * t;
            c.u = p->u + (q->u - p->u) * t; c.v = p->v + (q->v - p->v) * t;
            a[m++] = c;
        }
    }
    for (int k = 1; k + 1 < m; k++) { *o++ = a[0]; *o++ = a[k]; *o++ = a[k + 1]; }
    return o;
}

#ifdef V3_PROFILE
#include <time.h>
extern double g_v3_sprof[8];
static double now_s(void);
#endif
static void scene_build(const scene_in *in)
{
    const v3backend *b = g_v3_backend;
    v3scene *s = &g_v3_scene;
    s->ready = 0;
    s->ndraw = 0;
    s->width = in->W; s->height = in->lines;
    s->brightness = g_ppu.reg[0x00] & 0x0F;
    int vcap = 0;
    v3vert *dv = b->verts(&vcap), *dv0 = dv;
    int apitch = 0;
    uint32_t *atlas = b->atlas(&apitch);
    if (!dv || !atlas) return;

    /* ---- the camera: world (x, y, z, 1) to clip space, with the same
     * picture as the CPU view (focal length F, centre cx, cy in game
     * pixels), depth 0..1 from the near plane (in->cut) to far */
    {
        float W2 = in->W * 0.5f, L2 = in->lines * 0.5f;
        float Dx = in->fx * in->cp, Dy = in->fy * in->cp, Dz = -in->spch;          /* looking */
        float Ux = -in->fx * in->spch, Uy = -in->fy * in->spch, Uz = -in->cp;      /* screen down */
        float Rx = in->rx, Ry = in->ry, Rz = 0;
        float cx = in->camx, cy = in->camy, cz = in->H;
        float dw = -(Dx * cx + Dy * cy + Dz * cz), uw = -(Ux * cx + Uy * cy + Uz * cz), rw = -(Rx * cx + Ry * cy);
        float n = in->cut > 1.0f ? in->cut : 1.0f, f = 2048.0f, k = f / (f - n);
        float row[4][4] = {
            { in->F / W2 * Rx, in->F / W2 * Ry, in->F / W2 * Rz, in->F / W2 * rw },
            { (-(in->cy - L2) * Dx - in->F * Ux) / L2, (-(in->cy - L2) * Dy - in->F * Uy) / L2,
              (-(in->cy - L2) * Dz - in->F * Uz) / L2, (-(in->cy - L2) * dw - in->F * uw) / L2 },
            { k * Dx, k * Dy, k * Dz, k * (dw - n) },
            { Dx, Dy, Dz, dw },
        };
        for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) s->matrix[c * 4 + r] = row[r][c];
        for (int r = 0; r < 4; r++) cam_w[r] = row[3][r];
    }
    s->fog_start = in->D0;
    s->fog_scale = 1.0f / (in->D1 - in->D0);
    {
        uint16_t f = in->fog;
        s->fog_rgb[0] = (float)(f >> 11) / 31.0f; s->fog_rgb[1] = (float)((f >> 5) & 63) / 63.0f; s->fog_rgb[2] = (float)(f & 31) / 31.0f;
    }

    /* ---- sky: above the horizon a gradient into the sky colour, below it
     * the haze (where the ground has not reached yet) */
    {
        float horizon = in->cy - in->F * in->spch / in->cp;
        float hy = 1.0f - 2.0f * horizon / in->lines, ty = 1.0f - 2.0f * (horizon - 90.0f) / in->lines;
        uint16_t fogc = in->fog, top = in->sky_top;
        v3vert q[4];
#define SKYV(i, X, Y, C) do { q[i].x = X; q[i].y = Y; q[i].z = 1.0f; q[i].u = 0.5f; q[i].v = 0.5f; \
        uint32_t c8 = to8888(C); q[i].r = (uint8_t)(c8 >> 24); q[i].g = (uint8_t)(c8 >> 16); q[i].b = (uint8_t)(c8 >> 8); q[i].a = 255; } while (0)
        v3vert *o = dv;
        SKYV(0, -1, -1, fogc); SKYV(1, 1, -1, fogc); SKYV(2, 1, hy, fogc); SKYV(3, -1, hy, fogc);
        o = quad4(o, &q[0], &q[1], &q[2], &q[3]);
        SKYV(0, -1, hy, fogc); SKYV(1, 1, hy, fogc); SKYV(2, 1, ty, top); SKYV(3, -1, ty, top);
        o = quad4(o, &q[0], &q[1], &q[2], &q[3]);
        SKYV(0, -1, ty, top); SKYV(1, 1, ty, top); SKYV(2, 1, 1.0f, top); SKYV(3, -1, 1.0f, top);
        o = quad4(o, &q[0], &q[1], &q[2], &q[3]);
#undef SKYV
        add_draw(dv, (int)(o - dv), V3T_BLOB, 0, 0, V3D_NONE, 1, 1);
        dv = o;
    }

    /* ---- walls first (they also say which art is see-through) */
#ifdef V3_PROFILE
    double sp0 = now_s();
#endif
    int ccx = tw_x0 / CH - (tw_x0 < 0), ccy = tw_y0 / CH - (tw_y0 < 0);
    /* a chunk is built again when the map changes, and indoors where the
     * room changed (the walls depend on which tiles are in the room); it
     * used to be every frame indoors, which cost the Wii U 6 to 13 ms */
    uint32_t stamp = chunk_stamp = (in->indoors ? w_map ^ 0x9E3779B9u : w_map) ^ liquid_sig;   /* (water found: built again) */
    {   /* a new map: for about a second its building is spread over frames */
        static uint32_t last_stamp_sb = 0xFFFFFFFFu;
        static int since = 1 << 20;
        since = stamp != last_stamp_sb ? 0 : since + 1;
        last_stamp_sb = stamp;
        g_v3_recent_load = since < 60;
    }
    chunk_pal = in->pal;
    int rdirty = in->indoors && rd_x0 != 1 << 30;
    /* a chunk at the window's edge (half a screen's width and more beyond
     * the haze) was built with the part outside the window missing. It is
     * built again once the window has moved EDGE_LAG tiles across it, a
     * few such chunks a frame (EDGE_BUDGET), and at the latest at
     * EDGE_LAG_MAX tiles. Building all of them at every tile Ness walked
     * (34 chunks every 6 frames or so) cost the Wii U a frame each time. */
    int budget = EDGE_BUDGET, map_budget = MAP_BUDGET, nch1 = NCH + 1, total = nch1 * nch1;
    static unsigned rot;
    rot = (rot + 7) % (unsigned)total;                 /* whose turn first: in rotation */
    for (int k = 0; k < total; k++) {
        int q = (int)((k + rot) % (unsigned)total), i = q % nch1, j = q / nch1;
        int cx = ccx + i, cy = ccy + j;
        chunk_t *c = &chunks[((cy & (RING - 1)) * RING) + (cx & (RING - 1))];
        int partial = cx * CH < tw_x0 || cy * CH < tw_y0 || cx * CH + CH > tw_x0 + TW || cy * CH + CH > tw_y0 + TW;
        /* the room changed under it, or within a wall's height of it
         * (its walls reach up from below; its own reach above) */
        int roomed = rdirty && cx * CH <= rd_x1 + 1 && cx * CH + CH > rd_x0 - 1
                     && cy * CH - WALL_MAX / 8 - 1 <= rd_y1 && cy * CH + CH + WALL_MAX / 8 + 1 > rd_y0;   /* (a wall's height reaches either way) */
        int need = roomed || c->cx != cx || c->cy != cy || c->stamp != stamp || !c->built;   /* (a chunk with nothing in it is built too: not again every frame) */
        /* a new map (a door): the chunks near the camera at once, the
         * rest a few a frame (MAP_BUDGET), nearest first by rotation; one
         * not built yet for this map is not drawn */
        if (need && (!roomed || g_v3_recent_load) && (i < NCH / 2 - 1 || i > NCH / 2 + 2 || j < NCH / 2 - 1 || j > NCH / 2 + 2)) {
            if (map_budget > 0) map_budget--;
            else need = 0;
        }
        if (!need && c->stamp == stamp && c->built && (partial || c->partial)) {   /* (one waiting its turn for a new map: not here) */
            int lag = edge_lag(cx, cy, c->ox, c->oy);
            need = lag >= EDGE_LAG_MAX || (lag >= EDGE_LAG && budget > 0 && budget--);
        }
        if (need) {
            c->cx = cx; c->cy = cy; c->stamp = stamp; c->ox = tw_x0; c->oy = tw_y0; c->partial = partial;
#ifdef V3_PROFILE
            g_v3_sprof[7] += 1;                     /* chunks built */
#endif
            c->built = build_chunk(c, cx, cy);
            if (!c->built) { c->stamp = 0; continue; }
        }
    }
#ifdef V3_PROFILE
    double sp1 = now_s(); g_v3_sprof[0] += sp1 - sp0;
#endif
    world_texture(in);
    rd_x0 = 1 << 30;                               /* (the world texture used it too) */
#ifdef V3_PROFILE
    double sp2 = now_s(); g_v3_sprof[1] += sp2 - sp1;
#endif
    /* ---- the ground: one square over the whole window of the map */
    {
        float x0 = (float)(tw_x0 * 8), y0 = (float)(tw_y0 * 8), x1 = x0 + TW * 8, y1 = y0 + TW * 8;
        v3vert a, bb, c, d;
        vtx(&a, x0, y0, 0, x0, y0, 256); vtx(&bb, x1, y0, 0, x1, y0, 256);
        vtx(&c, x1, y1, 0, x1, y1, 256); vtx(&d, x0, y1, 0, x0, y1, 256);
        v3vert corners[4] = { a, bb, c, d };
        v3vert *o = poly_in_front(dv, corners, 4);
        add_draw(dv, (int)(o - dv), V3T_WORLD, 0, 0, V3D_NONE, 0, 1);   /* not cut by the near plane (it is there to cut walls between the camera and Ness) */
        dv = o;
    }
    /* nearest first: what is hidden behind a nearer wall is then not
     * drawn at all (fewer pixels for the GPU in thick woods) */
    static int order[RING * RING];
    static float odist[RING * RING];
    int nord = 0;
    for (int k = 0; k < RING * RING; k++) {
        chunk_t *c = &chunks[k];
        if (!c->v || c->stamp != chunk_stamp || !c->built) continue;   /* (not built for this map yet) */
        if (c->cx < ccx || c->cx > ccx + NCH || c->cy < ccy || c->cy > ccy + NCH) continue;
        float dx = (c->cx * CH + CH / 2) * 8.0f - in->camx, dy = (c->cy * CH + CH / 2) * 8.0f - in->camy;
        float d = dx * dx + dy * dy;
        int j = nord++;
        while (j > 0 && odist[j - 1] > d) { order[j] = order[j - 1]; odist[j] = odist[j - 1]; j--; }
        order[j] = k; odist[j] = d;
    }
    /* third person: small walls (a sign, a lone tree) between the camera
     * and Ness are left out, as before; buildings never are (the camera
     * keeps out of them, so they are whole). The near plane is right at the
     * camera, so those few chunks are drawn from a copy without them. The
     * area: up to Ness ahead, as wide as the view there */
    float sx0 = in->camx, sy0 = in->camy, sx1 = sx0, sy1 = sy0;
    if (in->soft_cut > 0) {
        float a = v3_lead_d, w = a * 1.2f + 16.0f;
        float px[3] = { in->camx - in->fx * 16.0f, in->camx + in->fx * a + in->rx * w, in->camx + in->fx * a - in->rx * w };
        float py[3] = { in->camy - in->fy * 16.0f, in->camy + in->fy * a + in->ry * w, in->camy + in->fy * a - in->ry * w };
        for (int k = 0; k < 3; k++) {
            if (px[k] < sx0) sx0 = px[k];
            if (px[k] > sx1) sx1 = px[k];
            if (py[k] < sy0) sy0 = py[k];
            if (py[k] > sy1) sy1 = py[k];
        }
    }
    for (int o = 0; o < nord; o++) {
        chunk_t *c = &chunks[order[o]];
        float cx0 = (float)(c->cx * CH * 8), cy0 = (float)(c->cy * CH * 8), cx1 = cx0 + CH * 8, cy1 = cy0 + CH * 8;
        if (in->soft_cut > 0 && cx1 > sx0 && cx0 < sx1 && cy1 > sy0 && cy0 < sy1) {
            /* each tile's faces and roof, unless it is a small wall in the way */
            int need = c->nface + c->nroof;
            if (dv + need - dv0 <= vcap) {
                v3vert *f0 = dv;
                int dropped = 0, nd0 = s->ndraw;
                for (int pass = 0; pass < 2; pass++) {
                    v3vert *start = dv;
                    for (int k = 0; k < CH * CH; k++) {
                        const uint16_t *off = pass ? c->ro : c->fo;
                        int b0 = off[k], b1 = off[k + 1];
                        if (b1 <= b0) continue;
                        int tx = c->cx * CH + (k % CH), ty = c->cy * CH + k / CH;
                        float ax = (float)(tx * 8 + 4) - in->camx, ay = (float)(ty * 8 + 4) - in->camy;
                        float ahead = ax * in->fx + ay * in->fy;
                        int wb;
                        if (ahead + TILE_HALF < v3_lead_d - 1.0f && ahead > -12.0f && (v3_in_wall || !wall_hard(tx, ty))
                            && covers_ness(ahead, ax * in->rx + ay * in->ry, TILE_HALF)
                            && reaches_up((float)wall_at(tx, ty, &wb), ahead + TILE_HALF, in->H)) { dropped = 1; continue; }   /* (wholly nearer than Ness, covering him) */
                        memcpy(dv, c->v + (pass ? c->nface : 0) + b0, sizeof(v3vert) * (size_t)(b1 - b0));
                        dv += b1 - b0;
                    }
                    add_draw(start, (int)(dv - start), V3T_WORLD, pass ? 0 : 1, 0, V3D_TEST_WRITE, 0, 0);
                }
                if (dropped) {
                    add_draw(c->v + c->nface + c->nroof, c->nfloor, V3T_WORLD, 0, 0, V3D_TEST_WRITE, 0, 1);
                    continue;
                }
                dv = f0;                                  /* nothing left out: the chunk as it is */
                s->ndraw = nd0;
            }
        }
        add_draw(c->v, c->nface, V3T_WORLD, 1, 0, V3D_TEST_WRITE, 0, 0);
        add_draw(c->v + c->nface, c->nroof, V3T_WORLD, 0, 0, V3D_TEST_WRITE, 0, 0);
        add_draw(c->v + c->nface + c->nroof, c->nfloor, V3T_WORLD, 0, 0, V3D_TEST_WRITE, 0, 1);
    }

    /* ---- people: shadows, then billboards from the sprite atlas */
    int ax = 0, ay = 0, shelf = 0;
    v3vert *spr0 = NULL;
    v3vert *shadows = dv;
    for (int g = 0; g < in->ng; g++) {
        group_t *G = &in->gr[g];
        if (G->x1 < 0) continue;
        if (v3_hide_leader && G->leader) continue;
        float wx = (float)(in->hofs + G->bx), wy = (float)(in->vofs + G->by + g_foot(G));
        if (!person_in_room(wx, wy)) continue;
        float px = wx - in->camx, py = wy - in->camy;
        float a = px * in->fx + py * in->fy;
        if (a < 4.0f || a >= in->D1) continue;
        if (g_v3_mode == 2 && a < in->cm->back * 0.5f && covers_ness(a, px * in->rx + py * in->ry, half_w(G))) continue;
        if (g_v3_mode == 3 && a < FP_NEAR) continue;
        if (g_v3_mode == 3 && party_follower(in->hofs + G->bx, in->vofs + G->by)) continue;
        G->depth = a;
        if (!g_v3_shadows) continue;
        float rw = (G->x1 - G->x0 + 1) * 0.46f;
        if (rw < 3.0f || dv + 6 - dv0 > vcap) continue;
        v3vert q[4];
        float u0 = 0, u1 = 1;
        for (int i = 0; i < 4; i++) {
            q[i].x = wx + ((i == 1 || i == 2) ? rw : -rw); q[i].y = wy + (i >= 2 ? rw * 0.7f : -rw * 0.7f); q[i].z = 0.3f;
            q[i].u = (i == 1 || i == 2) ? u1 : u0; q[i].v = i >= 2 ? 1.0f : 0.0f;
            q[i].r = q[i].g = q[i].b = 0; q[i].a = 150;
        }
        dv = quad4(dv, &q[0], &q[1], &q[2], &q[3]);
    }
    add_draw(shadows, (int)(dv - shadows), V3T_BLOB, 0, 1, V3D_TEST, 0, 1);
    spr0 = dv;
    for (int g = 0; g < in->ng; g++) {
        group_t *G = &in->gr[g];
        if (G->x1 < 0 || G->depth <= 0) continue;
        int turned = G->img >= 0;
        int bx0 = turned ? G->rx0 : G->x0, by0 = turned ? G->ry0 : G->y0;
        int bw = (turned ? G->rx1 : G->x1) - bx0 + 1, bh = (turned ? G->ry1 : G->y1) - by0 + 1;
        if (bw <= 0 || bh <= 0 || bw > 128 || bh > 128) continue;
        if (ax + bw > V3_ATLAS) { ax = 0; ay += shelf; shelf = 0; }
        if (ay + bh > V3_ATLAS || dv + 6 - dv0 > vcap) break;
        /* its pixels into the atlas */
        for (int y = 0; y < bh; y++) {
            uint32_t *row = atlas + (size_t)(ay + y) * apitch + ax;
            int sy = by0 + y;
            for (int x = 0; x < bw; x++) {
                uint32_t c = 0;
                if (turned) {
                    uint8_t ci = turn_img[G->img][(size_t)(sy - G->ry0) * turn_w[G->img] + (x + bx0 - G->rx0)];
                    if (ci) c = to8888(in->pal[128 + ci]);
                } else if (sy >= 0 && sy < in->lines) {
                    int sx = bx0 + x;
                    size_t i = (size_t)sy * in->W + sx;
                    uint8_t o = g_v3_owner[i];
                    /* (under a window, the sprite's own colour: not the window's) */
                    if (o != 0xFF && in->gid[o] == g) c = to8888(g_v3_layer[i] == 2 ? in->pal[g_v3_objc[i]] : in->src[i]);
                }
                row[x] = c;
            }
            b->flush(row, (size_t)bw * 4);
        }
        if (G->vehicle && dv + 45 - dv0 <= vcap) {
            /* a box heading the way it drives: its side picture on both long
             * sides (back to front: the picture's left to right) */
            static const float hx[8] = { 0, 0.7071f, 1, 0.7071f, 0, -0.7071f, -1, -0.7071f };
            static const float hy[8] = { -1, -0.7071f, 0, 0.7071f, 1, 0.7071f, 0, -0.7071f };
            int dir = G->vehicle - 1;
            float Hx = hx[dir], Hy = hy[dir], Rx = -Hy, Ry = Hx;               /* heading, its right */
            float cx0 = (float)(in->hofs + G->bx), cy0 = (float)(in->vofs + G->by);
            float L = (float)bw, D = L * 0.42f, Ht = (float)bh;
            float U0 = (float)ax / V3_ATLAS, U1 = (float)(ax + bw) / V3_ATLAS, V0 = (float)ay / V3_ATLAS, V1 = (float)(ay + bh) / V3_ATLAS;
            /* corners: back/front x right/left */
            float bxr = cx0 - Hx * L / 2 + Rx * D / 2, byr = cy0 - Hy * L / 2 + Ry * D / 2;
            float fxr = cx0 + Hx * L / 2 + Rx * D / 2, fyr = cy0 + Hy * L / 2 + Ry * D / 2;
            float bxl = cx0 - Hx * L / 2 - Rx * D / 2, byl = cy0 - Hy * L / 2 - Ry * D / 2;
            float fxl = cx0 + Hx * L / 2 - Rx * D / 2, fyl = cy0 + Hy * L / 2 - Ry * D / 2;
            v3vert q[4];
#define VV(i, X, Y, Z, U, V) do { q[i].x = X; q[i].y = Y; q[i].z = Z; q[i].u = U; q[i].v = V; q[i].r = q[i].g = q[i].b = q[i].a = 255; } while (0)
            VV(0, bxr, byr, 0, U0, V1); VV(1, fxr, fyr, 0, U1, V1); VV(2, fxr, fyr, Ht, U1, V0); VV(3, bxr, byr, Ht, U0, V0);
            dv = poly_in_front(dv, q, 4);
            VV(0, bxl, byl, 0, U0, V1); VV(1, fxl, fyl, 0, U1, V1); VV(2, fxl, fyl, Ht, U1, V0); VV(3, bxl, byl, Ht, U0, V0);
            dv = poly_in_front(dv, q, 4);
            /* the ends and the roof from the picture itself: the front end
             * is the column a little in from its front edge, stretched
             * across the width (windscreen, lights and bumper in their own
             * colours and outline), the back end likewise, the roof the
             * first row from the top that spans most of its length */
            {
                const uint32_t *pic = atlas + (size_t)ay * apitch + ax;
                int colc[128], best = 0, rowtop = 0;
                for (int x = 0; x < bw; x++) {
                    colc[x] = 0;
                    for (int y = 0; y < bh; y++) colc[x] += (pic[(size_t)y * apitch + x] & 0xFF) != 0;
                    if (colc[x] > best) best = colc[x];
                }
                /* each end: of the well-filled columns in its outer third, the
                 * one with the most light pixels (not the dark outline, which
                 * stretched across the end made it a black square) */
                int cb = 0, cf = bw - 1, sb = -1, sf = -1;
                for (int x = 0; x < bw; x++) {
                    if (colc[x] * 10 < best * 7) continue;
                    int light = 0;
                    for (int y = 0; y < bh; y++) {
                        uint32_t c = pic[(size_t)y * apitch + x];
                        if (!(c & 0xFF)) continue;
                        int luma = (int)(c >> 24) * 2 + (int)((c >> 16) & 255) * 5 + (int)((c >> 8) & 255);
                        light += luma > 8 * 70;
                    }
                    if (x * 3 < bw && light > sb) { sb = light; cb = x; }
                    if (x * 3 >= bw * 2 && light > sf) { sf = light; cf = x; }
                }
                if (cf <= cb) { cb = 0; cf = bw - 1; }
                for (rowtop = 0; rowtop < bh - 1; rowtop++) {
                    int n = 0;
                    for (int x = 0; x < bw; x++) n += (pic[(size_t)rowtop * apitch + x] & 0xFF) != 0;
                    if (n * 10 >= bw * 7) break;
                }
                float Ub = (ax + cb + 0.5f) / V3_ATLAS, Uf = (ax + cf + 0.5f) / V3_ATLAS;
                float Vr = (ay + rowtop + 0.5f) / V3_ATLAS;
                float sh = Ht * (float)(bh - rowtop) / (float)bh;               /* the roof's height */
                /* the ends: the whole column's height, see-through where it is */
                VV(0, fxr, fyr, 0, Uf, V1); VV(1, fxl, fyl, 0, Uf, V1); VV(2, fxl, fyl, Ht, Uf, V0); VV(3, fxr, fyr, Ht, Uf, V0);
                for (int i2 = 0; i2 < 4; i2++) q[i2].r = q[i2].g = q[i2].b = 200;   /* a little shading: it reads as solid */
                dv = poly_in_front(dv, q, 4);
                VV(0, bxl, byl, 0, Ub, V1); VV(1, bxr, byr, 0, Ub, V1); VV(2, bxr, byr, Ht, Ub, V0); VV(3, bxl, byl, Ht, Ub, V0);
                for (int i2 = 0; i2 < 4; i2++) q[i2].r = q[i2].g = q[i2].b = 200;
                dv = poly_in_front(dv, q, 4);
                /* the roof: that row along the length, the same across */
                float Ur0 = U0, Ur1 = U1;
                VV(0, bxr, byr, sh, Ur0, Vr); VV(1, fxr, fyr, sh, Ur1, Vr); VV(2, fxl, fyl, sh, Ur1, Vr); VV(3, bxl, byl, sh, Ur0, Vr);
                dv = poly_in_front(dv, q, 4);
            }
#undef VV
            ax += bw + 1;
            if (bh + 1 > shelf) shelf = bh + 1;
            continue;
        }
        /* standing at its spot, facing the camera */
        float wx = (float)(in->hofs + G->bx), wy = (float)(in->vofs + G->by + g_foot(G));
        int ax_ = G->bx + in->M, ay_ = G->by + g_foot(G);   /* (the feet: z 0 there) */
        float l = (float)(bx0 - ax_), r = (float)(bx0 + bw - ax_), t = (float)(ay_ - by0), bo = (float)(ay_ - by0 - bh);
        float U0 = (float)ax / V3_ATLAS, U1 = (float)(ax + bw) / V3_ATLAS, V0 = (float)ay / V3_ATLAS, V1 = (float)(ay + bh) / V3_ATLAS;
        v3vert q[4];
        float xs[4] = { l, r, r, l }, zs[4] = { bo, bo, t, t }, us[4] = { U0, U1, U1, U0 }, vs[4] = { V1, V1, V0, V0 };
        for (int i = 0; i < 4; i++) {
            q[i].x = wx + in->rx * xs[i]; q[i].y = wy + in->ry * xs[i]; q[i].z = zs[i];
            q[i].u = us[i]; q[i].v = vs[i]; q[i].r = q[i].g = q[i].b = q[i].a = 255;
        }
        dv = quad4(dv, &q[0], &q[1], &q[2], &q[3]);
        ax += bw + 1;
        if (bh + 1 > shelf) shelf = bh + 1;
    }
    add_draw(spr0, (int)(dv - spr0), V3T_SPRITES, 1, 0, V3D_TEST_WRITE, 0, 1);
    b->flush(dv0, sizeof(v3vert) * (size_t)(dv - dv0));
    s->ready = 1;
}

#ifdef V3_PROFILE
#include <time.h>
double g_v3_prof[8];
double g_v3_sprof[8];                          /* scene_build: chunks, world texture, the rest; [7] chunks built */
static double prof_t0;
static double now_s(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }
#define PROF(i) do { double t_ = now_s(); g_v3_prof[i] += t_ - prof_t0; prof_t0 = t_; } while (0)
#define PROF0() (prof_t0 = now_s())
#else
#define PROF(i) ((void)0)
#define PROF0() ((void)0)
#endif
/* the last frame each OAM entry was a character's: a sprite that was one a
 * moment ago and now has no character found for it (a door, a load: the
 * game redraws its sprites another way for a few frames) is not laid flat
 * over the 3D view, where it showed as the 2D picture flickering through */
static uint32_t ent_seen[128];
/* indoors: someone standing in another room (rooms sit side by side on
 * the map) is not drawn, as that room isn't; the tile just north of the
 * feet counts too (the feet can be on a room's edge) */
static int person_in_room(float wx, float wy)
{
    if (!w_indoors) return 1;
    int tx = (int)wx >> 3, ty = (int)wy >> 3;
    return inroom_tile(tx, ty) || inroom_tile(tx, ty - 1);
}
#define FLAT_OK(i) ((i) >= 128 || g_hw.frame - ent_seen[(i)] > 30)
static void overworld(int M, int lines)
{
    PROF0();
    int W = 256 + 2 * M;
    const uint16_t *src = M ? g_frame_wide : g_frame;
    const uint16_t *conv = ppu_conv(g_ppu.reg[0x00] & 0x0F);
    if (!conv) return;
    uint8_t bgsc = g_ppu.reg[0x0B];
    chr1 = (uint16_t)((bgsc & 0x0F) << 12);
    chr2 = (uint16_t)((bgsc >> 4) << 12);
    bg2_on = (g_ppu.reg[0x2C] & 2) != 0;
    int hofs = world_scroll(g_ppu.hofs[0], BG1_X_POS), vofs = world_scroll(g_ppu.vofs[0], BG1_Y_POS);

    /* which OAM buffer is on screen, and the entity of each sprite */
    int buf = memcmp(g_ppu.oam, &g_wram[OAM1], 0x200) == 0 ? 0 : memcmp(g_ppu.oam, &g_wram[OAM2], 0x200) == 0 ? 1 : -1;
    static group_t gr[MAX_GROUPS];
    int8_t gid[256];                                 /* by OAM index; 128-255 (no sprite) stay -1 */
    memset(gid, -1, sizeof gid);
    int ng = 0;
    for (int i = 0; i < 128; i++) {
        gid[i] = -1;
        if (buf < 0) continue;
        const anchor_t *a = &anc[buf][i];
        if (g_hw.frame - a->frame > 3 || a->x != g_ppu.oam[i * 4] || a->tile != g_ppu.oam[i * 4 + 2]) continue;
        int g;
        for (g = 0; g < ng; g++) if (gr[g].bx == a->bx && gr[g].by == a->by) break;
        if (g == ng) {
            if (ng == MAX_GROUPS) continue;
            gr[ng] = (group_t){ a->bx, a->by, 1 << 30, 1 << 30, -(1 << 30), -(1 << 30), 0, 0, 0, 0, 0, 0, -1, -1, 1 << 30, 1 << 30, -(1 << 30), -(1 << 30) };
            ng++;
        }
        gid[i] = (int8_t)g;
        if (g >= 0) ent_seen[i] = g_hw.frame;
    }

    /* each entity's box: its sprites' rectangles in the 2D picture */
    {
        static const uint8_t sizes[8][2][2] = {
            {{8,8},{16,16}}, {{8,8},{32,32}}, {{8,8},{64,64}}, {{16,16},{32,32}},
            {{16,16},{64,64}}, {{32,32},{64,64}}, {{16,32},{32,64}}, {{16,32},{32,32}} };
        uint8_t obsel = g_ppu.reg[0x01];
        for (int i = 0; i < 128; i++) {
            if (gid[i] < 0) continue;
            const uint8_t *o = &g_ppu.oam[i * 4];
            uint8_t hi = (uint8_t)(g_ppu.oam[0x200 + i / 4] >> ((i & 3) * 2));
            int sx = o[0] | ((hi & 1) << 8);
            if (sx >= 256 + M) sx -= 512;
            const uint8_t *sz = sizes[(obsel >> 5) & 7][(hi >> 1) & 1];
            int x0 = sx + M, y0 = o[1] - 1, x1 = x0 + sz[0] - 1, y1 = y0 + sz[1] - 1;
            if (y0 >= 224) { y0 -= 256; y1 -= 256; }     /* starts above the top */
            {
                group_t *R = &gr[gid[i]];                    /* the whole box, before clipping */
                if (x0 < R->rx0) R->rx0 = x0;
                if (y0 < R->ry0) R->ry0 = y0;
                if (x1 > R->rx1) R->rx1 = x1;
                if (y1 > R->ry1) R->ry1 = y1;
            }
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 > W - 1) x1 = W - 1;
            if (y1 > lines - 1) y1 = lines - 1;
            if (x0 > x1 || y0 > y1) continue;
            group_t *G = &gr[gid[i]];
            if (G->pal < 0) G->pal = (o[3] >> 1) & 7;      /* the sprite palette, for a turned picture */
            if (x0 < G->x0) G->x0 = x0;
            if (x1 > G->x1) G->x1 = x1;
            if (y0 < G->y0) G->y0 = y0;
            if (y1 > G->y1) G->y1 = y1;
        }
    }

    /* camera target: the party leader (the entity the game's camera follows,
     * GAME_STATE's leader position), or the middle of the picture */
    float tx = (float)(hofs + 128), ty = (float)(vofs + 112);
    int lx = (int16_t)wram16(GS_LEADER_X), ly = (int16_t)wram16(GS_LEADER_Y);
    if (lx - (hofs + 128) < 200 && lx - (hofs + 128) > -200 && ly - (vofs + 112) < 200 && ly - (vofs + 112) > -200) {
        tx = (float)lx; ty = (float)ly;
    }
    int lead = -1, best = 24 * 24;
    for (int g = 0; g < ng; g++) {
        if (gr[g].x1 < 0) continue;
        int dx = hofs + gr[g].bx - (int)tx, dy = vofs + gr[g].by - (int)ty;
        if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; lead = g; }
    }
    if (lead >= 0) gr[lead].leader = 1;
    v3_lead_half = lead >= 0 ? half_w(&gr[lead]) : 8.0f;
    tframe = g_hw.frame + 1;
    {
        static uint32_t last_sig = 0xFFFFFFFF, last_bump;
        uint32_t sig = ((uint32_t)wram16(WR_TILE_COMBO) | (uint32_t)g_wram[0xB4EF] << 16 | (uint32_t)bg2_on << 24)
                     ^ ((uint32_t)chr1 * 2654435761u) ^ ((uint32_t)chr2 * 40503u);
        if (!w_epoch) w_epoch = 0x80000000u;
        if (sig != last_sig) {                      /* another map: the GPU's walls are built again */
            w_map++;
            if (g_v3_note) {
                char line[96];
                snprintf(line, sizeof line, "3d: map %u (tile set %04X) at tile %d,%d", (unsigned)w_map, wram16(WR_TILE_COMBO), (int)tx >> 3, (int)ty >> 3);
                g_v3_note(line);
            }
        }
        if (sig != last_sig || tframe - last_bump >= 64) { w_epoch++; last_sig = sig; last_bump = tframe; }
        static uint32_t map_since, map_seen;
        if (map_seen != w_map) { map_seen = w_map; map_since = tframe; }
        int fading_in = !liquid_any && tframe - map_since < 240 && (tframe & 15) == 0;   /* (a new map's picture may still be fading in) */
        if (!g_wide_indoors && (w_epoch != liquid_epoch || fading_in)) {   /* (every 64 frames, or another map) */
            liquid_epoch = w_epoch;
            liquid_scan((int)tx >> 3, (int)ty >> 3);
        }
    }
    tw_x0 = ((int)tx >> 3) - TW / 2;
    tw_y0 = ((int)ty >> 3) - TW / 2;
    fig_set = -1;                                  /* painted figures in this tile set? */
    for (int i = 0; i < (int)(sizeof painted / sizeof painted[0]); i++)
        if (painted[i].tileset == wram16(WR_TILESET)) fig_set = i;
    int indoors = g_wide_indoors;
    {   /* A few interiors have stretches the game's sector table marks as
         * outdoors (by the Twoson department store's counters): walked into,
         * the room's darkness turned into sky for a moment. Once indoors,
         * the same map stays indoors until the party is taken somewhere
         * (a door: another map, or a jump), not by a step. */
        static int was_in;
        static uint32_t in_map;
        static float last_x, last_y;
        float jump = (tx > last_x ? tx - last_x : last_x - tx) + (ty > last_y ? ty - last_y : last_y - ty);
        if (indoors) { was_in = 1; in_map = w_map; }
        else if (was_in && w_map == in_map && jump < 48.0f) indoors = 1;
        else was_in = 0;
        last_x = tx; last_y = ty;
    }
    if (indoors) build_room((int)tx >> 3, (int)ty >> 3);
    /* the walls as they are now: the camera keeps out of them */
    w_indoors = indoors;
    wcur = indoors ? tframe : w_epoch;
    int heading_fresh = 0;
    if (g_v3_mode >= 2) {
        /* after a door (the party somewhere else after a dark moment), or
         * when the frontend asks (after a battle, a load): a fresh heading
         * at a right angle, with room for the camera */
        static uint32_t seen_frame;
        static float seen_x, seen_y;
        static int seen;
        float jx = tx - seen_x, jy = ty - seen_y;
        int door = seen && g_hw.frame - seen_frame > 1 && (jx > 64 || jx < -64 || jy > 64 || jy < -64);
        if (door || g_v3_pick_heading) {
            g_v3_yaw = pick_heading(tx, ty, g_wram[GS_LEADER_DIR] & 7);
            g_v3_heading_picked = 1;
            g_v3_pick_heading = 0;
            heading_fresh = 1;
        }
        seen = 1; seen_frame = g_hw.frame; seen_x = tx; seen_y = ty;
    }
    /* characters seen from a turned camera show the side they turn to it */
    float yaw0 = g_v3_mode >= 2 ? g_v3_yaw : 0.0f;
    int yaw8 = (int)(yaw0 / 0.785398163f + 0.5f) & 7;
    int hw = g_v3_hw && g_v3_backend;
    int turn_used = 0;
    int remote_slots = g_nremote < EB_REMOTE_MAX ? g_nremote : EB_REMOTE_MAX;
    if (yaw8 || hw || g_v3_face >= 0 || g_v3_turn_test == 1 || g_v3_turn_test == 2) {
        int k = 0;
        for (int g = 0; g < ng && k < 31 - remote_slots; g++) {
            group_t *G = &gr[g];
            if (G->x1 < 0 || G->pal < 0) continue;
            if (!yaw8 && !hw && !G->leader && !g_v3_turn_test) continue;   /* camera facing north: only Ness may need turning */
            int e = entity_at(hofs + G->bx, vofs + G->by);
            if (e < 0) { if (g_v3_turn_test) V3_DEBUG("nomatch %d,%d box %dx%d\n", hofs + G->bx, vofs + G->by, G->x1 - G->x0 + 1, G->y1 - G->y0 + 1); continue; }
            int bw = G->rx1 - G->rx0 + 1, bh = G->ry1 - G->ry0 + 1;
            if (hw && side_only(e) && e < 32) {
                /* a vehicle with only a side picture (the van, cars): the
                 * GPU draws it as a box, its picture (facing right) on both
                 * long sides, heading the way it drives. Its size is the
                 * sprite's own (not what shows of it in 2D: it may be cut
                 * by the screen's edge or overlap someone), and when its
                 * picture cannot be made this frame the last one is kept,
                 * so it does not flicker back to a flat picture */
                static uint8_t vpic[32][TURN_IMG_MAX];
                static int vpw[32], vph[32];
                static uint32_t vframe[32];
                int vw = wram16(ENT_BYTE_WIDTH + e * 2) / 4, vh = wram16(ENT_TILE_HEIGHT + e * 2) * 8;
                if (vw >= 8 && vh >= 8 && vw * vh <= TURN_IMG_MAX && vw <= 128 && vh <= 128
                    && turned_picture(e, 2, k, vw, vh, g_ppu.reg[0x01], 0)) {
                    memcpy(vpic[e], turn_img[k], (size_t)(vw * vh));
                    vpw[e] = vw; vph[e] = vh; vframe[e] = g_hw.frame;
                } else if (vpw[e] && g_hw.frame - vframe[e] < 120) {
                    memcpy(turn_img[k], vpic[e], (size_t)(vpw[e] * vph[e]));
                    turn_w[k] = vpw[e]; turn_h[k] = vph[e];
                } else continue;
                G->rx0 = G->x0; G->ry0 = G->y0;
                G->rx1 = G->rx0 + turn_w[k] - 1; G->ry1 = G->ry0 + turn_h[k] - 1;
                G->img = k++;
                G->vehicle = 1 + (g_wram[ENT_DIRECTION + e * 2] & 7);
                continue;
            }
            /* first draw it as it faces now: it must come out exactly as the
             * game drew it, or it is left as the game drew it */
            int seen = 0, wrong = 0;
            int posed = turned_picture(e, g_wram[ENT_DIRECTION + e * 2], 31, bw, bh, g_ppu.reg[0x01], 1);
            if (posed)
                for (int y = G->y0; y <= G->y1; y++)
                    for (int x = G->x0; x <= G->x1; x++) {
                        uint8_t o = g_v3_owner[(size_t)y * W + x];
                        if (o == 0xFF || gid[o] != g) continue;
                        /* only where the character shows: behind a fence or a
                         * hedge (the game sends it behind the foreground) the
                         * picture has the foreground there */
                        if (g_v3_layer[(size_t)y * W + x] != 4) continue;
                        seen++;
                        uint8_t c = turn_img[31][(y - G->ry0) * bw + (x - G->rx0)];
                        if (!c || conv[g_ppu.cgram[128 + c] & 0x7FFF] != src[(size_t)y * W + x]) wrong++;
                    }
            /* the game sends a new frame's tiles to VRAM a frame after it
             * picks the frame, so right after a step or a turn the picture on
             * screen is the one before: a character that matched a moment ago
             * (same sprite) is still trusted, or it would flick back to the
             * way it faces on the map */
            int sprite = wram16(0x2CD6 + e * 2);                     /* ENTITY_SPRITE_IDS */
            int ok = posed && seen && !wrong;
            if (g_v3_turn_test == 4 && G->leader) V3_DEBUG("F%u lead e%d %s dir %d anim %d seen %d wrong %d surf %d\n", (unsigned)g_hw.frame, e, ok ? "OK" : "BAD", g_wram[ENT_DIRECTION + e * 2], wram16(ENT_ANIM_FRAME + e * 2), seen, wrong, wram16(ENT_SURFACE + e * 2));
            if (g_v3_turn_test == 6) {
                uint32_t arr = (uint32_t)(g_wram[ENT_GFX_HIGH + e * 2]) << 16 | wram16(ENT_GFX_LOW + e * 2);
                static const uint8_t m8[8] = { 0, 4, 1, 5, 2, 6, 3, 7 };
                uint32_t pn = arr + m8[g_wram[ENT_DIRECTION + e * 2] & 7] * 4;
                (void)pn;
                if (sprite == 208) { V3_DEBUG("all:"); for (int q = 0; q < 16; q++) V3_DEBUG(" %02x%02x", rom8(arr + q * 2 + 1), rom8(arr + q * 2)); V3_DEBUG("\n"); }
                V3_DEBUG("F%u e%d sprite %d ok %d anim %d dir %d shown %04x ptrs %02x%02x %02x%02x\n", (unsigned)g_hw.frame, e, sprite, ok, wram16(ENT_ANIM_FRAME + e * 2), g_wram[ENT_DIRECTION + e * 2], wram16(ENT_SHOWN + e * 2), rom8(pn+1), rom8(pn), rom8(pn+3), rom8(pn+2));
            }
            if (ok) { ok_frame[e] = g_hw.frame; ok_sprite[e] = (uint16_t)sprite; }
            else if (!(ok_frame[e] && g_hw.frame - ok_frame[e] <= 8 && ok_sprite[e] == sprite)) continue;
            int frames = group_frames(sprite);
            if (frames < 8) continue;                                /* no pictures for the other sides */
            if (!yaw8 && !G->leader && !g_v3_turn_test) continue;
            /* the side it shows: its direction on the map less the camera's
             * heading, to the nearest of its eight (or four: cars, vans)
             * pictures; near the middle between two it keeps the one it
             * had, so it does not flick from side to side */
            int n = frames < 16 ? 4 : 8, d;
            if (G->leader && g_v3_face >= 0) {
                d = g_v3_face;                                        /* walking: where the stick points */
                if (n == 4 && (d & 1)) d = (d + 1) & 6;
            } else {
                float q = ((float)g_wram[ENT_DIRECTION + e * 2] * 0.785398163f - yaw0) * (float)n / 6.28318531f;
                while (q < 0) q += (float)n;
                while (q >= (float)n) q -= (float)n;
                int c = (int)(q + 0.5f) % n;
                if (last_side_sprite[e] == sprite && g_hw.frame - last_side_frame[e] <= 2) {
                    int l = last_side[e] / (8 / n);
                    float off = q - (float)l;
                    if (off > n * 0.5f) off -= (float)n;
                    if (off < -n * 0.5f) off += (float)n;
                    if (off < 0.65f && off > -0.65f) c = l;           /* not clearly past the middle: keep it */
                }
                d = c * (8 / n);
            }
            last_side[e] = (uint8_t)d; last_side_sprite[e] = (uint16_t)sprite; last_side_frame[e] = g_hw.frame;
            if (turned_picture(e, d, k, bw, bh, g_ppu.reg[0x01], 0)) {
                if (g_v3_turn_test == 3) V3_DEBUG("turn F%u e%d sprite %d dir %d->%d box %dx%d\n", (unsigned)g_hw.frame, e, wram16(0x2CD6 + e * 2), g_wram[ENT_DIRECTION + e * 2], d, bw, bh);
                G->img = k++;
            }
        }
        g_v3_turned = k;
        turn_used = k;
    }
    /* other players (online play): characters with their own picture from
     * the ROM, showing the side they turn to the camera */
    for (int i = 0; i < remote_slots && ng < MAX_GROUPS && turn_used < 47; i++) {
        if (!g_remote[i].shown) continue;
        float q = ((float)(g_remote[i].dir & 7) * 0.785398163f - yaw0) * 8.0f / 6.28318531f;
        while (q < 0) q += 8.0f;
        while (q >= 8.0f) q -= 8.0f;
        int d = (int)(q + 0.5f) & 7;
        const uint8_t *pix;
        int w, h, ax, ay, mnx, mny;
        if (!remote_for_3d(i, d, &pix, &w, &h, &ax, &ay, &mnx, &mny) || w * h > TURN_IMG_MAX) continue;
        group_t *G = &gr[ng];
        memset(G, 0, sizeof *G);
        G->bx = ax; G->by = ay;
        G->rx0 = ax + mnx + M; G->ry0 = ay + mny - 2;           /* as the game's own sprites: OAM's line, less one */
        G->rx1 = G->rx0 + w - 1; G->ry1 = G->ry0 + h - 1;
        G->x0 = G->rx0 < 0 ? 0 : G->rx0; G->y0 = G->ry0 < 0 ? 0 : G->ry0;
        G->x1 = G->rx1 > W - 1 ? W - 1 : G->rx1; G->y1 = G->ry1 > lines - 1 ? lines - 1 : G->ry1;
        if (G->x0 > G->x1 || G->y0 > G->y1) continue;           /* not on the 2D screen: like everyone else, not shown */
        memcpy(turn_img[turn_used], pix, (size_t)(w * h));
        turn_w[turn_used] = w; turn_h[turn_used] = h;
        G->img = turn_used++;
        G->remote = i + 1;
        ng++;
    }
    g_v3_leader_x = (int)tx; g_v3_leader_y = (int)ty; g_v3_have_leader = lead >= 0;

    PROF(0);
    float yaw = g_v3_mode >= 2 ? g_v3_yaw : 0.0f;
    float fx = v3_sin(yaw), fy = -v3_cos(yaw);        /* forward on the ground */
    float rx = v3_cos(yaw), ry = v3_sin(yaw);         /* right */
    /* this frame's camera: the mode's, brought in front of any wall */
    static camera_t cam_now;
    cam_now = cams[g_v3_mode];
    const camera_t *cm = &cam_now;
    v3_hide_leader = g_v3_mode == 3;
    float eyex = tx, eyey = ty;                       /* where the camera looks from (first person) */
    float near3 = CAM_NEAR;                           /* third person: the near plane */
    if (g_v3_mode == 2) {
        /* in at once when a wall comes between, out again gently. With
         * less room than CAM_MIN (Ness's back to a wall, a narrow path in
         * the woods) the camera stays at CAM_MIN in the wall, and what is
         * between it and Ness is left out, as it always was */
        static float cam_d = -1.0f;
        static uint32_t cam_frame;
        float want = cams[2].back, room = cam_free(tx, ty, fx, fy, want, cams[2].height);
        if (room < CAM_MIN) room = CAM_MIN;
        if (cam_d < 0 || g_hw.frame - cam_frame > 2 || heading_fresh || room < cam_d) cam_d = room;
        else if (room > cam_d) {
            float step = (room - cam_d) * 0.12f;
            if (step < 0.5f) step = 0.5f;
            if (step > 4.0f) step = 4.0f;
            cam_d = cam_d + step > room ? room : cam_d + step;
        }
        cam_frame = g_hw.frame;
        cam_now.back = cam_d;
        cam_now.height = CAM_MID + (cams[2].height - CAM_MID) * cam_d / want;   /* on the same line */
        if (cam_free(tx, ty, fx, fy, cam_d, cam_now.height) < cam_d - 0.5f) near3 = cam_d - 6.0f;   /* in a wall */
        {   /* the log: when the camera comes in for a wall, or is in one */
            static int last_state = -1;
            int state = near3 > CAM_NEAR ? 2 : cam_d < want - 0.5f ? 1 : 0;
            if (state != last_state && g_v3_note) {
                char line[160];
                snprintf(line, sizeof line, "3d: camera %s: %.0f behind (room %.0f), heading %.0f, wall tile %d,%d (height %d, run %d), Ness at %.0f,%.0f",
                         state == 2 ? "in a wall" : state == 1 ? "in front of a wall" : "free", cam_d, room, yaw * 57.2958f,
                         stop_tx, stop_ty, stop_h, stop_run, tx, ty);
                g_v3_note(line);
            }
            last_state = state;
        }
    } else if (g_v3_mode == 3) {
        /* first person: the eye at the back of Ness's head, and a step
         * further back from a wall right in front; never inside a wall
         * behind him */
        float ahead = eye_free(tx, ty, fx, fy, FP_ROOM, cams[3].height);
        float back = FP_BACK + (ahead < FP_ROOM ? FP_ROOM - ahead : 0.0f);
        while (back > 0 && wall_near(tx - fx * back, ty - fy * back, cams[3].height - CAM_OVER, 0)) back -= 2.0f;
        if (back > 0) { eyex = tx - fx * back; eyey = ty - fy * back; }
    }
    g_v3_cam_back = cm->back;
    float soft_cut = g_v3_mode == 2 ? cm->back - 6.0f : 0.0f;   /* third person: small walls nearer are not drawn */
    float pitch = cm->pitch + (g_v3_mode >= 2 ? g_v3_pitch : 0.0f);
    float cp = v3_cos(pitch), spch = v3_sin(pitch);
    float camx = eyex - fx * cm->back, camy = eyey - fy * cm->back, H = cm->height;
    v3_lead_d = cm->back > 16.0f ? cm->back : 16.0f; v3_lead_side = 0.0f;
    v3_in_wall = g_v3_mode == 2 && near3 > CAM_NEAR;
    {   /* where Ness is drawn: his feet. A frame with no sprites (the
         * game's own flicker): from where the game has him, with the last
         * feet seen */
        static int lead_foot = 8;
        float lx = tx - camx, ly = ty + (float)lead_foot - camy;
        if (lead >= 0) {
            lead_foot = g_foot(&gr[lead]);
            lx = (float)(hofs + gr[lead].bx) - camx; ly = (float)(vofs + gr[lead].by + lead_foot) - camy;
        }
        float d = lx * fx + ly * fy;
        if (d > 16.0f && d < cm->back + 40.0f) { v3_lead_d = d; v3_lead_side = lx * rx + ly * ry; }
    }
    float F = cm->focal, cx = W / 2.0f, cy = cm->cy;

    /* haze by distance ahead of the camera, so it meets the ground in a
     * straight line; the map reaches 512 pixels each way */
    const float D0 = indoors ? 300.0f : 260.0f, D1 = indoors ? 320.0f : 470.0f;
    /* name tags over other players: the top middle of each one's picture */
    for (int g = 0; g < ng; g++) {
        group_t *G = &gr[g];
        if (!G->remote) continue;
        float px = (float)(hofs + G->bx) - camx, py = (float)(vofs + G->by + g_foot(G)) - camy;
        float a = px * fx + py * fy, b = px * rx + py * ry;
        float zc = a * cp + H * spch, yc = a * spch - H * cp;
        if (zc < 8.0f || a < 4.0f || a >= D1) continue;
        if (g_v3_mode == 2 && a < cm->back * 0.5f && covers_ness(a, b, half_w(G))) continue;
        if (g_v3_mode == 3 && a < FP_NEAR) continue;
        float sc = F / zc, sx = cx + b * sc, sy = cy - yc * sc;
        eb_remote_tag_t *t = &g_remote_tag[G->remote - 1];
        t->drawn = 1;
        t->x = (int)(sx + (float)((G->rx0 + G->rx1 + 1) / 2 - (G->bx + M)) * sc);
        t->y = (int)(sy + (float)(G->ry0 - G->by - g_foot(G)) * sc) - 1;
    }
    g_remote_tags_3d = 1;
    int dark = indoors;
    {   /* a dark place (night, a house without the indoor flag: the Twoson
         * department store is one): a quarter of the 2D picture black. Once
         * dark, it stays dark on the same map while any of it is black, so
         * walking up to a counter (less darkness on screen) doesn't turn
         * the room's darkness into sky */
        static int was_dark;
        static uint32_t dark_map;
        int black = 0, n = 0;
        if (g_ppu_map_skipped)                       /* (the map only on every eighth line: those) */
            for (int r = 7; r < lines; r += 8)
                for (int x = r % 7; x < W; x += 7, n++) black += src[(size_t)r * W + x] == 0;
        else
            for (int i = 0; i < W * lines; i += 7, n++) black += src[i] == 0;
        int now = black * 4 > n || (was_dark && dark_map == w_map && black * 20 > n);
        if (!dark) dark = now;
        was_dark = now; dark_map = w_map;
    }
    /* daylight haze: a pale sky blue; at night or in the dark: black */
    uint16_t fog = dark ? 0 : conv[(31 << 10) | (26 << 5) | 21];
    uint16_t sky_top = dark ? 0 : conv[(28 << 10) | (17 << 5) | 10];

    /* ground the game has no tiles in VRAM for (another tile set, the
     * world's edge): the picture's average ground colour, a little muted */
    uint16_t land = fog;
    if (!dark) {
        int r = 0, g = 0, b = 0, n = 0;
        for (int i = 0; i < W * lines; i += 13) {
            if (g_v3_layer[i] > 1) continue;
            uint16_t c = src[i];
            r += c >> 11; g += (c >> 5) & 63; b += c & 31; n++;
        }
        if (n > 50) land = mix565((uint16_t)((r / n) << 11 | (g / n) << 5 | (b / n)), fog, 200);
    }
    /* this frame's palette, as screen colours */
    uint16_t pal[256];
    for (int i = 0; i < 256; i++) pal[i] = conv[g_ppu.cgram[i] & 0x7FFF];
    if (g_v3_hw && g_v3_backend) {
        /* the graphics chip draws the world; here only what stays on top */
        w_indoors = indoors;
        wcur = indoors ? tframe : w_epoch;
        /* colours at full brightness: fades dim the GPU's whole picture
         * instead (so a fade does not rewrite the map's texture) */
        const uint16_t *c15 = ppu_conv(15);
        static uint16_t pal15[256];
        for (int i = 0; i < 256; i++) pal15[i] = c15[g_ppu.cgram[i] & 0x7FFF];
        uint16_t fog15 = dark ? 0 : c15[(31 << 10) | (26 << 5) | 21], sky15 = dark ? 0 : c15[(28 << 10) | (17 << 5) | 10];
        scene_in in = { M, W, lines, hofs, vofs, indoors, dark,
                        camx, camy, H, F, cx, cy, fx, fy, rx, ry, cp, spch,
                        g_v3_mode == 2 ? near3 : 1.0f, indoors ? 300.0f : 380.0f, indoors ? 320.0f : 490.0f,
                        fog15, sky15, fog15, pal15, src, gr, ng, gid, cm, soft_cut };
        scene_build(&in);
        for (int i = 0; i < W * lines; i++) g_v3_frame[i] = V3_SEE_THROUGH;
        for (int y = 0; y < lines; y++) {
            if (!g_v3_rowtop[y]) continue;
            const uint8_t *lay = g_v3_layer + (size_t)y * W, *own = g_v3_owner + (size_t)y * W;
            const uint16_t *srow = src + (size_t)y * W;
            uint16_t *out = g_v3_frame + (size_t)y * W;
            for (int x = 0; x < W; x++) {
                uint8_t l = lay[x];
                if (l == 2 || (l == 4 && gid[own[x]] < 0 && FLAT_OK(own[x]))) out[x] = srow[x] == V3_SEE_THROUGH ? 0 : srow[x];
            }
        }
        g_v3_ready = g_v3_scene.ready;
        PROF(1);
#ifdef V3_PROFILE
        g_v3_prof[7] += 1;
#endif
        return;
    }
    /* ground, row by row */
    float horizon = cy - F * spch / cp;
    gc = (ground_ctx){ camx, camy, fx, fy, rx, ry, cp, spch, H, F, cx, W, indoors, dark ? 0 : land, pal };
    g_cy = cy;
    static uint16_t ss[3][PPU_WIDE_MAX];
    for (int y = 0; y < lines; y++) {
        uint16_t *out = g_v3_frame + (size_t)y * W;
        float t, dist;
        ground_ray(y + 0.0f, &t, &dist);
        if (dist >= D1) {                               /* haze, then a dark sky above */
            int k = (int)(horizon - y);
            uint16_t sky = k <= 0 ? fog : k >= 90 ? sky_top : mix565(fog, sky_top, (90 - k) * 256 / 90);
            for (int x = 0; x < W; x++) out[x] = sky;
            continue;
        }
        int haze = dist > D0 ? (int)(256.0f * (D1 - dist) / (D1 - D0)) : 256;
        ground_row(out, y + 0.0f, 0.0f);
        if (g_v3_smooth && t > F * 1.15f) {
            /* far away a screen pixel covers several map pixels: a second
             * sample half a pixel across and down, the two averaged, so the
             * ground does not shimmer */
            ground_row(ss[0], y + 0.5f, 0.5f);
            uint16_t *o2 = ss[0];
            for (int x = 0; x < W; x++) {
                uint32_t a = (out[x] | (uint32_t)out[x] << 16) & 0x07E0F81Fu, b2 = (o2[x] | (uint32_t)o2[x] << 16) & 0x07E0F81Fu;
                uint32_t m = ((a + b2) >> 1) & 0x07E0F81Fu;
                out[x] = (uint16_t)(m | m >> 16);
            }
        }
        if (haze < 256)
            for (int x = 0; x < W; x++) out[x] = mix565(out[x], fog, haze);
    }

    PROF(1);
    /* first and third person: the solid places stand up (see wall_at) */
    static uint16_t zw[PPU_WIDE_MAX * 224];          /* distance of the wall drawn at a pixel */
#ifdef V3_NOWALLS
    int walls = 0;
#else
    int walls = g_v3_mode == 3 || g_v3_mode == 2;
#endif
    if (walls) {
        w_indoors = indoors;
        wcur = indoors ? tframe : w_epoch;
        float cut = g_v3_mode == 2 ? near3 : 0.0f;
        memset(zw, 0xFF, sizeof zw[0] * (size_t)W * (size_t)lines);
        uint16_t blank = dark ? 0 : land;
        /* per row: height change per unit ahead along the row's ray (rm),
         * and distance ahead per unit of drop (rk, 0: the ray goes up) */
        static float rm[224], rk[224];
        static int32_t rmq[224];                       /* rm in 4096ths */
        for (int r = 0; r < lines; r++) {
            float vy = (r + 0.5f - cy) / F;
            float dz = -spch - vy * cp, al = cp - vy * spch;
            rm[r] = dz / al;
            rk[r] = dz < -0.0005f ? al / -dz : 0;
            float q = rm[r] * 4096.0f;
            rmq[r] = q > 2e5f ? 200000 : q < -2e5f ? -200000 : (int32_t)q;
        }
        int Hi = (int)H;
        static int32_t rkq[224];                       /* rk in 16ths, 0: the ray goes up */
        for (int r = 0; r < lines; r++) {
            float q = rk[r] * 16.0f;
            rkq[r] = rk[r] == 0 ? 0 : q > 1e6f ? 1000000 : (int32_t)q < 1 ? 1 : (int32_t)q;
        }
        int32_t camxq = (int32_t)(camx * 65536.0f), camyq = (int32_t)(camy * 65536.0f);
        int32_t D0q = (int32_t)(D0 * 16.0f), D1q = (int32_t)(D1 * 16.0f);
        /* the palette darkened for side and back faces */
        static uint16_t pal_side[256], pal_back[256];
        for (int i = 0; i < 256; i++) { pal_side[i] = mix565(pal[i], 0, 200); pal_back[i] = mix565(pal[i], 0, 224); }
        for (int x = 0; x < W; x++) {
            float kx = (x + 0.5f - cx) / F;
            float gxd = fx + kx * cp * rx, gyd = fy + kx * cp * ry;   /* ground under this column, per unit ahead */
            int32_t gxdq = (int32_t)(gxd * 4096.0f), gydq = (int32_t)(gyd * 4096.0f);
            int tx0 = ifloor(camx / 8.0f), ty0 = ifloor(camy / 8.0f);
            int stx = gxd > 0 ? 1 : -1, sty = gyd > 0 ? 1 : -1;
            float adx = gxd < 0 ? -gxd : gxd, ady = gyd < 0 ? -gyd : gyd;
            float tdx = adx > 1e-6f ? 8.0f / adx : 1e30f, tdy = ady > 1e-6f ? 8.0f / ady : 1e30f;
            float tmx = adx > 1e-6f ? ((gxd > 0 ? (tx0 + 1) * 8.0f - camx : camx - tx0 * 8.0f) / adx) : 1e30f;
            float tmy = ady > 1e-6f ? ((gyd > 0 ? (ty0 + 1) * 8.0f - camy : camy - ty0 * 8.0f) / ady) : 1e30f;
            int ctx3 = tx0, cty3 = ty0, bot;
            int hcur = cut > 0 ? 0 : wall_at(ctx3, cty3, &bot);
            int inside = hcur > 0;                     /* the camera in a wall (never while walking): ignore it */
            int yb = lines;                            /* rows from here down are drawn */
            float a = 0;
            for (int steps = 0; steps < 200 && yb > 0; steps++) {
                int side = tmx < tmy;                  /* 1: crossing a vertical (x) tile edge */
                float an = side ? tmx : tmy;
                /* the top of the tile being left, between a and an */
                if (hcur > 0 && !inside && H > hcur && an > 0.5f) {
                    float zs = H - hcur;
                    float yf = cy - (an * spch - zs * cp) * F / (an * cp + zs * spch);  /* far edge row */
                    int r0 = (int)yf; if (r0 < 0) r0 = 0;
                    /* in whole numbers (16ths of a pixel), as the faces */
                    int32_t zsi = Hi - hcur, aq = (int32_t)(a * 16.0f), anq = (int32_t)(an * 16.0f);
                    for (int r = yb - 1; r >= r0; r--) {
                        if (!rkq[r]) break;
                        int32_t arq = zsi * rkq[r];
                        if (arq > anq) break;
                        if (arq < aq) continue;
                        int wx = (camxq + arq * gxdq) >> 16, wy = ((camyq + arq * gydq) >> 16) - hcur;
                        const uint8_t *tp = tile_pixels(wx >> 3, wy >> 3);
                        uint16_t c = tp ? pal[tp[(wy & 7) * 8 + (wx & 7)]] : blank;
                        if (arq > D0q) c = mix565(c, fog, arq >= D1q ? 0 : (D1q - arq) * 256 / (D1q - D0q));
                        int pi = r * W + x;
                        if (zw[pi] < (uint16_t)(arq >> 4)) { yb = r; continue; }   /* (a nearer card) */
                        g_v3_frame[pi] = c; zw[pi] = (uint16_t)(arq >> 4);
                        yb = r;
                    }
                }
                if (an >= D1) break;
                a = an;
                /* everything beyond is hidden: even the tallest wall there would
                 * end below the rows already drawn */
                if ((steps & 3) == 3) {
                    float zs = H - WALL_MAX, den = a * cp + zs * spch;
                    if (den > 1.0f && cy - (a * spch - zs * cp) * F / den >= yb) break;
                }
                if (side) { ctx3 += stx; tmx += tdx; } else { cty3 += sty; tmy += tdy; }
                int hn = wall_at(ctx3, cty3, &bot);
                if (a < cut) hn = 0;                   /* (right at the camera) */
                if (fig_set >= 0 && a >= cut) {
                    /* a painted figure is a card standing at its bottom
                     * tile's south edge: drawn when the ray crosses that edge,
                     * either way; otherwise the ground */
                    if (hn && wfig[slot(ctx3, cty3)]) hn = 0;
                    int north = sty < 0 ? cty3 : cty3 - 1, nb;
                    if (!side && a > 1.0f && wall_at(ctx3, north, &nb) > 0 && wfig[slot(ctx3, north)] && nb == north) {
                        float ybot = cy - (a * spch - H * cp) * F / (a * cp + H * spch);
                        float ytop = cy - (a * spch - (H - FIG_H) * cp) * F / (a * cp + (H - FIG_H) * spch);
                        int r1 = (int)ybot; if (r1 > yb - 1) r1 = yb - 1;
                        int r0 = (int)ytop; if (r0 < 0) r0 = 0;
                        int base = north * 8 + 7, ux = ifloor(camx + a * gxd), uc = ux >> 3, ui = ux & 7;
                        int hz = haze_k(a, D0, D1), last_ty = 1 << 30;
                        unsigned fm = painted[fig_set].floor;
                        const uint8_t *tp = NULL;
                        const uint16_t *fp = sty > 0 ? pal_back : pal;   /* (from behind: a little darker) */
                        int32_t aq = (int32_t)(a * 16.0f);
                        uint16_t za = (uint16_t)(aq >> 4);
                        uint16_t *fo = g_v3_frame + (size_t)r1 * W + x, *zo = zw + (size_t)r1 * W + x;
                        for (int r = r1; r >= r0; r--, fo -= W, zo -= W) {
                            int zi = Hi + ((aq * rmq[r]) >> 16);
                            if (zi < 0) zi = 0;
                            if (zi >= FIG_H) zi = FIG_H - 1;
                            int wy = base - zi;
                            if ((wy >> 3) != last_ty) { last_ty = wy >> 3; tp = tile_pixels(uc, last_ty); }
                            int ci = tp ? tp[(wy & 7) * 8 + ui] : -1;
                            if (ci < 0 || ((fm >> (ci & 15)) & 1)) continue;   /* the floor around it: see through */
                            if (*zo <= za) continue;                     /* (a nearer card) */
                            uint16_t c = fp[ci];
                            if (hz < 256) c = mix565(c, fog, hz);
                            *fo = c; *zo = za;
                        }
                        /* (yb stays: what is behind shows between its edges) */
                    }
                }
                if (hn && soft_cut > 0 && a < v3_lead_d + 8.0f && (v3_in_wall || wrun[slot(ctx3, cty3)] < HARD_RUN)) {   /* third person: small walls covering Ness (and any, from in a building) */
                    float ox = (float)(ctx3 * 8 + 4) - camx, oy = (float)(cty3 * 8 + 4) - camy, oa = ox * fx + oy * fy;
                    if (oa + TILE_HALF < v3_lead_d - 1.0f && covers_ness(oa, ox * rx + oy * ry, TILE_HALF)
                        && reaches_up((float)hn, oa + TILE_HALF, H)) hn = 0;
                }
                if (inside) { if (hn == 0) inside = 0; hcur = hn; continue; }
                if (hn > hcur && a > 1.0f) {
                    /* a face: rows from the ground (or the lower top) up to hn */
                    float zsb = H, zst = H - hn;
                    float ybot = cy - (a * spch - zsb * cp) * F / (a * cp + zsb * spch);
                    float ytop = cy - (a * spch - zst * cp) * F / (a * cp + zst * spch);
                    int r1 = (int)ybot; if (r1 > yb - 1) r1 = yb - 1;
                    int r0 = (int)ytop; if (r0 < 0) r0 = 0;
                    /* the art column. A front (south) or back face shows the art
                     * above that spot; a side face shows a slice of the front
                     * art next to its corner, a little darker, so the art is not
                     * smeared along it */
                    int base = bot * 8 + 7, ux, shade = 256;
                    if (side) {
                        int edge = stx > 0 ? ctx3 * 8 : ctx3 * 8 + 7;
                        int d = base - ifloor(camy + a * gyd);       /* distance from the front */
                        if (d < 0) d = 0;
                        d &= 15;
                        ux = stx > 0 ? edge + d : edge - d;
                        shade = 200;
                    } else {
                        ux = ifloor(camx + a * gxd);
                        if (sty > 0) shade = 224;                     /* a back face */
                    }
                    int hz = haze_k(a, D0, D1);
                    int last_ty = 1 << 30, uc = ux >> 3, ui = ux & 7;
                    const uint8_t *tp = NULL;
                    int key = ground_key(uc, bot + 1);
                    /* the wall's height at each row, in whole numbers: no
                     * float work per pixel (slow on the Wii U's CPU) */
                    int32_t aq = (int32_t)(a * 16.0f);
                    const uint16_t *fp = shade == 256 ? pal : shade == 224 ? pal_back : pal_side;
                    uint16_t za = (uint16_t)(aq >> 4), fc = shade == 256 ? blank : mix565(blank, 0, shade);
                    uint16_t *fo = g_v3_frame + (size_t)r1 * W + x, *zo = zw + (size_t)r1 * W + x;
                    for (int r = r1; r >= r0; r--, fo -= W, zo -= W) {
                        int zi = Hi + ((aq * rmq[r]) >> 16);
                        if (zi < 0) zi = 0;
                        if (zi >= hn) zi = hn - 1;
                        int wy = base - zi;
                        if ((wy >> 3) != last_ty) { last_ty = wy >> 3; tp = tile_pixels(uc, last_ty); }
                        int ci = tp ? tp[(wy & 7) * 8 + ui] : -2;
                        if (ci == key) continue;                  /* the ground around it: see through */
                        if (*zo < za) continue;                   /* (a nearer card) */
                        uint16_t c = ci >= 0 ? fp[ci] : fc;
                        if (hz < 256) c = mix565(c, fog, hz);
                        *fo = c; *zo = za;
                    }
                    if (r0 < yb) yb = r0;
                }
                hcur = hn;
            }
        }
    }

    PROF(2);
    /* billboards, far to near */
    int order[MAX_GROUPS], n = 0;
    for (int g = 0; g < ng; g++) {
        group_t *G = &gr[g];
        if (G->x1 < 0) continue;
        if (v3_hide_leader && G->leader) continue;      /* first person: not yourself */
        if (!person_in_room((float)(hofs + G->bx), (float)(vofs + G->by + g_foot(G)))) continue;
        float px = (float)(hofs + G->bx) - camx, py = (float)(vofs + G->by + g_foot(G)) - camy;
        float a = px * fx + py * fy, b = px * rx + py * ry;
        float zc = a * cp + H * spch, yc = a * spch - H * cp;
        if (zc < 8.0f || a >= D1) continue;
        if (g_v3_mode == 3 && a < FP_NEAR) continue;    /* first person: someone right in your face would fill the view */
        if (g_v3_mode == 2 && a < cm->back * 0.5f && covers_ness(a, b, half_w(G))) continue;   /* third person: nobody covering Ness */
        if (g_v3_mode == 3 && party_follower(hofs + G->bx, vofs + G->by)) continue;   /* first person: the party walks behind you */
        G->depth = zc;
        G->ahead = a;
        G->scale = F / zc;
        G->sx = cx + b * G->scale;
        G->sy = cy - yc * G->scale;
        order[n++] = g;
    }
    /* soft shadows on the ground under each character */
    if (g_v3_shadows) {
        for (int k = 0; k < n; k++) {
            group_t *G = &gr[order[k]];
            float rw = (G->x1 - G->x0 + 1) * 0.46f;      /* about half the sprite's width */
            if (rw < 3.0f) continue;
            float zc = G->depth;
            float hx = rw * G->scale, hy = rw * F * H / (zc * zc);   /* a ground circle seen from the camera */
            if (hx < 1.0f || hy < 0.5f) continue;
            int x0 = ifloor(G->sx - hx), x1 = iceil(G->sx + hx), y0 = ifloor(G->sy - hy), y1 = iceil(G->sy + hy);
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 > W - 1) x1 = W - 1;
            if (y1 > lines - 1) y1 = lines - 1;
            uint16_t za = (uint16_t)(G->ahead > 0 ? G->ahead : 0);
            for (int y = y0; y <= y1; y++) {
                float dy = (y + 0.5f - G->sy) / hy;
                for (int x = x0; x <= x1; x++) {
                    float dx = (x + 0.5f - G->sx) / hx, d2 = dx * dx + dy * dy;
                    if (d2 >= 1.0f) continue;
                    int pi = y * W + x;
                    if (walls && zw[pi] < za) continue;   /* a wall in front */
                    int keep = 256 - (int)(150.0f * (1.0f - d2));   /* darkest in the middle */
                    g_v3_frame[pi] = mix565(g_v3_frame[pi], 0, keep);
                }
            }
        }
    }
    PROF(3);
    for (int i = 1; i < n; i++)                         /* insertion sort, far first */
        for (int j = i; j > 0 && gr[order[j]].depth > gr[order[j - 1]].depth; j--) { int t2 = order[j]; order[j] = order[j - 1]; order[j - 1] = t2; }
    for (int k = 0; k < n; k++) {
        group_t *G = &gr[order[k]];
        float s = G->scale;
        int ax = G->bx + M, ay = G->by + g_foot(G);     /* the feet on the ground */
        int dx0 = ifloor(G->sx + (G->x0 - ax) * s), dx1 = iceil(G->sx + (G->x1 + 1 - ax) * s);
        int dy0 = ifloor(G->sy + (G->y0 - ay) * s), dy1 = iceil(G->sy + (G->y1 + 1 - ay) * s);
        if (dx0 < 0) dx0 = 0;
        if (dy0 < 0) dy0 = 0;
        if (dx1 > W) dx1 = W;
        if (dy1 > lines) dy1 = lines;
        /* source steps in 16.16 */
        int32_t inv = (int32_t)(65536.0f / s);
        int32_t sx0 = (int32_t)(((float)dx0 + 0.5f - G->sx) / s * 65536.0f) + ax * 65536;
        for (int y = dy0; y < dy1; y++) {
            int syy = ay + ifloor((y + 0.5f - G->sy) / s);
            if (syy < G->y0 || syy > G->y1) continue;
            const uint8_t *own = g_v3_owner + (size_t)syy * W;
            const uint16_t *srow = src + (size_t)syy * W;
            const uint8_t *slay = g_v3_layer + (size_t)syy * W, *sobj = g_v3_objc + (size_t)syy * W;
            uint16_t *out = g_v3_frame + (size_t)y * W;
            const uint16_t *zrow = zw + (size_t)y * W;
            uint16_t za = (uint16_t)(G->ahead > 0 ? G->ahead : 0);
            int32_t sxx = sx0;
            if (G->img >= 0) {                          /* turned: its picture from the ROM */
                int iw = turn_w[G->img];
                int v = syy - G->ry0;
                if (v < 0 || v >= turn_h[G->img]) continue;
                const uint8_t *img = turn_img[G->img] + (size_t)v * iw;
                const uint16_t *pp = pal + 128;
                for (int x = dx0; x < dx1; x++, sxx += inv) {
                    int ix = sxx >> 16;
                    if (ix < G->x0 || ix > G->x1) continue;
                    int u = ix - G->rx0;
                    if (u < 0 || u >= iw) continue;
                    uint8_t c = img[u];
                    if (!c) continue;
                    if (walls && zrow[x] < za) continue;
                    out[x] = pp[c];
                }
                continue;
            }
            for (int x = dx0; x < dx1; x++, sxx += inv) {
                int ix = sxx >> 16;
                if (ix < G->x0 || ix > G->x1) continue;
                uint8_t o = own[ix];
                if (o == 0xFF || gid[o] != order[k]) continue;
                if (walls && zrow[x] < za) continue;   /* behind a wall */
                out[x] = slay[ix] == 2 ? pal[sobj[ix]] : srow[ix];   /* (under a window: the sprite's own colour) */
            }
        }
    }

    PROF(4);
    /* on top, where they were: windows and text (BG3), other sprites */
    for (int y = 0; y < lines; y++) {
        if (!g_v3_rowtop[y]) continue;                  /* nothing but ground and characters on this row */
        const uint8_t *lay = g_v3_layer + (size_t)y * W, *own = g_v3_owner + (size_t)y * W;
        const uint16_t *srow = src + (size_t)y * W;
        uint16_t *out = g_v3_frame + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            uint8_t l = lay[x];
            if (l == 2 || (l == 4 && gid[own[x]] < 0 && FLAT_OK(own[x]))) out[x] = srow[x];
        }
    }
    /* colour effects (the battle swirls, fades, tints): over the 3D picture */
    for (int y = 0; y < lines; y++) {
        if (!g_v3_fxrow[y]) continue;
        const uint32_t *f = g_v3_fx + (size_t)y * W;
        uint16_t *out = g_v3_frame + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            uint32_t e = f[x];
            if (!e) continue;
            if (V3_FX_IS_EXACT(e)) {                                   /* the game's fixed colour, added or subtracted */
                uint16_t o = out[x];
                int r = (o >> 11) << 3 | (o >> 13), g = ((o >> 5) & 63) << 2 | ((o >> 9) & 3), b = (o & 31) << 3 | ((o >> 2) & 7);
                r = fx_exact8(r, (int)(e >> 24), e); g = fx_exact8(g, (int)(e >> 16) & 255, e); b = fx_exact8(b, (int)(e >> 8) & 255, e);
                out[x] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
                continue;
            }
            int a = (int)(e & 255) >> 3;                               /* 0..31 */
            uint16_t col = (uint16_t)(((e >> 27) & 31) << 11 | ((e >> 18) & 63) << 5 | ((e >> 11) & 31));
            out[x] = mix565(out[x], col, (32 - a) * 8);
        }
    }
    PROF(5);
#ifdef V3_PROFILE
    g_v3_prof[7] += 1;
#endif
    g_v3_ready = 1;
}

void view3d_frame_end(int M, int lines)
{
    g_v3_ready = 0;
    if (!g_v3_capture) return;
    if (g_ppu.reg[0x00] & 0x80) return;                         /* screen off */
    if (g_v3_math) return;                                      /* swirl, flashes: 2D this frame */
    {
        /* every colour the same (the flash of a win with no battle, a black
         * moment): the picture is that one colour, as the 2D one is, and
         * nothing is kept of it (walls and ground made in it would stay
         * striped in red, green, blue or black for a while after) */
        uint16_t c0 = g_ppu.cgram[0] & 0x7FFF;
        int i = 1;
        while (i < 256 && (g_ppu.cgram[i] & 0x7FFF) == c0) i++;
        if (i == 256) return;
    }
    uint64_t c0 = g_v3_clock ? g_v3_clock() : 0;
    overworld(M, lines);
    if (g_v3_clock) g_v3_ticks += g_v3_clock() - c0;
    if (g_v3_ready)                                             /* the last line, never drawn */
        memset(g_v3_frame + (size_t)lines * (256 + 2 * M), 0, (size_t)(256 + 2 * M) * 2);
}
