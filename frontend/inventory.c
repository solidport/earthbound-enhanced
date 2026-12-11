/* See inventory.h. */
#include "inventory.h"
#include "enhanced.h"
#include "platform.h"
#include "snes_hw.h"
#include "cpu65.h"

#include <stdio.h>
#include <string.h>

#define WR_OPEN_WINDOWS 0x88E4       /* OPEN_WINDOW_TABLE: per window id, its WINDOW_STATS entry, 0xFFFF closed */
#define WR_WINDOW_STATS 0x8650
#define WR_FOCUS_WINDOW 0x8958       /* CURRENT_FOCUS_WINDOW */       /* WINDOW_STATS: 82 bytes each */
#define WIN_STATS_SIZE  82
#define WIN_COMMAND     0x00         /* the pause menu's commands (Talk to, Goods...) */
#define WIN_TEXT        0x01
#define WIN_GOODS       0x02         /* INVENTORY */
#define WIN_GOODS_MENU  0x03         /* INVENTORY_MENU (Use, Give, Drop, Help) */
enum { P_R = 0x0010, P_L = 0x0020, P_A = 0x0080, P_B = 0x8000 };

static ei_pages_t pages;
static int cur_page = -1, cur_slot = -1;
static int pending[9][4];              /* [page][slot]: a save to write the pages of */
static ei_pages_t pending_pages[9][4];
static uint8_t sram_prev[0x2000];
static int sram_known;
static int redraw;                     /* frames into closing and opening Goods again */
static int redraw_to;                  /* where the player was: see goods_state */
static int note_frames;
static char note[48];

static uint16_t w16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }
static int win_open(int id) { return w16(WR_OPEN_WINDOWS + (uint32_t)id * 2) != 0xFFFF; }

static void path(int page, int slot, char *out, size_t cap)
{
    snprintf(out, cap, "%s/goods-page%d-slot%d.bin", EB_SAVE_DIR, page, slot);
}

const ei_pages_t *inv_pages(void) { return &pages; }

void inv_slot(int page, int slot, int in_use)
{
    memset(&pages, 0, sizeof pages);
    cur_page = page; cur_slot = slot;
    if (!in_use || page < 1 || page > 8 || slot < 1 || slot > 3) return;   /* a new game: an empty second page */
    char p[256];
    path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    uint8_t buf[4 + sizeof pages];
    size_t got = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (got == sizeof buf && !memcmp(buf, "EBG1", 4)) {
        memcpy(&pages, buf + 4, sizeof pages);
        for (int c = 0; c < 4; c++) for (int s = 0; s < EI_PAGE_SLOTS; s++)
            if (pages.other[c][s] >= 254) pages.other[c][s] = 0;              /* (not an item) */
        pages.shown &= 1;
        eb_log("goods: page %d of the second-page goods shown, %d goods on the other", pages.shown + 1, ei_other_count(&pages));
    } else eb_log("goods: %s is not a goods page file; starting empty", p);
    {   /* for replays: what the other page held at the start */
        char hex[2 * sizeof pages + 1];
        const uint8_t *b = (const uint8_t *)&pages;
        for (size_t i = 0; i < sizeof pages; i++) snprintf(hex + 2 * i, 3, "%02X", b[i]);
        eb_log("replay: goods pages %s (frame %u)", hex, g_hw.frame);
    }
}

static int write_file(int page, int slot, const ei_pages_t *pg)
{
    char p[256], tmp[260];
    path(page, slot, p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    uint8_t buf[4 + sizeof *pg];
    memcpy(buf, "EBG1", 4);
    memcpy(buf + 4, pg, sizeof *pg);
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("goods: ERROR cannot write %s", tmp); return -1; }
    size_t w = fwrite(buf, 1, sizeof buf, f);
    if (fclose(f) != 0 || w != sizeof buf) { eb_log("goods: ERROR short write"); return -1; }
    remove(p);
    rename(tmp, p);
    return 0;
}

static int slot_used(const uint8_t *sram, int slot)
{
    const uint8_t *b = sram + (size_t)(slot - 1) * 0xA00;
    for (int i = 0x20; i < 0x500; i++) if (b[i]) return 1;
    return 0;
}

void inv_page_switch(void) { sram_known = 0; }

