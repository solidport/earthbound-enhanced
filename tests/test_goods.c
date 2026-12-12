/* frontend/inventory.c's second page of goods: kept with each save (written
 * when the game saves, copied and erased with the slot on the file screen),
 * loaded with the slot. Needs the ROM (EB_ROM) for which goods are pinned;
 * skipped without it. Runs in a scratch folder (./saves). */
#include "inventory.h"
#include "cpu65.h"
#include "snes_hw.h"
#include "enhanced.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#endif

uint8_t g_wram[0x20000];
const uint8_t *g_rom;
uint8_t g_sram[0x2000];
uint16_t g_frame[256 * 224];                 /* (the picture: the goods window still or not) */
hw_t g_hw;
int (*g_eb_goods)(int what, int a, int x);
void eb_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); printf("\n"); }
void eb_draw_tag(uint16_t *b, int w, int x, int y, const char *t) { (void)b; (void)w; (void)x; (void)y; (void)t; }

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static int exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static void use_slot(int slot) { memset(g_sram + (slot - 1) * 0xA00 + 0x100, slot, 16); }   /* a save there */

int main(void)
{
    const char *path = getenv("EB_ROM");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) { printf("test_goods: skipped (no EB_ROM)\n"); return 0; }
    static uint8_t rom[0x400000];
    size_t len = fread(rom, 1, sizeof rom, f);
    fclose(f);
    g_rom = rom + (len % 0x8000 == 512 ? 512 : 0);
    mkdir("saves", 0755);
    remove("saves/goods-page1-slot1.bin"); remove("saves/goods-page1-slot2.bin");

    /* slot 1 in play: Ness with goods */
    use_slot(1);
    uint8_t *ness = g_wram + EI_PARTY_CHARS;
    uint8_t inv[14] = { 99, 95, 101, 113, 0 };
    memcpy(ness + EI_ITEMS, inv, 14);
    g_wram[EI_PARTY] = 1;
    inv_slot(1, 1, 1);
    inv_watch(1, 1);                                  /* (learns the save as it is) */
    ei_pages_t *pg = (ei_pages_t *)inv_pages();
    pg->other[0][0] = 99; pg->other[0][1] = 95;       /* two goods spilled into the bag */
    /* not saved: no file */
    inv_watch(1, 1); inv_flush();
    CHECK(!exists("saves/goods-page1-slot1.bin"));
    /* the game saves */
    g_sram[0x200] ^= 1;
    inv_watch(1, 1); inv_flush();
    CHECK(exists("saves/goods-page1-slot1.bin"));
    /* more in the bag after the save, not saved again: the file keeps the save's state */
    pg->other[0][2] = 101;
    inv_watch(1, 1); inv_flush();
    inv_slot(1, 1, 1);                                /* loaded again */
    CHECK(inv_pages()->shown == 0 && ei_other_count(inv_pages()) == 2 && inv_pages()->other[0][0] == 99);
    /* the file screen copies slot 1 to slot 2 */
    inv_slot(1, 0, 0);
    memcpy(g_sram + 0xA00, g_sram, 0xA00);
    inv_watch(1, 0); inv_flush();
    CHECK(exists("saves/goods-page1-slot2.bin"));
    inv_slot(1, 2, 1);
    CHECK(inv_pages()->other[0][0] == 99 && inv_pages()->shown == 0);
    /* and erases slot 1 */
    inv_slot(1, 0, 0);
    memset(g_sram, 0, 0xA00);
    inv_watch(1, 0); inv_flush();
    CHECK(!exists("saves/goods-page1-slot1.bin"));
    /* a new game in an empty slot starts with an empty second page, file or not */
    inv_slot(1, 2, 0);
    CHECK(ei_other_count(inv_pages()) == 0 && inv_pages()->shown == 0);
    /* another save page switched in (its own SRAM) is not a save */
    inv_slot(1, 2, 1);
    memset(g_sram, 0x55, sizeof g_sram);
    inv_watch(2, 1); inv_flush();
    CHECK(!exists("saves/goods-page2-slot2.bin"));
    /* a file from 0.9.4 saved with page 2 shown (the pinned on both): the
     * save loads with page 1 in hand and the rest in the bag */
    {
        remove("saves/goods-page1-slot3.bin");
        uint8_t buf[4 + EI_PAGES_FILE];
        memset(buf, 0, sizeof buf);
        memcpy(buf, "EBG1", 4);
        buf[4 + 0] = 99; buf[4 + 1] = 95;                 /* Ness's page 1 goods, away */
        buf[4 + EI_PAGES_FILE - 1] = 1;                    /* page 2 shown */
        FILE *o = fopen("saves/goods-page1-slot3.bin", "wb");
        fwrite(buf, 1, sizeof buf, o); fclose(o);
        memset(g_sram, 0, sizeof g_sram);
        use_slot(3);
        inv_slot(1, 3, 1);
        inv_watch(1, 0);
        uint8_t v[14] = { 1, 17, 113, 0 };                /* as page 2 showed: badge, bat (equipped), a good */
        memcpy(ness + EI_ITEMS, v, 14);
        ness[EI_EQUIP] = 2;
        inv_watch(1, 1);                                   /* the save is loaded */
        CHECK(inv_pages()->shown == 0);
        CHECK(ness[EI_ITEMS] == 1 && ness[EI_ITEMS + 1] == 17 && ness[EI_ITEMS + 2] == 99 && ness[EI_ITEMS + 3] == 95 && ness[EI_EQUIP] == 2);
        CHECK(inv_pages()->other[0][0] == 113 && inv_pages()->other[0][1] == 0);
    }
    printf(fails ? "test_goods: %d failed\n" : "test_goods: all passed\n", fails);
    return fails != 0;
}
