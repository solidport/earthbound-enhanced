/* See inventory.h. */
#include "inventory.h"
#include "enhanced.h"
#include "platform.h"
#include "snes_hw.h"
#include "cpu65.h"

#include <stdio.h>
#include <string.h>

#define WR_OPEN_WINDOWS 0x88E4       /* OPEN_WINDOW_TABLE: per window id, its WINDOW_STATS entry, 0xFFFF closed */
#define WR_WINDOW_HEAD  0x88E0       /* WINDOW_HEAD: the first open window, 0xFFFF none */
#define WR_WINDOW_STATS 0x8650
#define WR_FOCUS_WINDOW 0x8958       /* CURRENT_FOCUS_WINDOW */       /* WINDOW_STATS: 82 bytes each */
#define WIN_STATS_SIZE  82
#define WIN_COMMAND     0x00         /* the pause menu's commands (Talk to, Goods...) */
#define WIN_TEXT        0x01
#define WIN_GOODS       0x02         /* INVENTORY */
#define WIN_GOODS_MENU  0x03         /* INVENTORY_MENU (Use, Give, Drop, Help) */
enum { P_R = 0x0010, P_L = 0x0020, P_A = 0x0080, P_RIGHT = 0x0100, P_LEFT = 0x0200, P_B = 0x8000 };

static ei_pages_t pages;
static int cur_page = -1, cur_slot = -1;
static int pending[9][4];              /* [page][slot]: a save to write the pages of */
static ei_pages_t pending_pages[9][4];
static uint8_t sram_prev[0x2000];
static int sram_known;
static int redraw;                     /* frames into closing and opening Goods again */
static int redraw_to;                  /* where the player was: see goods_state */
static int redraw_char;                /* and whose goods they had (1..4; 0: anyone's) */
static int note_frames;
/* an empty page: the game won't open Goods on someone with no goods, so an
 * empty page is shown by covering the list with the same window, empty */
static int empty_page;                 /* 0 none, else the page shown empty (1 or 2) */
static int empty_from_who;             /* opened from the choice of whose (page 2 shown): B goes back there */
static char note[64];

static uint16_t w16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }
static int win_open(int id) { return w16(WR_OPEN_WINDOWS + (uint32_t)id * 2) != 0xFFFF; }

static void path(int page, int slot, char *out, size_t cap)
{
    snprintf(out, cap, "%s/goods-page%d-slot%d.bin", EB_SAVE_DIR, page, slot);
}

const ei_pages_t *inv_pages(void) { return &pages; }

void (*inv_save_news)(int what, int page, int slot, int from);

static void log_pages(void)
{   /* for replays: what the bag held at the start */
    char hex[2 * EI_PAGES_FILE + 1];
    const uint8_t *b = (const uint8_t *)&pages;
    for (size_t i = 0; i < EI_PAGES_FILE; i++) snprintf(hex + 2 * i, 3, "%02X", b[i]);
    eb_log("replay: goods pages %s (frame %u)", hex, g_hw.frame);
}

void inv_slot(int page, int slot, int in_use)
{
    memset(&pages, 0, sizeof pages);
    cur_page = page; cur_slot = slot;
    if (inv_save_news) inv_save_news(0, page, slot, in_use);
    if (!in_use || page < 1 || page > 8 || slot < 1 || slot > 3) { log_pages(); return; }   /* a new game: an empty second page */
    char p[256];
    path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) { log_pages(); return; }                  /* (no page 2 kept with this save) */
    uint8_t buf[4 + EI_PAGES_FILE];
    size_t got = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (got == sizeof buf && !memcmp(buf, "EBG1", 4)) {
        memcpy(&pages, buf + 4, EI_PAGES_FILE);
        for (int c = 0; c < 4; c++) for (int s = 0; s < EI_PAGE_SLOTS; s++)
            if (pages.other[c][s] >= 254) pages.other[c][s] = 0;              /* (not an item) */
        pages.shown &= 1;
        eb_log("goods: %d goods on page 2%s", ei_other_count(&pages), pages.shown ? " (saved by 0.9.3 or 0.9.4 with page 2 shown)" : "");
    } else eb_log("goods: %s is not a goods page file; starting empty", p);
    log_pages();
}

