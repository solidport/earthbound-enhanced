/* 3D view (milestone M4): a tilted 2.5D picture of the same game.
 *
 * Nothing about the game changes. Each frame the normal picture is drawn
 * as always (it is still what the GamePad mirror, fades and the 2D view
 * use); while the player walks around the overworld, and in battles if
 * asked, a second picture is made from the same frame:
 *
 *  - The ground: the map itself (BG1 and BG2, the layer over the player),
 *    read tile by tile from the game's own map cache around the camera
 *    (the same data the widescreen sides use), laid out as a plane and seen
 *    through a camera: tilted overhead, third person or first person.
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

#include <string.h>

int g_v3_mode;                 /* 0 off, 1 tilted overhead, 2 third person, 3 first person */
int g_v3_battle;               /* battles: tilt the background */
float g_v3_yaw;                /* camera heading, radians, 0 = north (third and first person) */
int g_v3_capture;              /* this frame records layers and sprite owners */
int g_v3_math;                 /* this frame used windows or colour maths */
int g_v3_ready;                /* g_v3_frame holds this frame's 3D picture */
int g_v3_leader_x, g_v3_leader_y, g_v3_have_leader;   /* last camera target (world), for the frontend */
uint8_t g_v3_layer[PPU_WIDE_MAX * 224];
uint8_t g_v3_owner[PPU_WIDE_MAX * 224];
uint16_t g_v3_frame[PPU_WIDE_MAX * 224];

extern int g_wide_battle;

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

void view3d_frame_start(void)
{
    g_v3_capture = g_v3_mode && (g_wide_overworld || (g_v3_battle && g_wide_battle));
    g_v3_math = 0;
}

/* -------------------------------------------------------------- ground */
extern const uint16_t *ppu_conv(int bright);
uint16_t wide_map_entry(int bg, int tx, int ty);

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
 * needed. A window of TW x TW tiles. */
#define TW 64
static const uint8_t *tptr[TW * TW];
static uint32_t tstamp[TW * TW];
static int tw_x0, tw_y0;                  /* world tile at the window's corner */
static uint32_t tframe;

static const uint8_t *tile_pixels(int tx, int ty)
{
    int i = tx - tw_x0, j = ty - tw_y0;
    if ((unsigned)i >= TW || (unsigned)j >= TW) return NULL;
    int n = j * TW + i;
    if (tstamp[n] != tframe) {
        tptr[n] = decoded(wide_map_entry(0, tx, ty), bg2_on ? wide_map_entry(1, tx, ty) : 0);
        tstamp[n] = tframe;
    }
    return tptr[n];
}

static int tile_blank(const uint8_t *p)
{
    for (int k = 0; k < 64; k++) if (p[k] && (g_ppu.cgram[p[k]] & 0x7FFF)) return 0;
    return 1;
}

/* -------------------------------------------------------------- rooms */
/* Indoors: tiles reachable from the camera's tile without crossing a wholly
 * blank tile (inside the tile window). Worked out again when the camera
 * moves to another tile, or every 16 frames (doors open, rooms light up). */
static uint8_t room[TW * TW];             /* 1 = part of the room */

static void build_room(int ctx, int cty)
{
    static uint16_t stack[TW * TW];
    static int last_x = -99999, last_y, last_frame;
    if (ctx == last_x && cty == last_y && tframe - (uint32_t)last_frame < 16) return;
    last_x = ctx; last_y = cty; last_frame = (int)tframe;
    static uint8_t tblank[TW * TW];
    memset(room, 0, sizeof room);
    for (int j = 0; j < TW; j++)
        for (int i = 0; i < TW; i++) tblank[j * TW + i] = (uint8_t)tile_blank(tile_pixels(tw_x0 + i, tw_y0 + j));
    int start = (cty - tw_y0) * TW + (ctx - tw_x0), sp = 0;
    if (tblank[start]) {                       /* standing on a dark tile: look a little around */
        int found = 0;
        for (int d = 1; d < 4 && !found; d++)
            for (int k = 0; k < 4 && !found; k++) {
                int i = (ctx - tw_x0) + (k == 0 ? d : k == 1 ? -d : 0), j = (cty - tw_y0) + (k == 2 ? d : k == 3 ? -d : 0);
                if (i >= 0 && j >= 0 && i < TW && j < TW && !tblank[j * TW + i]) { start = j * TW + i; found = 1; }
            }
        if (!found) return;
    }
    room[start] = 1;
    stack[sp++] = (uint16_t)start;
    while (sp) {
        int p = stack[--sp], i = p % TW, j = p / TW;
        static const int di[4] = { 1, -1, 0, 0 }, dj[4] = { 0, 0, 1, -1 };
        for (int k = 0; k < 4; k++) {
            int ni = i + di[k], nj = j + dj[k];
            if (ni < 0 || nj < 0 || ni >= TW || nj >= TW) continue;
            int q = nj * TW + ni;
            if (room[q] || tblank[q]) continue;
            room[q] = 1;
            stack[sp++] = (uint16_t)q;
        }
    }
}

