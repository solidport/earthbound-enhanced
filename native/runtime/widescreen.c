/* Widescreen support for EarthBound.
 *
 * The SNES picture is 256 pixels wide, and the game only writes the tile map
 * columns it needs for that. To show more of the world on a 16:9 screen we
 * draw extra columns on both sides, filled from the game's own map data:
 *
 *  - EarthBound keeps the map blocks around the camera cached in WRAM
 *    (LOADED_MAP_BLOCKS, 16x16 blocks of 4x4 tiles, about 16 tiles beyond
 *    each screen edge), and the tile arrangement of every block in
 *    BUFFER+$8000.
 *  - Its own LOAD_MAP_COLUMN_VRAM / LOAD_MAP_ROW_VRAM turn those into tile
 *    map entries for BG1 (and BG2, the layer drawn over the player).
 *
 * The renderer asks wide_map_entry() for tiles that lie wholly outside the
 * original 256 pixels and builds them the same way the game would. The
 * game's VRAM is never written, so its behaviour and picture are unchanged;
 * only more of the world is shown.
 *
 * On other screens (menus, title, battles, cut scenes) only layers that are
 * known to repeat seamlessly are widened; the rest stay inside the original
 * 256 pixels, so nothing appears doubled at the edges.
 */
#include "snes_hw.h"
#include "cpu65.h"

#include <string.h>

/* WRAM addresses, from the ebsrc debug symbols */
#define LOADED_MAP_BLOCKS 0xF000           /* $7E:F000, 16x16 words */
#define ARRANGEMENTS      0x18000          /* $7F:8000 (BUFFER + $8000) */
#define PHOTO_MAP_MODE    0xB4EF           /* $7E:B4EF */
#define BATTLE_MODE_FLAG  0x9643           /* $7E:9643, set by MAIN_BATTLE_ROUTINE */

#define WR_SECTOR_ATTRS   0x438E          /* CURRENT_SECTOR_ATTRIBUTES (MAP_DATA_PER_SECTOR_ATTRIBUTES) */

#define OW_BG1_MAP 0x3800                  /* VRAM word address, 64x32 */
#define OW_BG2_MAP 0x5800

uint8_t g_wide_bg_mask = 0x1F;             /* BG1-4 (bits 0-3) and sprites (bit 4) widened */
int g_wide_overworld;
int g_wide_battle;
int g_wide_indoors;                        /* indoor sector: sides limited to the room's sector */
int wide_debug;

static inline uint16_t wram16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

/* tile map entry the game would write for map tile (tx, ty) */
static inline uint16_t map_entry(int tx, int ty)
{
    uint32_t slot = LOADED_MAP_BLOCKS + (uint32_t)(((ty >> 2) & 15) * 32 + ((tx >> 2) & 15) * 2);
    uint16_t block = wram16(slot);
    uint32_t idx = (uint32_t)block * 16 + (uint32_t)((ty & 3) * 4 + (tx & 3));
    return wram16(ARRANGEMENTS + ((idx * 2) & 0x7FFF));
}

static inline uint16_t vram_index(uint16_t base, int tx, int ty)
{
    int cx = tx & 63, cy = ty & 31;
    return (uint16_t)(base + (cx >= 32 ? 0x400 : 0) + cy * 32 + (cx & 31));
}

/* Tile map entry for a map tile just outside the original screen, for BG1
 * (bg 0) or BG2 (bg 1). Only the low bits of tx and ty matter, so the
 * renderer can pass its wrapped tile-map coordinates. Nothing is written to
 * VRAM: the game's own tile maps are never touched. */
uint16_t wide_map_entry(int bg, int tx, int ty)
{
    uint16_t e = map_entry(tx, ty);
    if (bg == 0) return e;
    if (g_wram[PHOTO_MAP_MODE]) return 0;
    return (uint16_t)(((e & 0x3FF) < 384) ? (e | 0x2000) : 0);
}

/* For tests: how many visible tiles match what the game itself wrote. */
int wide_check_visible(int *total)
{
    int left = g_ppu.hofs[0] >> 3, top = g_ppu.vofs[0] >> 3, same = 0, n = 0;
    for (int ty = top; ty < top + 28; ty++)
        for (int tx = left; tx < left + 32; tx++, n++)
        {
            int ok = g_ppu.vram[vram_index(OW_BG1_MAP, tx, ty) & 0x7FFF] == map_entry(tx, ty);
            same += ok;
            if (!ok && wide_debug) hw_log("  diff tile %d,%d (rel %d,%d): vram %04X want %04X", tx, ty, tx - left, ty - top,
                                         g_ppu.vram[vram_index(OW_BG1_MAP, tx, ty) & 0x7FFF], map_entry(tx, ty));
        }
    *total = n;
    return same;
}