static int write_file(int page, int slot, const ei_pages_t *pg)
{
    char p[256], tmp[260];
    path(page, slot, p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    uint8_t buf[4 + EI_PAGES_FILE];
    memcpy(buf, "EBG1", 4);
    memcpy(buf + 4, pg, EI_PAGES_FILE);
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
    if (in_game && !was_in_game && cur_slot >= 1 && cur_slot <= 3 && page == cur_page) {
        inv_slot(page, cur_slot, slot_used(g_sram, cur_slot));   /* a save loaded (again, after Restart too): its own pages */
        if (ei_bag_load(g_rom, g_wram, &pages))                  /* (kept by 0.9.3 or 0.9.4 with page 2 shown) */
            eb_log("replay: goods back to page 1, as saved by 0.9.4 (frame %u)", g_hw.frame);
    }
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
            if (pages.shown) eb_log("goods: ERROR the game saved with page 2 shown");
            if (inv_save_news) inv_save_news(1, page, sl, 0);
        } else if (!slot_used(g_sram, sl)) {
            pending[page][sl] = 2;                                         /* erased */
            if (inv_save_news) inv_save_news(2, page, sl, 0);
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
                    uint8_t buf[4 + EI_PAGES_FILE];
                    if (f) { if (fread(buf, 1, sizeof buf, f) == sizeof buf && !memcmp(buf, "EBG1", 4)) memcpy(&pg, buf + 4, EI_PAGES_FILE); fclose(f); }
                    pending[page][sl] = 1;
                    pending_pages[page][sl] = pg;
                    if (inv_save_news) inv_save_news(3, page, sl, from);
                    break;
                }
            }
        }
    }
    memcpy(sram_prev, g_sram, sizeof sram_prev);
}

void inv_saved_now(int page, int slot, const ei_pages_t *pg)
{
    if (page < 1 || page > 8 || slot < 1 || slot > 3) return;
    pending[page][slot] = 1;
    pending_pages[page][slot] = pg ? *pg : pages;
    if (inv_save_news) inv_save_news(1, page, slot, 0);
    if (page == cur_page && sram_known) memcpy(sram_prev, g_sram, sizeof sram_prev);   /* (not taken for a copy later) */
}