/* ------------------------------------------------------------ cameras */
typedef struct { float height, back, pitch, focal, cy; } camera_t;
static const camera_t cams[4] = {
    { 0, 0, 0, 0, 0 },
    { 230.0f, 160.0f, 0.96f, 280.0f, 128.0f },      /* tilted overhead: ~55 degrees */
    { 105.0f, 150.0f, 0.58f, 240.0f, 150.0f },      /* third person: behind and above */
    { 30.0f, 2.0f, 0.24f, 170.0f, 100.0f },         /* first person, eye height */
};

/* c blended towards f: k 0..256, 256 = c unchanged */
static inline uint16_t mix565(uint16_t c, uint16_t f, int k)
{
    int r = ((c >> 11) * k + (f >> 11) * (256 - k)) >> 8;
    int g = (((c >> 5) & 63) * k + ((f >> 5) & 63) * (256 - k)) >> 8;
    int b = ((c & 31) * k + (f & 31) * (256 - k)) >> 8;
    return (uint16_t)(r << 11 | g << 5 | b);
}
static inline uint16_t fade565(uint16_t c, int k)  /* k 0..256: 256 = unchanged */
{
    int r = (c >> 11) * k >> 8, g = ((c >> 5) & 63) * k >> 8, b = (c & 31) * k >> 8;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* ------------------------------------------------------------- frame */
#define MAX_GROUPS 64
typedef struct { int bx, by, x0, y0, x1, y1; float depth, sx, sy, scale; int leader; } group_t;

static void overworld(int M, int lines)
{
    int W = 256 + 2 * M;
    const uint16_t *src = M ? g_frame_wide : g_frame;
    const uint16_t *conv = ppu_conv(g_ppu.reg[0x00] & 0x0F);
    if (!conv) return;
    uint8_t bgsc = g_ppu.reg[0x0B];
    chr1 = (uint16_t)((bgsc & 0x0F) << 12);
    chr2 = (uint16_t)((bgsc >> 4) << 12);
    bg2_on = (g_ppu.reg[0x2C] & 2) != 0;
    int hofs = g_ppu.hofs[0], vofs = g_ppu.vofs[0];

    /* which OAM buffer is on screen, and the entity of each sprite */
    int buf = memcmp(g_ppu.oam, &g_wram[OAM1], 0x200) == 0 ? 0 : memcmp(g_ppu.oam, &g_wram[OAM2], 0x200) == 0 ? 1 : -1;
    static group_t gr[MAX_GROUPS];
    int8_t gid[128];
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
            gr[ng] = (group_t){ a->bx, a->by, 1 << 30, 1 << 30, -(1 << 30), -(1 << 30), 0, 0, 0, 0, 0 };
            ng++;
        }
        gid[i] = (int8_t)g;
    }
    for (int y = 0; y < lines; y++) {
        const uint8_t *own = g_v3_owner + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            if (own[x] == 0xFF || gid[own[x]] < 0) continue;
            group_t *g = &gr[gid[own[x]]];
            if (x < g->x0) g->x0 = x;
            if (x > g->x1) g->x1 = x;
            if (y < g->y0) g->y0 = y;
            if (y > g->y1) g->y1 = y;
        }
    }

    /* camera target: the entity nearest the middle of the 2D picture (the
     * game keeps its camera on the party leader) */
    int lead = -1, best = 48 * 48;
    for (int g = 0; g < ng; g++) {
        if (gr[g].x1 < 0) continue;
        int dx = gr[g].bx + M - W / 2, dy = gr[g].by - 112;
        if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; lead = g; }
    }
    float tx = (float)(hofs + 128), ty = (float)(vofs + 112);
    if (lead >= 0) { tx = (float)(hofs + gr[lead].bx); ty = (float)(vofs + gr[lead].by); gr[lead].leader = 1; }
    g_v3_leader_x = (int)tx; g_v3_leader_y = (int)ty; g_v3_have_leader = lead >= 0;

    const camera_t *cm = &cams[g_v3_mode];
    float yaw = g_v3_mode == 1 ? 0.0f : g_v3_yaw;
    float fx = v3_sin(yaw), fy = -v3_cos(yaw);            /* forward on the ground */
    float rx = v3_cos(yaw), ry = v3_sin(yaw);             /* right */
    float cp = v3_cos(cm->pitch), spch = v3_sin(cm->pitch);
    float camx = tx - fx * cm->back, camy = ty - fy * cm->back, H = cm->height;
    float F = cm->focal, cx = W / 2.0f, cy = cm->cy;

    /* indoors: just this room */
    int indoors = g_wide_indoors;
    tframe = g_hw.frame + 1;
    tw_x0 = ((int)tx >> 3) - TW / 2;
    tw_y0 = ((int)ty >> 3) - TW / 2;
    if (indoors) build_room((int)tx >> 3, (int)ty >> 3);
    const float R0 = indoors ? 240.0f : 150.0f, R1 = indoors ? 250.0f : 212.0f;   /* fog: from R0 to R1 */
    const int r0sq = (int)(R0 * R0), r1sq = (int)(R1 * R1);
    /* distance haze: a deep blue outdoors (dimmed with the screen), none indoors */
    int dark = indoors;
    if (!dark) {                                        /* a dark place (house without the indoor flag, night): no blue haze */
        int black = 0, n = 0;
        for (int i = 0; i < W * lines; i += 7, n++) black += src[i] == 0;
        dark = black * 4 > n;
    }
    uint16_t fog = dark ? 0 : conv[(14 << 10) | (6 << 5) | 3];

    /* ground, row by row */
    for (int y = 0; y < lines; y++) {
        uint16_t *out = g_v3_frame + (size_t)y * W;
        float vy = (y - cy) / F;
        float dz = -spch - vy * cp;                     /* ray's downward slope */
        float along = cp - vy * spch;                   /* forward part of the ray */
        if (dz >= -0.002f) {                            /* above the horizon: night sky, darker upwards */
            int k = (int)(cy - F * spch / cp) - y;      /* rows above the horizon */
            uint16_t sky = k >= 80 ? 0 : fade565(fog, (80 - k) * 256 / 80);
            for (int x = 0; x < W; x++) out[x] = sky;
            continue;
        }
        float t = H / -dz;
        float gx0 = camx + t * (fx * along + rx * (0 - cx) / F), gy0 = camy + t * (fy * along + ry * (0 - cx) / F);
        /* fixed point (16.16) steps along the row */
        int32_t gx = (int32_t)(gx0 * 65536.0f), gy = (int32_t)(gy0 * 65536.0f);
        int32_t sx = (int32_t)(t * rx / F * 65536.0f), sy = (int32_t)(t * ry / F * 65536.0f);
        int32_t ttx = (int32_t)(tx * 65536.0f), tty = (int32_t)(ty * 65536.0f);
        int last_tx = 1 << 30, last_ty = 0;
        const uint8_t *tp = NULL;
        int inroom = 1;
        /* the distance from the target grows towards the row's ends: if
         * both ends are short of the haze, the whole row is */
        int32_t ex = gx + sx * (W - 1), ey = gy + sy * (W - 1);
        int e0x = (gx - ttx) >> 16, e0y = (gy - tty) >> 16, e1x = (ex - ttx) >> 16, e1y = (ey - tty) >> 16;
        int clear = e0x * e0x + e0y * e0y < r0sq && e1x * e1x + e1y * e1y < r0sq;
        const uint16_t *cg = g_ppu.cgram;
        for (int x = 0; x < W; x++, gx += sx, gy += sy) {
            int d2 = 0;
            if (!clear) {
                int ddx = (gx - ttx) >> 16, ddy = (gy - tty) >> 16;
                d2 = ddx * ddx + ddy * ddy;
                if (d2 >= r1sq) { out[x] = fog; continue; }
            }
            int wx = gx >> 16, wy = gy >> 16, ctx2 = wx >> 3, cty2 = wy >> 3;
            if (ctx2 != last_tx || cty2 != last_ty) {        /* a new tile */
                last_tx = ctx2; last_ty = cty2;
                tp = tile_pixels(ctx2, cty2);
                if (indoors) {
                    int ti = ctx2 - tw_x0, tj = cty2 - tw_y0;
                    inroom = (unsigned)ti < TW && (unsigned)tj < TW && room[tj * TW + ti];
                }
            }
            if (!inroom) { out[x] = 0; continue; }
            uint16_t c = tp ? conv[cg[tp[(wy & 7) * 8 + (wx & 7)]] & 0x7FFF] : fog;
            if (d2 > r0sq) c = mix565(c, fog, (r1sq - d2) * 256 / (r1sq - r0sq));
            out[x] = c;
        }
    }

    /* billboards, far to near */
    int order[MAX_GROUPS], n = 0;
    for (int g = 0; g < ng; g++) {
        group_t *G = &gr[g];
        if (G->x1 < 0) continue;
        if (g_v3_mode == 3 && G->leader) continue;      /* first person: not yourself */
        float px = (float)(hofs + G->bx) - camx, py = (float)(vofs + G->by) - camy;
        float a = px * fx + py * fy, b = px * rx + py * ry;
        float zc = a * cp + H * spch, yc = a * spch - H * cp;
        if (zc < 8.0f) continue;
        G->depth = zc;
        G->scale = F / zc;
        G->sx = cx + b * G->scale;
        G->sy = cy - yc * G->scale;
        float d2 = (px + camx - tx) * (px + camx - tx) + (py + camy - ty) * (py + camy - ty);
        if (d2 >= R1 * R1) continue;
        order[n++] = g;
    }
    for (int i = 1; i < n; i++)                         /* insertion sort, far first */
        for (int j = i; j > 0 && gr[order[j]].depth > gr[order[j - 1]].depth; j--) { int t2 = order[j]; order[j] = order[j - 1]; order[j - 1] = t2; }
    for (int k = 0; k < n; k++) {
        group_t *G = &gr[order[k]];
        float s = G->scale;
        int ax = G->bx + M, ay = G->by;
        /* destination box */
        int dx0 = ifloor(G->sx + (G->x0 - ax) * s), dx1 = (int)(float)iceil(G->sx + (G->x1 + 1 - ax) * s);
        int dy0 = ifloor(G->sy + (G->y0 - ay) * s), dy1 = (int)(float)iceil(G->sy + (G->y1 + 1 - ay) * s);
        if (dx0 < 0) dx0 = 0;
        if (dy0 < 0) dy0 = 0;
        if (dx1 > W) dx1 = W;
        if (dy1 > lines) dy1 = lines;
        float inv = 1.0f / s;
        for (int y = dy0; y < dy1; y++) {
            int syy = ay + ifloor((y + 0.5f - G->sy) * inv);
            if (syy < G->y0 || syy > G->y1) continue;
            const uint8_t *own = g_v3_owner + (size_t)syy * W;
            const uint16_t *srow = src + (size_t)syy * W;
            uint16_t *out = g_v3_frame + (size_t)y * W;
            for (int x = dx0; x < dx1; x++) {
                int sxx = ax + ifloor((x + 0.5f - G->sx) * inv);
                if (sxx < G->x0 || sxx > G->x1) continue;
                uint8_t o = own[sxx];
                if (o == 0xFF || gid[o] != order[k]) continue;
                out[x] = srow[sxx];
            }
        }
    }

    /* on top, where they were: windows and text (BG3), other sprites */
    for (int y = 0; y < lines; y++) {
        const uint8_t *lay = g_v3_layer + (size_t)y * W, *own = g_v3_owner + (size_t)y * W;
        const uint16_t *srow = src + (size_t)y * W;
        uint16_t *out = g_v3_frame + (size_t)y * W;
        for (int x = 0; x < W; x++) {
            if (lay[x] == 2 || (lay[x] == 4 && own[x] != 0xFF && gid[own[x]] < 0)) out[x] = srow[x];
        }
    }
    g_v3_ready = 1;
}

