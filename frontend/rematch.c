/* See rematch.h. */
#include "rematch.h"
#include "../common/rematch.h"
#include "inventory.h"
#include "online.h"
#include "platform.h"
#include "snes_hw.h"
#include "cpu65.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

extern int g_wide_battle;

#define GS              0x97F5            /* GAME_STATE */
#define GS_LEADER_X     (GS + 130)
#define GS_LEADER_Y     (GS + 134)
#define GS_PARTY_ENTS   (GS + 162)        /* party_entities: [0] is the leader */
#define ENT_DIRECTION   0x2AF6
#define ENT_SCRIPT      0x0A62
#define ENT_MAX         30
#define WR_OPEN_WINDOWS 0x88E4            /* OPEN_WINDOW_TABLE: 0xFFFF closed */
#define WIN_TEXT        0x01
#define FIGURES         3                 /* the most drawn at once */
#define NEAR_X          400               /* how far from the leader one is drawn (world pixels) */
#define NEAR_Y          320

static uint16_t w16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

static eb_rm_boss boss[EB_RM_COUNT];
static const uint8_t *found_for;          /* the image the bosses were looked up in */
static long long last[EB_RM_COUNT];       /* when each was last beaten, in the save being played (0 not known) */
static int cur_page, cur_slot;
static long long pend[9][4][EB_RM_COUNT]; /* [page][slot]: to write with the save file */
static int pending[9][4];                 /* 1 write, 2 remove */
static int online_now, in_game_now;
static int fig[FIGURES], nfig;
/* a rematch asked for: the boss, until its battle is over or the question
 * was left (the text shut for a while with no battle) */
static int asked = -1, asked_quiet, fighting;
static uint8_t keep[4 * (2 + 94)];        /* the battle's enemies as they were */
static int kept;
static uint8_t *kept_in;
static size_t kept_len;
/* a story battle: where the leader was, to tell which boss it was */
static int story_group = -1, story_x, story_y;

static void path(int page, int slot, char *out, size_t cap)
{
    snprintf(out, cap, "%s/rematch-page%d-slot%d.bin", EB_SAVE_DIR, page, slot);
}

static int load_file(int page, int slot, long long t[EB_RM_COUNT])
{
    memset(t, 0, sizeof(long long) * EB_RM_COUNT);
    char p[256];
    path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    uint8_t buf[8 + 8 * EB_RM_COUNT];
    size_t got = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (got < 8 || memcmp(buf, "EBR1", 4)) { eb_log("rematch: %s is not a rematch file", p); return 0; }
    unsigned n = (unsigned)(buf[4] | buf[5] << 8);
    for (unsigned i = 0; i < n && i < EB_RM_COUNT && 8 + 8 * (i + 1) <= got; i++) {
        unsigned long long v = 0;
        for (int k = 7; k >= 0; k--) v = v << 8 | buf[8 + 8 * i + (unsigned)k];
        t[i] = (long long)v;
    }
    return 1;
}

static int write_file(int page, int slot, const long long t[EB_RM_COUNT])
{
    char p[256], tmp[264];
    path(page, slot, p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    uint8_t buf[8 + 8 * EB_RM_COUNT] = { 'E', 'B', 'R', '1', EB_RM_COUNT, 0, 0, 0 };
    for (int i = 0; i < EB_RM_COUNT; i++)
        for (int k = 0; k < 8; k++) buf[8 + 8 * i + k] = (uint8_t)((unsigned long long)t[i] >> (8 * k));
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("rematch: ERROR cannot write %s", tmp); return -1; }
    size_t w = fwrite(buf, 1, sizeof buf, f);
    if (fclose(f) != 0 || w != sizeof buf) { eb_log("rematch: ERROR short write"); return -1; }
    remove(p);
    rename(tmp, p);
    return 0;
}