void inv_watch(int page, int in_game)
{
    static int was_in_game;
    if (in_game && !was_in_game && cur_slot >= 1 && cur_slot <= 3 && page == cur_page)
        inv_slot(page, cur_slot, slot_used(g_sram, cur_slot));   /* a save loaded (again, after Restart too): its own pages */
    was_in_game = in_game;
    static int watch_page = -1;
    if (!sram_known || page != watch_page) {                  /* (another save page: its own SRAM, not a save) */
        memcpy(sram_prev, g_sram, sizeof sram_prev);
        sram_known = 1; watch_page = page;
        return;
    }
    if (page < 1 || page > 8) return;
    if (!memcmp(sram_prev, g_sram, sizeof sram_prev)) return;
    for (int sl = 1; sl <= 3; sl++) {
        size_t at = (size_t)(sl - 1) * 0xA00;
        if (!memcmp(sram_prev + at, g_sram + at, 0xA00)) continue;
        if (in_game && sl == cur_slot && page == cur_page) {
            /* the game saved: the second page as it is now goes with it */
            pending[page][sl] = 1;
            pending_pages[page][sl] = pages;
        } else if (!slot_used(g_sram, sl)) {
            pending[page][sl] = 2;                                         /* erased */
        } else {
            /* copied on the file screen: from the slot with the same save */
            for (int from = 1; from <= 3; from++) {
                if (from == sl) continue;
                if (!memcmp(g_sram + (size_t)(from - 1) * 0xA00 + 0x20, g_sram + at + 0x20, 0x500 - 0x20)) {
                    ei_pages_t pg;
                    memset(&pg, 0, sizeof pg);
                    char p[256];
                    path(page, from, p, sizeof p);
                    FILE *f = fopen(p, "rb");
                    uint8_t buf[4 + sizeof pg];
                    if (f) { if (fread(buf, 1, sizeof buf, f) == sizeof buf && !memcmp(buf, "EBG1", 4)) memcpy(&pg, buf + 4, sizeof pg); fclose(f); }
                    pending[page][sl] = 1;
                    pending_pages[page][sl] = pg;
                    break;
                }
            }
        }
    }
    memcpy(sram_prev, g_sram, sizeof sram_prev);
}

void inv_flush(void)
{
    for (int pg = 1; pg <= 8; pg++)
        for (int sl = 1; sl <= 3; sl++) {
            if (!pending[pg][sl]) continue;
            if (pending[pg][sl] == 2) {
                char p[256];
                path(pg, sl, p, sizeof p);
                remove(p);
            } else if (pending_pages[pg][sl].shown || ei_other_count(&pending_pages[pg][sl])) {
                if (write_file(pg, sl, &pending_pages[pg][sl]) == 0) eb_log("goods: second page saved with page %d slot %d", pg, sl);
            } else {
                char p[256];                                          /* nothing on it, page 1 shown: no file needed */
                path(pg, sl, p, sizeof p);
                remove(p);
            }
            pending[pg][sl] = 0;
        }
}

/* where in the pause menu the player is: 0 choosing a command, 1 choosing
 * whose goods (several in the party), 2 in a goods list; -1 elsewhere. The
 * small "Who?"/"Which?" window (0x28) tells the last two apart: its text
 * ends a tile further on for "Which?" */
#define WIN_WHO_WHICH 0x28
static int goods_state(void)
{
    if (!win_open(WIN_COMMAND) || win_open(WIN_TEXT) || win_open(WIN_GOODS_MENU)) return -1;
    uint16_t focus = w16(WR_FOCUS_WINDOW);
    if (!win_open(WIN_GOODS)) return focus == WIN_COMMAND ? 0 : -1;
    if (focus != WIN_GOODS) return -1;
    uint16_t e = w16(WR_OPEN_WINDOWS + WIN_WHO_WHICH * 2);
    if (e >= 8) return 2;                                   /* (one in the party: straight to the list) */
    return w16(WR_WINDOW_STATS + e * WIN_STATS_SIZE + 14) >= 4 ? 2 : 1;
}

/* the pause menu, choosing a command or browsing goods (the window in
 * focus is one of those two): where L and R flip. Not with an item's own
 * menu, Equip, PSI or anything else open over it, whose lists would no
 * longer match */
