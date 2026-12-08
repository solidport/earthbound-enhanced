/* Town map on the GamePad: the map the X button shows, drawn from the
 * game's own data in the user's ROM, with Ness's marker where the game
 * would put it, updated as he walks.
 *
 * The data, as LOAD_TOWN_MAP_DATA and DRAW_TOWN_MAP_PLAYER_ICON use it:
 * - MAP_DATA_PER_SECTOR_TOWN_MAP_DATA: 3 bytes for every 256x128 sector of
 *   the world: the town map (low 4 bits, 0 = none) with an arrow direction
 *   (bits 4-6), then the marker's x and y on the map;
 * - TOWN_MAP_GFX_POINTER_TABLE: a compressed block per town: two 16-colour
 *   palettes ($40 bytes), a 32x32 tile map ($800) and 4bpp tiles ($4000),
 *   shown as BG1 at scroll 0.
 * The compression is the game's own (DECOMP, HAL's LZ). */
#include "townmap.h"
#include "cpu65.h"                       /* g_rom, g_wram */
#include <stdlib.h>
#include <string.h>

#define TOWN_MAP_GFX_PTRS   0xE02190
#define TOWN_MAP_SECTORS    0xEFA70F
#define TOWN_COUNT          6
#define TOWN_MAP_LABEL_GFX  0xE1EA50            /* sprite tiles of the labels and icons */
#define TOWN_MAP_ICON_PAL   0xE1F1C3            /* their 8 palettes */
#define TOWN_MAP_SPRITEMAPS 0xE1F44C            /* 16-bit pointers (bank $E1) to spritemaps */
#define TOWN_MAP_PLACEMENT  0xE1F491            /* per town: x, y, spritemap, event flag (bit 15: wanted value) */
#define TOWN_MAP_BLINKING   0xE1F47A            /* per spritemap: 1 = blinks */
#define TOWN_MAP_MAPPING    0xEFC50F            /* the player icon's spritemaps: normal, blink, 4 arrows */
#define WR_EVENT_FLAGS      0x9C08

static inline uint8_t rom8(uint32_t a) { return g_rom[a & 0x3FFFFF]; }

/* HAL's LZ, as DECOMP: returns the size written, or -1 */
static int decomp(uint32_t src, uint8_t *out, int cap)
{
    int o = 0;
    for (int guard = 0; guard < 1 << 16; guard++) {
        uint8_t c = rom8(src++);
        if (c == 0xFF) return o;
        int cmd, len;
        if ((c & 0xE0) == 0xE0) {
            cmd = (c >> 2) & 7;
            len = (((c & 3) << 8) | rom8(src++)) + 1;
        } else {
            cmd = c >> 5;
            len = (c & 0x1F) + 1;
        }
        if (cmd >= 4 && cmd != 7) {
            int off = rom8(src) << 8 | rom8(src + 1);
            src += 2;
            for (int i = 0; i < len; i++) {
                int from = cmd == 6 ? off - i : off + i;
                if (o >= cap || from < 0 || from >= cap) return -1;
                uint8_t v = out[from];
                if (cmd == 5) {                         /* bits reversed */
                    uint8_t r = 0;
                    for (int b = 0; b < 8; b++) if (v & (1 << b)) r |= (uint8_t)(0x80 >> b);
                    v = r;
                }
                out[o++] = v;
            }
            continue;
        }
        switch (cmd) {
        case 0: for (int i = 0; i < len; i++) { if (o >= cap) return -1; out[o++] = rom8(src++); } break;
        case 1: { uint8_t v = rom8(src++); for (int i = 0; i < len; i++) { if (o >= cap) return -1; out[o++] = v; } break; }
        case 2: { uint8_t a = rom8(src), b = rom8(src + 1); src += 2;
                  for (int i = 0; i < len; i++) { if (o + 1 >= cap) return -1; out[o++] = a; out[o++] = b; } break; }
        case 3: { uint8_t v = rom8(src++); for (int i = 0; i < len; i++) { if (o >= cap) return -1; out[o++] = v++; } break; }
        default: return -1;
        }
    }
    return -1;
}