void inv_flush(void)
{
    if (inv_save_news) inv_save_news(4, 0, 0, 0);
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

/* the pause menu's Goods, in focus (the list, or the choice of whose):
 * where L and R turn the page. Not with an item's own menu or a message
 * open over it, whose lists would no longer match */
static int in_goods(void)
{
    if (!win_open(WIN_COMMAND) || !win_open(WIN_GOODS) || win_open(WIN_TEXT) || win_open(WIN_GOODS_MENU)) return 0;
    return w16(WR_FOCUS_WINDOW) == WIN_GOODS;
}

/* Goods shut and nothing going on (the commands only, or no menu): page 1
 * goes back in hand */
static int goods_shut(void)
{
    if (win_open(WIN_GOODS) || win_open(WIN_TEXT) || win_open(WIN_GOODS_MENU)) return 0;
    return !win_open(WIN_COMMAND) || w16(WR_FOCUS_WINDOW) == WIN_COMMAND;
}

static void say(const char *t) { snprintf(note, sizeof note, "%s", t); note_frames = 150; }

/* whose goods the list shows: the goods window's title is their name */
static int list_char(void)
{
    uint16_t e = w16(WR_OPEN_WINDOWS + WIN_GOODS * 2);
    if (e >= 8) return 0;
    const uint8_t *title = g_wram + WR_WINDOW_STATS + (uint32_t)e * WIN_STATS_SIZE + 60;
    for (int ch = 1; ch <= 4; ch++) {
        const uint8_t *name = g_wram + EI_PARTY_CHARS + (uint32_t)(ch - 1) * EI_CHAR_SIZE;
        int k = 0;
        while (k < 5 && name[k] && title[k] == name[k]) k++;
        if (k > 0 && (k == 5 || !name[k]) && !title[k]) return ch;
    }
    return 0;
}

/* the page L/R would turn to holds nothing for ch (0: for anyone in the
 * party). The game won't open Goods on someone with no goods, so it isn't
 * turned to */
static int other_empty_shown(int ch)
{
    const uint8_t *it = g_wram + EI_PARTY_CHARS + (uint32_t)(ch - 1) * EI_CHAR_SIZE + EI_ITEMS;
    for (int s2 = 0; s2 < EI_PAGE_SLOTS; s2++) if (it[s2]) return 0;
    return 1;
}
static int other_empty(int ch)
{
    int chars[4], n = ch ? 1 : ei_party(g_wram, chars);
    if (ch) chars[0] = ch;
    for (int i = 0; i < n; i++)
        for (int s2 = 0; s2 < EI_PAGE_SLOTS; s2++)
            if (pages.other[chars[i] - 1][s2]) return 0;
    return 1;
}

#ifdef EB_DEV_TESTS
/* development builds: every good there is, counted (page 1, page 2,
 * Escargo Express, deliveries), so a test sees none made or lost */
static void census(const char *why)
{
    uint16_t c[256];
    ei_counts_all(g_wram, &pages, c);
    uint32_t h = 2166136261u, n = 0;
    for (int i = 1; i < 256; i++) { n += c[i]; h = (h ^ c[i]) * 16777619u; }
    eb_log("dev: goods census %s: %u goods, %08X (page %d)", why, (unsigned)n, (unsigned)h, pages.shown + 1);
}
#else
#define census(w) ((void)0)
#endif

static void flip(void)
{
    census("before turning");
    if (pages.shown) ei_bag_hide(g_wram, &pages); else ei_bag_show(g_wram, &pages);
    eb_log("replay: goods page flip (frame %u)", g_hw.frame);
    census("after turning");
}

/* ---- a script's choice of goods (a shop's Sell, Escargo Express, giving
 * something away): the list the script showed, whose and in which window.
 * L or R turn its page (the game's own code draws it again); a good chosen
 * from page 2 comes to page 1 first, so the script only ever sees page 1 */
static int sc_char, sc_win = -1;
static uint32_t sc_seen;               /* the frame its choice last listened (for the page tag) */
static int sc_turn;                    /* L or R pressed in it: turn the page when the menu returns */
static int sc_listening(void)
{
    return sc_win >= 0 && win_open(sc_win) && w16(WR_FOCUS_WINDOW) == (uint16_t)sc_win && g_hw.frame - sc_seen < 4;
}
static int script_goods(int what, int a, int x)
{
    switch (what) {
    case 4:                                             /* shown: whose goods, which window */
        sc_char = a & 0xFF; sc_win = (a & 0xFF) >= 1 && (a & 0xFF) <= 4 ? (x & 0xFF) : -1;
        return a;
    case 5:                                             /* a menu checks A and L: is it ours, and L or R? */
        if (sc_win < 0 || x != sc_win || !win_open(sc_win)) return 0;
        sc_seen = g_hw.frame;
        if (!(a & (P_L | P_R))) return 0;
        sc_turn = 1;
        eb_log("goods: %s in a script's list of goods (window %d)", (a & P_R) ? "R" : "L", sc_win);
        return 1;
    case 6: {                                           /* chosen: a (0 none, else the 1-based place in the list) */
        if (sc_turn || pages.shown) eb_log("goods: a script's list of goods answered %d%s", a, sc_turn ? " (page turn)" : "");
        if (sc_turn) {
            sc_turn = 0;
            if (pages.shown) {
                flip();
                say("Goods page 1");
                return -1;                              /* (page 1 drawn again, chosen from again) */
            }
            if (other_empty(sc_char)) {
                say("Nothing on page 2");
                eb_log("goods: page 2 (empty) in a script's list: page 1 stays");
                return -2;                              /* (chosen from again, as it is) */
            }
            flip();
            say("Goods page 2");
            eb_log("goods: page 2 in a script's list (window %d)", sc_win);
            return -1;
        }
        if (!pages.shown) return a;
        if (a <= 0) { flip(); return 0; }               /* (none chosen: page 1 back as it was) */
        uint8_t hand0[EI_PAGE_SLOTS];
        memcpy(hand0, pages.other[sc_char - 1], EI_PAGE_SLOTS);
        census("before a good comes from page 2 for a script");
        int s = ei_bag_take(g_rom, g_wram, &pages, sc_char, a - 1);
        if (s < 0) {                                    /* page 1 can't take it (all of it must stay) */
            flip();
            say("No room on page 1");
            return -1;
        }
        char it[32], g2[32], t[64];
        ei_name(g_rom, g_wram[EI_PARTY_CHARS + (uint32_t)(sc_char - 1) * EI_CHAR_SIZE + EI_ITEMS + s], it, sizeof it);
        if (hand0[s]) {
            ei_name(g_rom, hand0[s], g2, sizeof g2);
            snprintf(t, sizeof t, "%s went to page 2", g2);
            eb_log("goods: %s from page 2 for a script, %s went to page 2", it, g2);
        } else {
            snprintf(t, sizeof t, "%s now on page 1", it);
            eb_log("goods: %s from page 2 for a script", it);
        }
        say(t);
        census("after a good came from page 2 for a script");
        return s + 1;
    }
    case 7:
        return (sc_char & 0xFF) | (sc_win & 0xFF) << 8;
    }
    return a;
}

/* the game's code asks (game_hooks.c, ei_bag_hook) */
static int stale;                      /* page 1 back while Goods showed page 2: its list is old */
static int goods_hook(int what, int a, int x)
{
    if (what >= 4) return cur_slot >= 1 ? script_goods(what, a, x) : (what == 5 || what == 7 ? 0 : a);
    if (cur_slot < 1) return what == 3 ? x : a;
    int was = pages.shown, mv, mc;
    if (what >= 2) census(what == 2 ? "before a good is given" : "before a good is used");
    uint8_t hand0[EI_PAGE_SLOTS] = { 0 };               /* page 1, held aside while page 2 shows */
    if (what == 3 && pages.shown && (a & 0xFF) >= 1 && (a & 0xFF) <= 4) memcpy(hand0, pages.other[(a & 0xFF) - 1], EI_PAGE_SLOTS);
    int r = ei_bag_hook(g_rom, g_wram, &pages, what, a, x, &mv, &mc);
    if (what >= 2) census("after the bag's part");
#ifdef EB_DEV_TESTS
    if (what == 1) eb_log("dev: room check: the game said %d, now %d", a, r);
#endif
    if (was && !pages.shown) stale = 1;
    if (mv && mc > 0) {
        char name[8], it[32], t[64];
        ei_char_name(g_wram, mc, name, sizeof name);
        ei_name(g_rom, mv, it, sizeof it);
        snprintf(t, sizeof t, "%s: %s to page 2", name, it);
        say(t);
        eb_log("goods: %s's %s went to page 2 (page 1 full)", name, it);
    } else if (mv) {                                    /* taken out of page 2 to be used */
        char it[32], t[64];
        ei_name(g_rom, mv, it, sizeof it);
        eb_log("goods: %s taken from page 2 to page 1", it);
        int gone = r >= 1 && r <= EI_PAGE_SLOTS ? hand0[r - 1] : 0;   /* page 1 was full: what went to page 2 instead */
        if (gone) {
            char g2[32];
            ei_name(g_rom, gone, g2, sizeof g2);
            snprintf(t, sizeof t, "%s went to page 2", g2);
            eb_log("goods: %s went to page 2 to make room", g2);
        } else snprintf(t, sizeof t, "%s now on page 1", it);
        say(t);
    }
    return r;
}

/* page 2 shown: a good given with the game's Give (page 2 to page 2, as the
 * game sees it) goes on to its new owner's page 1 if there is room there.
 * Seen a frame later, once the Give is over (its message already shown):
 * each one's goods as they were, and page 1 held aside, to tell it by */
static void given_check(int ok)
{
    static uint8_t rows[4][EI_PAGE_SLOTS], held[4][EI_PAGE_SLOTS];
    static int known;
    if (!ok || !pages.shown) { known = 0; return; }
    if (known && !memcmp(held, pages.other, sizeof held)) {    /* (page 1 changed: a page turned, not a Give) */
        int to, from, id = ei_bag_given(g_wram, &pages, (const uint8_t (*)[EI_PAGE_SLOTS])rows, &to, &from);
        if (id) {
            char name[8], it[32], t[64];
            ei_char_name(g_wram, to, name, sizeof name);
            ei_name(g_rom, id, it, sizeof it);
            snprintf(t, sizeof t, "%s: %s to page 1", name, it);
            say(t);
            eb_log("goods: %s given from page 2 went to %s's page 1", it, name);
            if (to == from) stale = 1;                  /* (to oneself: the list shown had it last) */
            census("after a given good went to page 1");
        }
    }
    for (int c = 1; c <= 4; c++) memcpy(rows[c - 1], g_wram + EI_PARTY_CHARS + (uint32_t)(c - 1) * EI_CHAR_SIZE + EI_ITEMS, EI_PAGE_SLOTS);
    memcpy(held, pages.other, sizeof held);
    known = 1;
}

int inv_redrawing(void) { return redraw != 0; }
uint32_t inv_goods_print(const uint16_t *pic)
{
    uint16_t ent = w16(WR_OPEN_WINDOWS + WIN_GOODS * 2);
    if (ent >= 8 || !pic) return 0;
    uint32_t st = WR_WINDOW_STATS + (uint32_t)ent * WIN_STATS_SIZE;
    int x0 = w16(st + 6) * 8, y0 = w16(st + 8) * 8;
    int x1 = (w16(st + 6) + w16(st + 10) + 2) * 8, y1 = (w16(st + 8) + w16(st + 12) + 2) * 8;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 256) x1 = 256;
    if (y1 > 224) y1 = 224;
    uint32_t h = 2166136261u;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) h = (h ^ pic[y * 256 + x]) * 16777619u;
    return h | 1;
}
int inv_goods_ink(const uint16_t *pic)
{
    uint16_t ent = w16(WR_OPEN_WINDOWS + WIN_GOODS * 2);
    if (ent >= 8 || !pic) return 0;
    uint32_t st = WR_WINDOW_STATS + (uint32_t)ent * WIN_STATS_SIZE;
    /* inside the border, below the title (the name on the top edge) */
    int x0 = w16(st + 6) * 8 + 8, y0 = w16(st + 8) * 8 + 12;
    int x1 = (w16(st + 6) + w16(st + 10) + 1) * 8, y1 = (w16(st + 8) + w16(st + 12) + 1) * 8;
    if (x0 < 0 || y0 < 0 || x1 > 256 || y1 > 224 || x1 <= x0 + 4 || y1 <= y0 + 4) return 0;
    uint16_t bg = pic[(y0 + 2) * 256 + x0 + 2];
    int n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) n += pic[y * 256 + x] != bg;
    return n;
}
static int tag_x = -1, tag_y;          /* where the page tag was last drawn on the goods window (kept while it's redrawn) */