void wide_frame_start(void)
{
    uint8_t mode = g_ppu.reg[0x05] & 7;
    g_wide_overworld = mode == 1 && g_ppu.reg[0x07] == 0x39 && g_ppu.reg[0x08] == 0x59;
    /* Indoors, EarthBound packs rooms next to each other in the world map,
     * with darkness between them; on a 4:3 screen nobody sees the next room,
     * but 42 more columns can. Bit 7 of the sector attributes is set in
     * every interior, cave and special scene (no teleporting there), and in
     * no town or field. */
    g_wide_indoors = g_wide_overworld && (wram16(WR_SECTOR_ATTRS) & 0x80);
    /* Battles (LOAD_ENEMY_BATTLE_SPRITES): BG1 and BG2 hold the animated
     * battle background, 32x32-tile maps that repeat seamlessly, so they can
     * simply continue into the sides. BG3 is the text and HP/PP windows. */
    int battle_maps = mode == 1 && g_ppu.reg[0x07] == 0x58 && g_ppu.reg[0x08] == 0x5C && g_ppu.reg[0x09] == 0x7C;
    /* the flag is cleared a moment before the battle screen fades out, so
     * stay widened until the screen itself changes */
    g_wide_battle = battle_maps && (g_wram[BATTLE_MODE_FLAG] || g_wide_battle);
    if (!g_wide_margin) { g_wide_bg_mask = 0x1F; return; }

    /* log each new kind of screen, to learn which ones can be widened */
    static uint32_t last_sig;
    uint32_t sig = (uint32_t)mode | (uint32_t)g_ppu.reg[0x07] << 8 | (uint32_t)g_ppu.reg[0x08] << 16 | (uint32_t)g_ppu.reg[0x09] << 24;
    sig ^= (uint32_t)g_wide_battle << 3;
    if (sig != last_sig) {
        hw_log("widescreen: screen mode %d, maps %02X %02X %02X %02X, layers %02X%s", mode, g_ppu.reg[0x07], g_ppu.reg[0x08],
               g_ppu.reg[0x09], g_ppu.reg[0x0A], g_ppu.reg[0x2C], g_wide_overworld ? " (overworld: widened)" : g_wide_battle ? " (battle: background widened)" : " (kept 4:3)");
        last_sig = sig;
    }

    if (g_wide_overworld) {
        g_wide_bg_mask = 0x13;                       /* map layers and sprites; BG3 is text and windows */
    } else if (g_wide_battle) {
        g_wide_bg_mask = 0x03;                       /* battle background; enemies stay as they were */
    } else {
        g_wide_bg_mask = 0x00;                       /* unknown screen: keep it 4:3 */
    }
}

/* Indoors: a room ends in darkness, and only past that darkness can
 * another room appear. Once the frame is drawn, find the darkness: pure
 * black areas big enough to be the space between rooms (a cave entrance or
 * a dark doorway is black too, but small, and belongs to the room). Then on
 * each line walk outward from the original screen edge; once a full tile's
 * width (8 pixels) of that darkness has been crossed, hide the rest of that
 * side. Rooms bigger than the screen, or spanning map sectors, show on as
 * before. */
#define VOID_MIN_AREA 1600              /* pixels; a cave entrance is ~600 */
/* One byte per pixel with a 1-pixel border: 0 black (unvisited), 1 small
 * black area, 2 darkness, 3 not black or border. */
#define CLIP_W (PPU_WIDE_MAX + 2)
static uint8_t  clip_mark[CLIP_W * (224 + 2)];
static uint32_t clip_stack[CLIP_W * (224 + 2)];

/* Turns the black area around p from `from` to `to`; returns its size. */
static int clip_flood(int stride, uint32_t p, uint8_t from, uint8_t to)
{
    int sp = 0, cn = 0;
    clip_stack[sp++] = p;
    clip_mark[p] = to;
    while (sp) {
        uint32_t q = clip_stack[--sp];
        cn++;
        if (clip_mark[q - 1] == from)      { clip_mark[q - 1] = to;      clip_stack[sp++] = q - 1; }
        if (clip_mark[q + 1] == from)      { clip_mark[q + 1] = to;      clip_stack[sp++] = q + 1; }
        if (clip_mark[q - stride] == from) { clip_mark[q - stride] = to; clip_stack[sp++] = q - stride; }
        if (clip_mark[q + stride] == from) { clip_mark[q + stride] = to; clip_stack[sp++] = q + stride; }
    }
    return cn;
}

void wide_clip_frame(int margin, int lines)
{
    if (!g_wide_indoors || margin <= 0) return;
    int w = 256 + 2 * margin, stride = w + 2;
    if (lines > 224) lines = 224;
    uint16_t *f = g_frame_wide;
    memset(clip_mark, 3, (size_t)stride * (size_t)(lines + 2));
    for (int y = 0; y < lines; y++) {
        uint8_t *m = clip_mark + (y + 1) * stride + 1;
        const uint16_t *row = f + y * w;
        for (int x = 0; x < w; x++) if (!row[x]) m[x] = 0;
    }
    for (int y = 0; y < lines; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = (uint32_t)((y + 1) * stride + x + 1);
            if (clip_mark[p]) continue;
            if (clip_flood(stride, p, 0, 1) >= VOID_MIN_AREA)
                clip_flood(stride, p, 1, 2);         /* big enough: darkness between rooms */
        }
    for (int y = 0; y < lines; y++) {
        uint16_t *out = f + y * w;
        const uint8_t *m = clip_mark + (y + 1) * stride + 1;
        int run = 0;
        for (int x = margin - 1; x >= 0; x--) {             /* left side, outward */
            if (run >= 8) { out[x] = 0; continue; }
            run = m[x] == 2 ? run + 1 : 0;
        }
        run = 0;
        for (int x = margin + 256; x < w; x++) {             /* right side, outward */
            if (run >= 8) { out[x] = 0; continue; }
            run = m[x] == 2 ? run + 1 : 0;
        }
    }
}

/* Called by the translated RENDER_SPRITE_TO_OAM just before it checks the
 * high byte of a sprite tile's X position (A = high byte | low byte << 8,
 * after XBA). The game only keeps tiles with X in -256..255. In widescreen on
 * the overworld, tiles just past the right edge (256..255+margin) are kept
 * too, stored with the 9th X bit set, which the renderer draws in the
 * right-hand side area. Off: nothing changes. */
void eb_hook_oam_xhigh(void)
{
    if (g_wide_margin && g_wide_overworld && (cpu.A & 0xFF) == 0x01 && ((cpu.A >> 8) & 0xFF) < g_wide_margin)
        cpu.A = (uint16_t)((cpu.A & 0xFF00) | 0xFF);
}