/* the saves (inventory.c tells): which is played, saved, erased, copied */
static void save_news(int what, int page, int slot, int from)
{
    if (what == 0) {
        cur_page = page; cur_slot = slot;
        memset(last, 0, sizeof last);
        if (from && page >= 1 && page <= 8 && slot >= 1 && slot <= 3) load_file(page, slot, last);   /* (from: in use) */
        return;
    }
    if (page < 1 || page > 8 || slot < 1 || slot > 3) {
        if (what != 4) return;
    }
    switch (what) {
    case 1:                                                /* saved: the times as they are now go with it */
        memcpy(pend[page][slot], last, sizeof last);
        pending[page][slot] = 1;
        break;
    case 2:
        pending[page][slot] = 2;
        break;
    case 3:
        if (from >= 1 && from <= 3) {
            if (pending[page][from] == 1) memcpy(pend[page][slot], pend[page][from], sizeof last);
            else load_file(page, from, pend[page][slot]);
            pending[page][slot] = 1;
        }
        break;
    case 4:
        for (int pg = 1; pg <= 8; pg++)
            for (int sl = 1; sl <= 3; sl++) {
                if (!pending[pg][sl]) continue;
                int any = 0;
                for (int i = 0; i < EB_RM_COUNT; i++) any |= pend[pg][sl][i] != 0;
                char p[256];
                path(pg, sl, p, sizeof p);
                if (pending[pg][sl] == 2 || !any) remove(p);
                else if (write_file(pg, sl, pend[pg][sl]) == 0) eb_log("rematch: times saved with page %d slot %d", pg, sl);
                pending[pg][sl] = 0;
            }
        break;
    }
}

#ifdef EB_REMATCH_TEST
/* development (Cemu tests, never in a release): the first boss stands a
 * little to the right of wherever the party first is online, as if beaten */
static int test_set, test_x, test_y;
#endif

static void find_bosses(void)
{
    if (found_for == g_rom || !g_rom) return;
    found_for = g_rom;
    int n = eb_rm_bosses(g_rom, 0x300000, boss);
#ifdef EB_REMATCH_TEST
    if (test_set) { boss[0].x = (int16_t)test_x; boss[0].y = (int16_t)test_y; }
#endif
    static int said;
    if (!said) { said = 1; eb_log("rematch: %d of %d bosses found", n, EB_RM_COUNT); }
}

static int leader(int *x, int *y, int *dir)
{
    int e = w16(GS_PARTY_ENTS);
    if (e < 0 || e >= ENT_MAX || w16(ENT_SCRIPT + (uint32_t)e * 2) == 0xFFFF) return 0;
    *x = (int16_t)w16(GS_LEADER_X);
    *y = (int16_t)w16(GS_LEADER_Y);
    *dir = g_wram[ENT_DIRECTION + (uint32_t)e * 2] & 7;
    return 1;
}

static int waiting(int i)
{
    if (!boss[i].ok) return 0;
    int beaten = eb_rm_flag(g_wram, boss[i].flag);
#ifdef EB_REMATCH_TEST
    if (i == 0) beaten = 1;
#endif
    return eb_rm_ready(beaten, last[i], (long long)time(NULL));
}

static void put_back(void)
{
    if (!kept) return;
    eb_rm_unscale(kept_in, kept_len, keep, kept);
    kept = 0;
}