/* The town (1..6) and the marker for a world position; 0 outside towns */
int townmap_at(int x, int y, int *mx, int *my)
{
    if (x < 0 || y < 0) return 0;
    uint32_t i = (uint32_t)((y / 128) * 96 + (x >> 8) * 3);
    if (i + 2 >= 0x2000) return 0;
    int town = rom8(TOWN_MAP_SECTORS + i) & 0x0F;
    if (town < 1 || town > TOWN_COUNT) return 0;
    if (mx) *mx = rom8(TOWN_MAP_SECTORS + i + 1);
    if (my) *my = rom8(TOWN_MAP_SECTORS + i + 2);
    return town;
}

/* A town's picture as 256x224 indices into its 32-colour palette, kept */
static uint8_t *pix[TOWN_COUNT + 1];
static uint16_t pal[TOWN_COUNT + 1][32];

static int build(int town)
{
    if (pix[town]) return 1;
    static uint8_t buf[0x5000];
    uint32_t p = TOWN_MAP_GFX_PTRS + (uint32_t)(town - 1) * 4;
    uint32_t src = (uint32_t)(rom8(p) | rom8(p + 1) << 8 | rom8(p + 2) << 16);
    int n = decomp(src, buf, sizeof buf);
    if (n < 0x40 + 0x800 + 0x20) return 0;
    uint8_t *img = (uint8_t *)malloc(256 * 224);
    if (!img) return 0;
    for (int c = 0; c < 32; c++) pal[town][c] = (uint16_t)(buf[c * 2] | buf[c * 2 + 1] << 8);
    const uint8_t *map = buf + 0x40, *chr = buf + 0x840;
    for (int ty = 0; ty < 28; ty++)
        for (int tx = 0; tx < 32; tx++) {
            uint16_t e = (uint16_t)(map[(ty * 32 + tx) * 2] | map[(ty * 32 + tx) * 2 + 1] << 8);
            int tile = e & 0x3FF, pl = ((e >> 10) & 7) & 1, hf = e & 0x4000, vf = e & 0x8000;
            const uint8_t *t = chr + tile * 32;
            for (int r = 0; r < 8; r++) {
                int sr = vf ? 7 - r : r;
                if (0x840 + tile * 32 + 31 >= n) { memset(img + (ty * 8 + r) * 256 + tx * 8, 0, 8); continue; }
                uint8_t b0 = t[sr * 2], b1 = t[sr * 2 + 1], b2 = t[16 + sr * 2], b3 = t[16 + sr * 2 + 1];
                for (int k = 0; k < 8; k++) {
                    int bit = hf ? k : 7 - k;
                    int c = ((b0 >> bit) & 1) | ((b1 >> bit) & 1) << 1 | ((b2 >> bit) & 1) << 2 | ((b3 >> bit) & 1) << 3;
                    img[(ty * 8 + r) * 256 + tx * 8 + k] = (uint8_t)(c ? pl * 16 + c : 0);
                }
            }
        }
    pix[town] = img;
    return 1;
}

/* ------------------------------------------------- labels and icons */
static uint8_t label_gfx[0x2400];
static int label_ok = -1;

static int event_flag(int n)
{
    if (n < 1) return 0;
    return (g_wram[WR_EVENT_FLAGS + ((n - 1) >> 3)] >> ((n - 1) & 7)) & 1;
}

/* one spritemap as the game's RENDER_SPRITE_TO_OAM puts it on screen, with
 * the town map's sprite settings (OBSEL 3: 8x8 and 16x16 sprites, tiles at
 * VRAM $6000, where the label graphics go) */
static void draw_spritemap(uint16_t *out, int sm, int bx, int by, const uint16_t *conv)
{
    uint32_t a = 0xE10000 | (uint16_t)(rom8(TOWN_MAP_SPRITEMAPS + sm * 2) | rom8(TOWN_MAP_SPRITEMAPS + sm * 2 + 1) << 8);
    for (int n = 0; n < 64; n++, a += 5) {
        uint8_t yo = rom8(a);
        if (yo == 0x80) { a = 0xE10000 | (uint16_t)(rom8(a + 1) | rom8(a + 2) << 8); a -= 5; continue; }
        int tile = rom8(a + 1), attr = rom8(a + 2), xo = (int8_t)rom8(a + 3), sp = rom8(a + 4);
        int x0 = bx + xo, y0 = by + (int8_t)yo, size = (sp & 1) ? 16 : 8;
        int name = tile | (attr & 1) << 8, palb = ((attr >> 1) & 7) * 16;
        int hf = attr & 0x40, vf = attr & 0x80;
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++) {
                int sx = hf ? size - 1 - x : x, sy = vf ? size - 1 - y : y;
                int t = name + (sx >> 3) + (sy >> 3) * 16;
                if (t * 32 + 31 >= (int)sizeof label_gfx) continue;
                const uint8_t *g = label_gfx + t * 32;
                int r = sy & 7, bit = 7 - (sx & 7);
                int c = ((g[r * 2] >> bit) & 1) | ((g[r * 2 + 1] >> bit) & 1) << 1
                      | ((g[16 + r * 2] >> bit) & 1) << 2 | ((g[16 + r * 2 + 1] >> bit) & 1) << 3;
                if (!c) continue;
                int px = x0 + x, py = y0 + y;
                if (px < 0 || px >= 256 || py < 0 || py >= 224) continue;
                uint32_t pa = TOWN_MAP_ICON_PAL + (uint32_t)(palb + c) * 2;
                out[py * 256 + px] = conv[(rom8(pa) | rom8(pa + 1) << 8) & 0x7FFF];
            }
        if (sp & 0x80) break;                            /* the last one */
    }
}

