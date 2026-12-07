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
 * Here we do the same thing for the few extra columns on each side, writing
 * straight into the tile maps once per frame. The game never reads these
 * columns, so its behaviour is unchanged; only more of the picture is shown.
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

#define OW_BG1_MAP 0x3800                  /* VRAM word address, 64x32 */
#define OW_BG2_MAP 0x5800

uint8_t g_wide_bg_mask = 0x1F;             /* BG1-4 (bits 0-3) and sprites (bit 4) widened */
int g_wide_overworld;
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

static void fill_column(int tx, int ty0, int rows, int bg2)
{
    for (int ty = ty0; ty < ty0 + rows; ty++) {
        uint16_t e = map_entry(tx, ty);
        g_ppu.vram[vram_index(OW_BG1_MAP, tx, ty) & 0x7FFF] = e;
        if (bg2)
            g_ppu.vram[vram_index(OW_BG2_MAP, tx, ty) & 0x7FFF] = (uint16_t)(((e & 0x3FF) < 384) ? (e | 0x2000) : 0);
    }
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
    if (!g_wide_margin) { g_wide_bg_mask = 0x1F; return; }

    /* log each new kind of screen, to learn which ones can be widened */
    static uint32_t last_sig;
    uint32_t sig = (uint32_t)mode | (uint32_t)g_ppu.reg[0x07] << 8 | (uint32_t)g_ppu.reg[0x08] << 16 | (uint32_t)g_ppu.reg[0x09] << 24;
    if (sig != last_sig) {
        hw_log("widescreen: screen mode %d, maps %02X %02X %02X %02X, layers %02X%s", mode, g_ppu.reg[0x07], g_ppu.reg[0x08],
               g_ppu.reg[0x09], g_ppu.reg[0x0A], g_ppu.reg[0x2C], g_wide_overworld ? " (overworld: widened)" : " (kept 4:3)");
        last_sig = sig;
    }

    if (g_wide_overworld) {
        g_wide_bg_mask = 0x13;                       /* map layers and sprites; BG3 is text and windows */
        int cols = (g_wide_margin + 7) / 8 + 1;
        int left = g_ppu.hofs[0] >> 3, top = (g_ppu.vofs[0] >> 3) - 1;
        int bg2 = g_wram[PHOTO_MAP_MODE] == 0;
        for (int k = 1; k <= cols; k++) {
            fill_column(left - k, top, 30, bg2);
            fill_column(left + 32 + k, top, 30, bg2);
        }
    } else {
        g_wide_bg_mask = 0x00;                       /* unknown screen: keep it 4:3 */
    }
}