/* the game's hooks (game_hooks.c) */
static uint32_t game_hook(int what, uint32_t a)
{
    switch (what) {
    case 0: {                                              /* no one to talk to: a boss waiting there? */
        int x, y, d;
        if (!online_now || !in_game_now || !g_wide_overworld || !leader(&x, &y, &d)) return 0;
        find_bosses();
        for (int i = 0; i < EB_RM_COUNT; i++) {
            if (!waiting(i) || !eb_rm_facing(x, y, d, boss[i].x, boss[i].y)) continue;
            size_t len;
            uint8_t *rom = eb_rom_writable(&len);
            if (!rom || len < 0x300000) { eb_log("rematch: ERROR no room for the rematch text"); return 0; }
            if (!eb_rm_space_ok(rom, len)) { eb_log("rematch: ERROR the space for its text is in use; no rematches"); return 0; }
            uint8_t *at = rom + (EB_RM_SCRIPT & 0x3FFFFFu);
            int n = eb_rm_script(rom, &boss[i], EB_RM_SCRIPT, at, EB_RM_SCRIPT_MAX);
            if (!n) return 0;
            found_for = g_rom;                             /* (the same bosses, maybe in a new copy) */
            char name[40];
            eb_rm_name(rom, &boss[i], 0, name, sizeof name);
            eb_log("rematch: %s asks for a rematch (boss %d, battle %d, frame %u)", name, i, boss[i].group, g_hw.frame);
            asked = i; asked_quiet = 0; fighting = 0;
            return EB_RM_SCRIPT + 4;
        }
        if (online_talk_to_faced()) {                      /* another player: the Online page on them, the game says nothing */
            size_t len;
            uint8_t *rom = eb_rom_writable(&len);
            if (!rom || len < 0x300000 || !eb_rm_space_ok(rom, len)) return 0;
            uint8_t *at = rom + (EB_RM_SCRIPT & 0x3FFFFFu);
            memcpy(at, EB_RM_MARK, 4);
            at[4] = 0x02;                                  /* (the end: no text) */
            found_for = g_rom;
            return EB_RM_SCRIPT + 4;
        }
        return 0;
    }
    case 1:                                                /* a script's battle begins */
        online_battle_begun(eb_rm_group_boss(g_rom, 0x300000, (int)(a & 0xFFFF)));   /* (a boss in it: news) */
        if (asked >= 0 && (int)(a & 0xFFFF) == boss[asked].group && !kept) {
            uint8_t *rom = eb_rom_writable(&kept_len);
            if (rom) {
                kept = eb_rm_scale(rom, kept_len, boss[asked].group, keep, sizeof keep);
                kept_in = rom;
            }
            fighting = 1;
            eb_log("rematch: the battle (%d enemies twice as tough, frame %u)", kept / (2 + 94), g_hw.frame);
        } else {
            int x, y, d;
            story_group = (int)(a & 0xFFFF);
            if (leader(&x, &y, &d)) { story_x = x; story_y = y; } else story_group = -1;
        }
        return 0;
    case 2:                                                /* over: a = 0 won */
        put_back();
        online_battle_done(a == 0);                        /* (a boss beaten: news) */
        if (asked >= 0 && fighting) {
            if (a == 0) {
                last[asked] = (long long)time(NULL);
                eb_log("rematch: boss %d beaten again (frame %u)", asked, g_hw.frame);
            } else eb_log("rematch: boss %d won this time (frame %u)", asked, g_hw.frame);
            asked = -1; fighting = 0;
        } else if (story_group >= 0 && a == 0) {
            /* a boss of the story beaten: the nearest with that battle */
            find_bosses();
            int best = -1;
            long bd = 0;
            for (int i = 0; i < EB_RM_COUNT; i++) {
                if (!boss[i].ok || boss[i].group != story_group) continue;
                long dx = boss[i].x - story_x, dy = boss[i].y - story_y, dd = dx * dx + dy * dy;
                if (best < 0 || dd < bd) { best = i; bd = dd; }
            }
            if (best >= 0 && bd <= 1024L * 1024L) {
                last[best] = (long long)time(NULL);
                eb_log("rematch: boss %d beaten (back in a day, online; frame %u)", best, g_hw.frame);
            }
        }
        story_group = -1;
        return 0;
    }
    return 0;
}

void rematch_init(void)
{
    g_eb_rematch = game_hook;
    inv_save_news = save_news;
}

void rematch_frame(int in_game, int online)
{
    in_game_now = in_game;
    online_now = online;
    if (!in_game) {                                        /* (back to the title: as it was) */
        put_back();
        asked = -1; fighting = 0; story_group = -1;
    }
    if (asked >= 0 && !fighting) {                         /* the question left (No, or B) */
        if (w16(WR_OPEN_WINDOWS + WIN_TEXT * 2) == 0xFFFF && !g_wide_battle) {
            if (++asked_quiet > 90) asked = -1;
        } else asked_quiet = 0;
    }
    nfig = 0;
    int x, y, d;
    if (!online || !in_game || !g_wide_overworld || g_wide_battle || !leader(&x, &y, &d)) return;
    find_bosses();
#ifdef EB_REMATCH_TEST
    if (!test_set && boss[0].ok) {
        test_set = 1; test_x = x + 40; test_y = y;
        boss[0].x = (int16_t)test_x; boss[0].y = (int16_t)test_y;
        eb_log("rematch: TEST boss 0 placed at %d,%d", test_x, test_y);
    }
#endif
    for (int i = 0; i < EB_RM_COUNT && nfig < FIGURES; i++) {
        if (!boss[i].ok) continue;
        int dx = boss[i].x - x, dy = boss[i].y - y;
        if (dx < -NEAR_X || dx > NEAR_X || dy < -NEAR_Y || dy > NEAR_Y) continue;
        if (asked == i && fighting) continue;
        if (waiting(i)) fig[nfig++] = i;
    }
}

int rematch_fighting(void) { return asked >= 0 && fighting; }

int rematch_figure(int i, eb_remote_t *out)
{
    if (i < 0 || i >= nfig) return 0;
    const eb_rm_boss *b = &boss[fig[i]];
    memset(out, 0, sizeof *out);
    out->x = b->x; out->y = b->y;
    out->sprite = b->sprite;
    out->dir = b->dir;
    out->prio = 2;
    out->shown = 1;
    return 1;
}