static void draw_icons(uint16_t *out, int town, unsigned frame, const uint16_t *conv)
{
    if (label_ok < 0) label_ok = decomp(TOWN_MAP_LABEL_GFX, label_gfx, sizeof label_gfx) > 0;
    if (!label_ok) return;
    uint32_t p = TOWN_MAP_PLACEMENT + (uint32_t)(town - 1) * 4;
    uint32_t a = (uint32_t)(rom8(p) | rom8(p + 1) << 8 | rom8(p + 2) << 16);
    /* the first entry is in front (lowest OAM slot): draw back to front */
    uint32_t list[64];
    int n = 0;
    while (n < 64 && rom8(a) != 0xFF) { list[n++] = a; a += 5; }
    int blink_off = (frame % 60) >= 50;                  /* TOWN_MAP_ANIMATION_FRAME below 10 of 60 */
    for (int i = n - 1; i >= 0; i--) {
        uint32_t e = list[i];
        int sm = rom8(e + 2);
        if (rom8(TOWN_MAP_BLINKING + sm) && blink_off) continue;
        uint16_t fl = (uint16_t)(rom8(e + 3) | rom8(e + 4) << 8);
        if (event_flag(fl & 0x7FFF) != (fl >> 15)) continue;
        draw_spritemap(out, sm, rom8(e), rom8(e + 1), conv);
    }
}

/* the player icon, as DRAW_TOWN_MAP_PLAYER_ICON: an arrow at the map's edge
 * when Ness is past it, and the blinking face */
static void draw_player(uint16_t *out, int x, int y, unsigned frame, const uint16_t *conv)
{
    uint32_t i = (uint32_t)((y / 128) * 96 + (x >> 8) * 3);
    int f = rom8(TOWN_MAP_SECTORS + i) & 0x70, mx = rom8(TOWN_MAP_SECTORS + i + 1), my = rom8(TOWN_MAP_SECTORS + i + 2);
#define MAPPING(k) (rom8(TOWN_MAP_MAPPING + (k) * 2) | rom8(TOWN_MAP_MAPPING + (k) * 2 + 1) << 8)
    if (f == 0x10) draw_spritemap(out, MAPPING(2), mx, my - 8, conv);
    else if (f == 0x20) draw_spritemap(out, MAPPING(3), mx, my + 8, conv);
    else if (f == 0x40) draw_spritemap(out, MAPPING(4), mx - 8, my, conv);
    else if (f == 0x30) draw_spritemap(out, MAPPING(5), mx + 16, my, conv);
    draw_spritemap(out, (frame % 20) >= 10 ? MAPPING(0) : MAPPING(1), mx, my, conv);
#undef MAPPING
}

int townmap_draw(uint16_t *out, int x, int y, unsigned frame, const uint16_t *conv)
{
    int mx, my;
    int town = townmap_at(x, y, &mx, &my);
    if (!town || !conv || !build(town)) return 0;
    const uint8_t *img = pix[town];
    uint16_t c[32];
    for (int i = 0; i < 32; i++) c[i] = conv[pal[town][i] & 0x7FFF];
    for (int i = 0; i < 256 * 224; i++) out[i] = c[img[i]];
    draw_icons(out, town, frame, conv);
    draw_player(out, x, y, frame, conv);
    (void)mx; (void)my;
    return town;
}
