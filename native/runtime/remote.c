/* See remote.h. */
#include "remote.h"
#include "snes_hw.h"
#include "cpu65.h"

#include <string.h>

eb_remote_t g_remote[EB_REMOTE_MAX];
int g_nremote;
eb_remote_tag_t g_remote_tag[EB_REMOTE_MAX];
int g_remote_tags_3d;
remote_spr_t g_remote_spr[EB_REMOTE_MAX];
int g_nremote_spr;

static inline uint8_t rom8(uint32_t a) { return g_rom[a & 0x3FFFFF]; }
static inline uint16_t rom16(uint32_t a) { return (uint16_t)(rom8(a) | rom8(a + 1) << 8); }
static inline uint32_t rom24(uint32_t a) { return (uint32_t)rom8(a) | (uint32_t)rom8(a + 1) << 8 | (uint32_t)rom8(a + 2) << 16; }
static inline uint16_t wram16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

#define SPRITE_GROUPS      464
#define SPRITE_GROUP_PTRS  0xEF133F          /* SPRITE_GROUPING_PTR_TABLE */
#define TEMPLATE_PTRS      0xC42B0D          /* OVERWORLD_SPRITE_TEMPLATE_POINTERS */
#define TEMPLATES          17
#define BG1_X_POS          0x0031
#define BG1_Y_POS          0x0033

/* frame pointers in a group (16: eight directions, 8: four), from where the
 * next group starts */
static int group_pointers(int id)
{
    static int16_t count[SPRITE_GROUPS];
    static const uint8_t *done_for;
    if (done_for != g_rom) {
        done_for = g_rom;
        static uint32_t addr[SPRITE_GROUPS];
        for (int i = 0; i < SPRITE_GROUPS; i++) addr[i] = rom24(SPRITE_GROUP_PTRS + (uint32_t)i * 4);
        for (int i = 0; i < SPRITE_GROUPS; i++) {
            uint32_t next = 0xFFFFFFFF;
            for (int j = 0; j < SPRITE_GROUPS; j++) if (addr[j] > addr[i] && addr[j] < next) next = addr[j];
            int n = next == 0xFFFFFFFF || (next >> 16) != (addr[i] >> 16) ? 0 : (int)(next - addr[i] - 9) / 2;
            count[i] = (int16_t)(n < 0 ? 0 : n);
        }
    }
    return count[id];
}

int remote_picture(int sprite, int dir, int step, uint8_t *pix, int max,
                   int *w, int *h, int *minx, int *miny)
{
    /* SPRITE_DIRECTION_MAPPING_8_DIRECTION and _4_DIRECTION */
    static const uint8_t map8[8] = { 0, 4, 1, 5, 2, 6, 3, 7 };
    static const uint8_t map4[8] = { 0, 0, 1, 2, 2, 2, 3, 0 };
    if (!g_rom || sprite < 0 || sprite >= SPRITE_GROUPS) return 0;
    int ptrs = group_pointers(sprite);
    if (ptrs < 8) return 0;
    uint32_t a = rom24(SPRITE_GROUP_PTRS + (uint32_t)sprite * 4);
    if (a < 0xC00000) return 0;
    int height = rom8(a), width = rom8(a + 1), size = rom8(a + 2), palb = rom8(a + 3), bank = rom8(a + 8);
    int tw = width >> 4, th = height, bw = width * 2;            /* tiles a row, rows, bytes a row */
    if (tw < 1 || th < 1 || tw > 8 || th > 10 || bw != tw * 32 || size >= TEMPLATES) return 0;
    int W = tw * 8, H = th * 8;
    if (W * H > max) return 0;
    int idx = ptrs >= 16 ? map8[dir & 7] : map4[dir & 7];
    uint16_t p = rom16(a + 9 + (uint32_t)idx * 4 + (uint32_t)(step & 1) * 2);
    uint32_t src = (uint32_t)bank << 16 | (p & 0xFFFE);
    if (src < 0xC00000) return 0;
    int flip = p & 1, pal = (palb >> 1) & 7;
    for (int ty = 0; ty < th; ty++)
        for (int tx = 0; tx < tw; tx++) {
            uint32_t t = src + (uint32_t)(ty * bw + tx * 32);
            for (int r = 0; r < 8; r++) {
                uint8_t p0 = rom8(t + r * 2), p1 = rom8(t + r * 2 + 1), p2 = rom8(t + 16 + r * 2), p3 = rom8(t + 17 + r * 2);
                for (int k = 0; k < 8; k++) {
                    int b = 7 - k;
                    int c = ((p0 >> b) & 1) | ((p1 >> b) & 1) << 1 | ((p2 >> b) & 1) << 2 | ((p3 >> b) & 1) << 3;
                    int x = tx * 8 + k;
                    if (flip) x = W - 1 - x;
                    pix[(ty * 8 + r) * W + x] = (uint8_t)(c ? pal * 16 + c : 0);
                }
            }
        }
    /* where the picture sits: the template's 16x16 sprites (its first
     * half, the unmirrored layout; the mirrored half covers the same box).
     * The picture fills them from the left and from the bottom: a picture
     * an odd number of tiles high goes a tile row lower in VRAM
     * (CREATE_ENTITY), so the top row of the sprites stays empty. */
    uint32_t t = rom24(TEMPLATE_PTRS + (uint32_t)size * 4);
    int n = rom8(t), mx = 1 << 30, maxy = -(1 << 30);
    if (n < 1 || n > 20) return 0;
    for (int i = 0; i < n; i++) {
        int y = (int8_t)rom8(t + 2 + (uint32_t)i * 5), x = (int8_t)rom8(t + 2 + (uint32_t)i * 5 + 3);
        if (x < mx) mx = x;
        if (y > maxy) maxy = y;
    }
    *w = W; *h = H; *minx = mx; *miny = maxy + 16 - H;
    return 1;
}