uint16_t inv_pad(uint16_t pad, int in_game, int battle)
{
    static uint16_t prev;
    uint16_t pressed = (uint16_t)(pad & ~prev);
    prev = pad;
    g_eb_goods = goods_hook;
    if (note_frames > 0) note_frames--;
    given_check(in_game && !battle && cur_slot >= 1);
    if (redraw) {
        /* Goods again, so the list shows the other page: B closes it, then A
         * (once or twice: the commands, the choice of character) brings back
         * where the player was, each once the menu has settled and listens */
        static int settle, presses, last, last_ch, moves, right_at, right_left, still;
        static uint32_t last_print;
        int f = redraw++, st = goods_state();
        if (f < 2) { settle = 0; presses = 0; last = -9; last_ch = -1; moves = 0; right_at = -100; right_left = 0; still = 0; return P_B; }
        if (f == 2) { settle = 0; presses = 0; last = -9; last_ch = -1; moves = 0; right_at = -100; right_left = 0; still = 0; }   /* (started here: no B) */
        {   /* the goods window's picture: still (its list printed) or not */
            uint32_t p = inv_goods_print(g_frame);
            still = p == last_print ? still + 1 : 0;
            last_print = p;
        }
        if (redraw > 240 || win_open(WIN_TEXT)) { redraw = 0; return 0; }      /* (gave up: the player carries on) */
        if (f < 6) return 0;
        /* choosing whose: the same one as before (the game starts at the
         * first in the party), then into their list if they were in it */
        int ch = st == 1 ? list_char() : 0;
        int at_char = !redraw_char || st != 1 || ch == redraw_char || moves >= 6;
        if (st == redraw_to && presses > 0 && at_char) { redraw = 0; return 0; }   /* back where they were */
        if (st == redraw_to && f > 30 && at_char) { redraw = 0; return 0; }    /* (B wasn't taken: nothing to do) */
        if (st != last) { last = st; settle = 0; last_ch = ch; return 0; }
        settle++;
        if (st == 1 && !at_char) {
            if (ch != last_ch) { last_ch = ch; settle = 0; right_at = -100; right_left = 0; return 0; }   /* (moved: settle again) */
            /* the choice of whose listens once the first one's list has
             * printed: Right then (two frames), and again if it wasn't taken */
            if (right_left > 0) { if (--right_left == 0) moves++; return P_RIGHT; }
            int ready = settle >= 12 && (still >= 4 || settle >= 60);          /* (never still: on anyway) */
            if (ready && (right_at < 0 || settle - right_at >= 30)) {
                right_at = settle; right_left = 1;
                eb_log("goods: back to whoever's: Right (settle %d, still %d, frame %u)", settle, still, g_hw.frame);
                return P_RIGHT;
            }
            return 0;
        }
        if (st >= 0 && st < redraw_to && presses < 3) {
            if (settle == 10 || settle == 11) { if (settle == 11) presses++; return P_A; }
            if (settle >= 40) settle = 0;                                        /* not listening yet: again */
        } else if (settle > 60) redraw = 0;                                      /* somewhere else: leave it */
        return 0;
    }
    /* page 2 only while Goods is open: shut, and page 1 is back (after a
     * few quiet frames, so whatever was done with a good is finished) */
    static int quiet;
    if (sc_win >= 0 && !win_open(sc_win)) sc_win = -1;   /* a script's list closed */
    int sc_open = sc_win >= 0;
    if (pages.shown && in_game && (battle || (goods_shut() && !sc_open))) {   /* (not in game: the pages are read again on loading) */
        if (++quiet >= 4) { flip(); quiet = 0; stale = 0; }
    } else quiet = 0;
    if (!win_open(WIN_GOODS)) {
        stale = 0;
        if (note_frames > 0 && !sc_open && !strncmp(note, "Goods page", 10)) note_frames = 0;   /* (Goods shut: which page no longer matters) */
    }
    if (!in_game || battle || cur_slot < 1) return pad;
    {   /* room on page 1 again: goods come back from page 2, once no window
         * at all has been open for a moment (nothing being said or chosen) */
        static int calm;
        if (pages.shown || redraw || empty_page || w16(WR_WINDOW_HEAD) != 0xFFFF) calm = 0;
        else if (++calm >= 20) {
            calm = 0;
            int first, whose, n = ei_bag_backfill(g_wram, &pages, &first, &whose);
            if (n) {
                char it[32], t[64];
                ei_name(g_rom, first, it, sizeof it);
                if (n == 1) snprintf(t, sizeof t, "%s back on page 1", it);
                else snprintf(t, sizeof t, "%d goods back on page 1", n);
                say(t);
                eb_log("goods: %d back from page 2 to page 1 (first: %s)", n, it);
                census("after goods came back");
            }
        }
    }
    if (stale && in_goods() && goods_state() == 2) {                 /* (a good taken out of page 2: the list again) */
        stale = 0; redraw_to = 2; redraw_char = list_char(); redraw = 1;
        return (uint16_t)(pad & ~(P_L | P_R | P_A | P_B));
    }
    if (!in_goods()) { empty_page = 0; return pad; }
    if (empty_page) {
        /* the empty page: L or R turn back, B leaves it as it leaves a list */
        uint16_t out = 0;
        if (pressed & (P_L | P_R)) {
            eb_log("goods: page %d (empty) closed: L/R", empty_page);
            empty_page = 0;
            note_frames = 0;
            if (empty_from_who) {                     /* page 1 of the same one's goods: turn, then open their list */
                flip();
                say(pages.shown ? "Goods page 2" : "Goods page 1");
                redraw_to = 2; redraw_char = 0; redraw = 2;   /* (from 2: no B first, the choice is still open) */
            }
        } else if (pressed & P_B) {
            eb_log("goods: page %d (empty) closed: B", empty_page);
            empty_page = 0;
            if (!empty_from_who) out = P_B;           /* back out of the list, as from any page */
        }
        return out;
    }
    /* page 2 shown, choosing whose: going to another one's goods turns back
     * to page 1 first, so theirs open at page 1 (the game draws them as it
     * moves) */
    if (pages.shown && (pressed & (P_LEFT | P_RIGHT)) && goods_state() == 1) {
        int chars[4];
        if (ei_party(g_wram, chars) > 1) {
            flip();
            say("Goods page 1");
            eb_log("goods: another one's goods: page 1");
        }
    }
    /* page 2 shown, choosing whose: someone with nothing there gets the empty page */
    if (pages.shown && (pressed & P_A) && goods_state() == 1) {
        int ch = list_char();
        if (ch && other_empty_shown(ch)) {
            empty_page = 2; empty_from_who = 1;
            say("Goods page 2");
            eb_log("goods: page 2 (empty) shown");
            return (uint16_t)(pad & ~(P_A | P_L | P_R));
        }
    }
    if (pressed & (P_L | P_R)) {
        int st = goods_state(), ch = st == 2 ? list_char() : 0;
        char t[48];
        if (other_empty(ch)) {
            empty_page = pages.shown ? 1 : 2; empty_from_who = 0;
            snprintf(t, sizeof t, "Goods page %d", empty_page);
            say(t);
            eb_log("goods: page %d (empty) shown", empty_page);
        } else {
            flip();
            snprintf(t, sizeof t, pages.shown ? "Goods page 2" : "Goods page 1");
            say(t);
            redraw_to = st; if (redraw_to < 1) redraw_to = 2;
            redraw_char = st >= 1 ? list_char() : 0;   /* (back to the same one's goods, not the first in the party) */
            redraw = 1;
        }
    }
    return (uint16_t)(pad & ~(P_L | P_R));      /* (L would choose an item, as A does) */
}