/* Battles: the background (BG1 and BG2 as the game drew them, with all
 * their waves and colour cycling) becomes a floor stretching away to a dark
 * horizon; enemies, text and windows stay where they are. Many backgrounds
 * are a band with black above and below: the band is what is laid out,
 * repeated (mirrored) into the distance. */
static inline int is_bg(uint8_t l) { return l <= 1 || l == 5; }

static void battle(int M, int lines)
{
    int W = 256 + 2 * M;
    const uint16_t *src = M ? g_frame_wide : g_frame;
    /* the background band: rows where the background shows and is not black */
    int top = -1, bot = -1, run0 = -1, best = 0;
    for (int y = 0; y <= lines; y++) {
        int lit = 0;
        if (y < lines) {
            const uint8_t *lay = g_v3_layer + (size_t)y * W;
            const uint16_t *row = src + (size_t)y * W;
            for (int x = M; x < M + 256; x += 4) lit += is_bg(lay[x]) && row[x] != 0;
        }
        if (y < lines && lit >= 16) { if (run0 < 0) run0 = y; }
        else if (run0 >= 0) { if (y - run0 > best) { best = y - run0; top = run0; bot = y - 1; } run0 = -1; }
    }
    if (best < 16) return;                                   /* nothing to lay out: 2D */
    int h = bot - top + 1;
    const float pitch = 0.42f, F = 230.0f, H = 120.0f, cy = 150.0f;
    float cp = v3_cos(pitch), spch = v3_sin(pitch), cx = W / 2.0f;
    float dmin = 0;
    {   /* ground distance seen at the bottom row */
        float vy = (lines - 1 - cy) / F, dz = -spch - vy * cp;
        dmin = H / -dz * (cp - vy * spch);
    }
    for (int y = 0; y < lines; y++) {
        uint16_t *out = g_v3_frame + (size_t)y * W;
        float vy = (y - cy) / F;
        float dz = -spch - vy * cp, along = cp - vy * spch;
        if (dz >= -0.002f) { for (int x = 0; x < W; x++) out[x] = 0; continue; }
        float t = H / -dz, dist = t * along - dmin;
        int fade = dist > 420.0f ? 0 : dist > 220.0f ? (int)(256.0f * (420.0f - dist) / 200.0f) : 256;
        if (!fade) { for (int x = 0; x < W; x++) out[x] = 0; continue; }
        int v = (int)dist % (2 * h);
        if (v >= h) v = 2 * h - 1 - v;
        int sy = bot - v;
        const uint16_t *srow = src + (size_t)sy * W;
        const uint8_t *lay = g_v3_layer + (size_t)sy * W;
        float u0 = 128.0f + t * (0 - cx) / F, du = t / F;
        for (int x = 0; x < W; x++) {
            int u = ifloor(u0 + du * x);
            u = ((u % 256) + 256) % 256 + M;                  /* battle backgrounds repeat every 256 */
            uint16_t c = srow[u];
            if (!is_bg(lay[u])) {                              /* covered in 2D (an enemy): nearest background */
                c = 0;
                for (int k = 1; k < 32; k++) {
                    if (u - k >= 0 && is_bg(lay[u - k])) { c = srow[u - k]; break; }
                    if (u + k < W && is_bg(lay[u + k])) { c = srow[u + k]; break; }
                }
            }
            out[x] = fade < 256 ? fade565(c, fade) : c;
        }
    }
    for (int y = 0; y < lines; y++) {                           /* enemies, text and windows on top */
        const uint8_t *lay = g_v3_layer + (size_t)y * W;
        const uint16_t *srow = src + (size_t)y * W;
        uint16_t *out = g_v3_frame + (size_t)y * W;
        for (int x = 0; x < W; x++) if (!is_bg(lay[x])) out[x] = srow[x];
    }
    g_v3_ready = 1;
}

void view3d_frame_end(int M, int lines)
{
    g_v3_ready = 0;
    if (!g_v3_capture) return;
    if (g_ppu.reg[0x00] & 0x80) return;                         /* screen off */
    if (g_wide_overworld) {
        if (g_v3_math) return;                                  /* swirl, flashes: 2D this frame */
        overworld(M, lines);
    } else if (g_wide_battle && g_v3_battle) {
        battle(M, lines);
    }
    if (g_v3_ready)                                             /* the last line, never drawn */
        memset(g_v3_frame + (size_t)lines * (256 + 2 * M), 0, (size_t)(256 + 2 * M) * 2);
}