/* The game places its sprites from the BG1 position it keeps in work RAM
 * (an entity's spot less that) and writes it to the scroll registers at
 * the start of the frame. By the time the picture is drawn its work RAM
 * may have moved on to the next frame, so the registers are what the
 * picture on screen was placed from: the same origin puts other players
 * exactly where the game would. The registers hold only the low bits; work
 * RAM gives the rest. */
static int world_scroll(int reg, uint32_t full_at)
{
    int full = (int16_t)wram16(full_at), w = (full & ~0x3FF) | (reg & 0x3FF);
    if (w - full > 512) w -= 1024;
    if (w - full < -512) w += 1024;
    return w;
}
static int origin_x(void) { return world_scroll(g_ppu.hofs[0], BG1_X_POS); }
static int origin_y(void) { return world_scroll(g_ppu.vofs[0], BG1_Y_POS); }

void remote_screen_origin(int *hofs, int *vofs)
{
    *hofs = origin_x();
    *vofs = origin_y();
}

/* pictures, kept while the same frame is shown */
#define PIC_MAX (64 * 80)
static uint8_t pic[EB_REMOTE_MAX][PIC_MAX];
static struct { int sprite, dir, step, ok, w, h, minx, miny; } pic_key[EB_REMOTE_MAX];

void remote_frame_start(void)
{
    g_nremote_spr = 0;
    g_remote_tags_3d = 0;
    for (int i = 0; i < EB_REMOTE_MAX; i++) g_remote_tag[i].drawn = 0;
    if (!g_nremote || !g_wide_overworld || !g_rom) return;
    int hofs = origin_x(), vofs = origin_y();
    int M = g_wide_margin > 0 && (g_wide_bg_mask & 0x10) ? g_wide_margin : 0;
    for (int i = 0; i < g_nremote && i < EB_REMOTE_MAX; i++) {
        const eb_remote_t *r = &g_remote[i];
        if (!r->shown) continue;
        if (pic_key[i].sprite != r->sprite || pic_key[i].dir != r->dir || pic_key[i].step != r->step || !pic_key[i].ok) {
            pic_key[i].sprite = r->sprite; pic_key[i].dir = r->dir; pic_key[i].step = r->step;
            pic_key[i].ok = remote_picture(r->sprite, r->dir, r->step, pic[i], PIC_MAX, &pic_key[i].w, &pic_key[i].h,
                                           &pic_key[i].minx, &pic_key[i].miny);
        }
        if (!pic_key[i].ok) continue;
        int ax = r->x - hofs, ay = r->y - vofs;                 /* where the game would put it on screen */
        int x = ax + pic_key[i].minx, y = ay + pic_key[i].miny - 1;   /* OAM's position, one line up as the game sets it */
        if (x + pic_key[i].w <= -M || x >= 256 + M || y + pic_key[i].h <= 0 || y >= 224) continue;
        if (!g_v3_capture) {                                    /* the 3D view draws them itself */
            remote_spr_t *s = &g_remote_spr[g_nremote_spr++];
            s->x = x; s->y = y; s->w = pic_key[i].w; s->h = pic_key[i].h;
            s->pal = 0; s->prio = r->prio & 3; s->pix = pic[i];
            g_remote_tag[i].drawn = 1;
            g_remote_tag[i].x = ax + g_wide_margin;
            g_remote_tag[i].y = y - 1;
        }
    }
}

/* for the 3D view: remote player i's picture and where it stands on screen
 * (the 2D picture's coordinates); 0 if it isn't on the map this frame */
int remote_for_3d(int i, int dir, const uint8_t **pix, int *w, int *h, int *ax, int *ay, int *minx, int *miny)
{
    static uint8_t turned[EB_REMOTE_MAX][PIC_MAX];
    if (i >= g_nremote || !g_remote[i].shown || !g_wide_overworld) return 0;
    const eb_remote_t *r = &g_remote[i];
    if (!remote_picture(r->sprite, dir, r->step, turned[i], PIC_MAX, w, h, minx, miny)) return 0;
    *ax = r->x - origin_x();
    *ay = r->y - origin_y();
    *pix = turned[i];
    return 1;
}