static int pause_goods(int *goods_list)
{
    if (!win_open(WIN_COMMAND) || win_open(WIN_TEXT) || win_open(WIN_GOODS_MENU)) return 0;
    uint16_t focus = w16(WR_FOCUS_WINDOW);
    int list = win_open(WIN_GOODS);
    if (list ? focus != WIN_GOODS : focus != WIN_COMMAND) return 0;
    *goods_list = list;
    return 1;
}

static void say(const char *t) { snprintf(note, sizeof note, "%s", t); note_frames = 120; }

uint16_t inv_pad(uint16_t pad, int in_game, int battle)
{
    static uint16_t prev;
    uint16_t pressed = (uint16_t)(pad & ~prev);
    prev = pad;
    if (note_frames > 0) note_frames--;
    if (redraw) {
        /* Goods again, so the list shows the other page: B closes it, then A
         * (once or twice: the commands, the choice of character) brings back
         * where the player was, each once the menu has settled and listens */
        static int settle, presses, last;
        int f = redraw++, st = goods_state();
        if (f < 2) { settle = 0; presses = 0; last = -9; return P_B; }
        if (redraw > 200 || win_open(WIN_TEXT)) { redraw = 0; return 0; }      /* (gave up: the player carries on) */
        if (f < 6) return 0;
        if (st == redraw_to && presses > 0) { redraw = 0; return 0; }           /* back where they were */
        if (st == redraw_to && f > 30) { redraw = 0; return 0; }                /* (B wasn't taken: nothing to do) */
        if (st != last) { last = st; settle = 0; return 0; }
        settle++;
        if (st >= 0 && st < redraw_to && presses < 4) {
            if (settle == 10 || settle == 11) { if (settle == 11) presses++; return P_A; }
            if (settle >= 40) settle = 0;                                        /* not listening yet: again */
        } else if (settle > 60) redraw = 0;                                      /* somewhere else: leave it */
        return 0;
    }
    int list;
    if (!in_game || battle || cur_slot < 1 || !pause_goods(&list)) return pad;
    if (pressed & (P_L | P_R)) {
        int who = ei_flip(g_rom, g_wram, &pages);
        if (who) {
            char name[8];
            ei_char_name(g_wram, who, name, sizeof name);
            char t[48];
            snprintf(t, sizeof t, "%s's goods won't all fit there", name);
            say(t);
            eb_log("goods: no page flip: %s would have too many", name);
        } else {
            char t[48];
            snprintf(t, sizeof t, "Goods page %d", pages.shown + 1);
            say(t);
            eb_log("replay: goods page flip (frame %u)", g_hw.frame);
            if (list) { redraw_to = goods_state(); if (redraw_to < 1) redraw_to = 2; redraw = 1; }
        }
    }
    return (uint16_t)(pad & ~(P_L | P_R));      /* (L would choose an item, as A does) */
}

int inv_has_overlay(void)
{
    int list;
    return note_frames > 0 || (cur_slot >= 1 && pause_goods(&list) && list);
}

void inv_draw(uint16_t *buf, int width)
{
    int list = 0;
    int show = cur_slot >= 1 && pause_goods(&list) && list;
    if (!show && note_frames <= 0) return;
    char t[64];
    if (note_frames > 0) snprintf(t, sizeof t, "%s", note);
    else snprintf(t, sizeof t, "Page %d of 2   L/R", pages.shown + 1);
    /* on the goods window's top edge, at its right (its title, the
     * character's name, is at the left) */
    int tw = (int)strlen(t) * 6 + 6, x = 248 - tw, y = 4;
    uint16_t ent = w16(WR_OPEN_WINDOWS + WIN_GOODS * 2);
    if (ent != 0xFFFF && ent < 8) {
        uint32_t st = WR_WINDOW_STATS + (uint32_t)ent * WIN_STATS_SIZE;
        int wx = w16(st + 6), wy = w16(st + 8), ww = w16(st + 10);
        x = (wx + ww) * 8 - tw - 6; y = wy * 8 - 5;
        if (y < 1) y = 1;
    }
    x += (width - 256) / 2;
    eb_draw_tag(buf, width, x, y, t);
}