int inv_has_overlay(void)
{
    return note_frames > 0 || redraw || (cur_slot >= 1 && (in_goods() || sc_listening()));
}

/* the goods window, emptied: its border and title as the game drew them,
 * the inside in its own background colour */
static void draw_empty(uint16_t *buf, int width)
{
    uint16_t ent = w16(WR_OPEN_WINDOWS + WIN_GOODS * 2);
    if (ent >= 8) return;
    uint32_t st = WR_WINDOW_STATS + (uint32_t)ent * WIN_STATS_SIZE;
    int off = (width - 256) / 2;
    int x0 = w16(st + 6) * 8 + 8 + off, y0 = w16(st + 8) * 8 + 8;
    /* (the window's size leaves out its border: it is a tile more each side) */
    int x1 = (w16(st + 6) + w16(st + 10) + 1) * 8 + off, y1 = (w16(st + 8) + w16(st + 12) + 1) * 8;
    if (x0 < 0) x0 = 0;
    if (x1 > width) x1 = width;
    if (y1 > 224) y1 = 224;
    if (x1 <= x0 || y1 <= y0) return;
    /* the background: the colour most of the inside has */
    static uint16_t col[64];
    static int cnt[64];
    int nc = 0;
    for (int y = y0; y < y1; y += 2)
        for (int x = x0; x < x1; x += 2) {
            uint16_t c = buf[y * width + x];
            int k = 0;
            while (k < nc && col[k] != c) k++;
            if (k == nc) { if (nc == 64) continue; col[nc] = c; cnt[nc++] = 0; }
            cnt[k]++;
        }
    int best = 0;
    for (int k = 1; k < nc; k++) if (cnt[k] > cnt[best]) best = k;
    if (!nc) return;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) buf[y * width + x] = col[best];
}

void inv_draw(uint16_t *buf, int width)
{
    int pause = cur_slot >= 1 && in_goods(), script = !pause && cur_slot >= 1 && sc_listening();
    int show = pause || script;
    if (redraw && tag_x >= 0) {                    /* (Goods closing and opening again behind a still picture: the tag stays put) */
        char t[64];
        if (note_frames > 0) snprintf(t, sizeof t, "%s", note);
        else snprintf(t, sizeof t, "Page %d of 2   L/R", pages.shown + 1);
        eb_draw_tag(buf, width, tag_x + (width - 256) / 2, tag_y, t);
        return;
    }
    if (!show && note_frames <= 0) return;
    if (pause && empty_page) draw_empty(buf, width);
    char t[64];
    if (note_frames > 0) snprintf(t, sizeof t, "%s", note);
    else snprintf(t, sizeof t, "Page %d of 2   L/R", empty_page ? empty_page : pages.shown + 1);
    /* on the goods window's top edge, at its right (its title, the
     * character's name, is at the left) */
    int tw = (int)strlen(t) * 6 + 6, x = 248 - tw, y = 4;
    uint16_t ent = w16(WR_OPEN_WINDOWS + (uint32_t)(script ? sc_win : WIN_GOODS) * 2);
    if (ent != 0xFFFF && ent < 8) {
        uint32_t st = WR_WINDOW_STATS + (uint32_t)ent * WIN_STATS_SIZE;
        int wx = w16(st + 6), wy = w16(st + 8), ww = w16(st + 10);
        x = (wx + ww) * 8 - tw - 6; y = wy * 8 - 5;
        if (y < 1) y = 1;
        if (pause) { tag_x = x; tag_y = y; }
    }
    if (!pause && !script) tag_x = -1;
    x += (width - 256) / 2;
    eb_draw_tag(buf, width, x, y, t);
}
