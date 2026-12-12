/* See playerprofile.h. */
#include "playerprofile.h"
#include "record.h"
#include "rematch.h"
#include "../common/rematch.h"
#include "eb_items.h"
#include "enhanced.h"
#include "inventory.h"
#include "platform.h"
#include "snes_hw.h"
#include "cpu65.h"

#include <stdio.h>
#include "ngcolour.h"
#include <string.h>

#define GS              0x97F5            /* GAME_STATE */
#define GS_LEADER_X     (GS + 130)
#define GS_LEADER_Y     (GS + 134)
#define GS_PARTY        (GS + 122)        /* party_members[6] */
#define GS_PARTY_N      (GS + 175)
#define CHARS           0x99CE            /* PARTY_CHARACTERS: char_struct, 95 bytes each */
#define CH_SIZE         95
#define CH_LEVEL        5
#define CH_EXP          6
#define TIMER           0x00A7            /* frames played (4 bytes) */
#define BATTLE_MODE     0x4DC2            /* a battle on its way or on (overworld, script) */
#define BATTLE_FLAG     0x9643            /* BATTLE_MODE_FLAG: in the battle itself */
#define BATTLE_GROUP    0x4A8C            /* CURRENT_BATTLE_GROUP */
#define ENEMIES_N       0x9F8A            /* ENEMIES_IN_BATTLE */

static uint16_t w16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

static eb_record rec;                     /* the save being played, as it is now */
static int cur_page, cur_slot;
static eb_record pend[9][4];              /* [page][slot]: to write with the save file */

static int in_game_now;                   /* (pp_frame: a save is being played) */

/* the bosses the save's event flags say were beaten, kept before the
 * profile was (or before its file): at least once each, in this playthrough */
static void backfill(void)
{
    if (!in_game_now) return;
    int n = eb_record_backfill(&rec, g_wram, eb_game_ngplus());
    if (n) eb_log("profile: %d boss %s from the save's own progress (New Game+ %d)", n, n == 1 ? "line" : "lines", eb_game_ngplus());
}
static uint8_t pending[9][4];             /* 1 write, 2 remove */
static void (*next_news)(int what, int page, int slot, int from);

/* a battle (BATTLE_MODE_FLAG): its boss, if any, and the enemies down so far */
static int bt_on, bt_boss, bt_rematch;
static uint32_t bt_down;
/* BATTLE_MODE from on to off: a battle, or a win without one (the party
 * far stronger: "YOU WON!" straight away) */
static int ep_on, ep_fought;
static uint32_t ep_exp;
static int walk_known, walk_x, walk_y;

static void path(int page, int slot, char *out, size_t cap)
{
    snprintf(out, cap, "%s/record-page%d-slot%d.bin", EB_SAVE_DIR, page, slot);
}

static int load_file(int page, int slot, eb_record *r)
{
    eb_record_clear(r);
    char p[256];
    path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    static uint8_t buf[EB_RECORD_FILE];
    int got = (int)fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (!eb_record_read(r, buf, got)) { eb_log("profile: %s is not a profile file", p); return 0; }
    return 1;
}

static int write_file(int page, int slot, const eb_record *r)
{
    char p[256], tmp[264];
    path(page, slot, p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    static uint8_t buf[EB_RECORD_FILE];
    int n = eb_record_write(r, buf, sizeof buf);
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("profile: ERROR cannot write %s", tmp); return -1; }
    size_t w = fwrite(buf, 1, (size_t)n, f);
    if (fclose(f) != 0 || w != (size_t)n) { eb_log("profile: ERROR short write"); return -1; }
    remove(p);
    rename(tmp, p);
    return 0;
}

static int empty(const eb_record *r)
{
    return !r->battles_won && !r->enemies_beaten && !r->ran_away && !r->game_overs && !r->walked
        && !r->hosted && !r->joined && !r->trades && !r->nboss;
}

/* ---- New Game+ ----------------------------------------------------------- */
static eb_record ngp_rec;                 /* the bosses as the credits started */
static int ngp_have;

static void ngp_path(int page, int slot, char *out, size_t cap)
{
    snprintf(out, cap, "%s/ngplus-profile-page%d-slot%d.bin", EB_SAVE_DIR, page, slot);
}

void pp_ngplus_capture(void)
{
    int n = eb_record_backfill(&rec, g_wram, eb_game_ngplus());   /* (the story's own flags: all of this playthrough) */
    eb_record_clear(&ngp_rec);
    ngp_rec.nboss = rec.nboss;                                     /* (the bosses only: the counts start again) */
    memcpy(ngp_rec.boss, rec.boss, sizeof rec.boss);
    ngp_have = 1;
    eb_log("profile: New Game+: %d boss lines go on (%d from the save's progress)", ngp_rec.nboss, n);
}

void pp_ngplus_store(int page, int slot)
{
    if (!ngp_have) return;
    char p[256], tmp[264];
    ngp_path(page, slot, p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    static uint8_t buf[EB_RECORD_FILE];
    int n = eb_record_write(&ngp_rec, buf, sizeof buf);
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("profile: ERROR cannot write %s", tmp); return; }
    size_t w = fwrite(buf, 1, (size_t)n, f);
    if (fclose(f) != 0 || w != (size_t)n) { eb_log("profile: ERROR short write"); return; }
    remove(p);
    rename(tmp, p);
    eb_log("profile: New Game+ in page %d slot %d: %d boss lines kept for it", page, slot, ngp_rec.nboss);
}

/* a new game begun in a slot set up for New Game+: the bosses beaten before */
static void ngp_start(int page, int slot)
{
    char p[256];
    ngp_path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    static uint8_t buf[EB_RECORD_FILE];
    int got = (int)fread(buf, 1, sizeof buf, f);
    fclose(f);
    eb_record r;
    if (!eb_record_read(&r, buf, got)) { eb_log("profile: %s is not a profile file", p); return; }
    for (int i = 0; i < r.nboss; i++)                              /* (into this game's record: added to what's there) */
        eb_record_boss_add(&rec, r.boss[i].enemy, r.boss[i].cycle, r.boss[i].rematch, r.boss[i].wins);
    eb_log("profile: New Game+ started: %d boss lines from before", r.nboss);
}

static int ngp_pend_page, ngp_pend_slot;  /* a New Game+ being started there (0: none) */
void pp_ngplus_begin(int page, int slot) { ngp_pend_page = page; ngp_pend_slot = slot; }
void pp_ngplus_end(void) { ngp_pend_page = ngp_pend_slot = 0; }

void pp_ngplus_done(int page, int slot)
{
    char p[256];
    ngp_path(page, slot, p, sizeof p);
    remove(p);
}

/* the saves (inventory.c tells): which is played, saved, erased, copied */
static void save_news(int what, int page, int slot, int from)
{
    if (next_news) next_news(what, page, slot, from);
    if (what == 0) {
        cur_page = page; cur_slot = slot;
        eb_record_clear(&rec);
        if (page >= 1 && page <= 8 && slot >= 1 && slot <= 3) {
            if (page == ngp_pend_page && slot == ngp_pend_slot) ngp_start(page, slot);   /* (New Game+ starting) */
            else if (from) load_file(page, slot, &rec);            /* (from: in use) */
            else ngp_start(page, slot);                            /* (a new game: New Game+'s, if it is one) */
        }
        bt_on = ep_on = 0; walk_known = 0;
        return;
    }
    if (what != 4 && (page < 1 || page > 8 || slot < 1 || slot > 3)) return;
    switch (what) {
    case 1:                                                /* saved: the record as it is now goes with it */
        if (page == cur_page && slot == cur_slot) backfill();
        pend[page][slot] = rec;
        pending[page][slot] = 1;
        break;
    case 2:
        pending[page][slot] = 2;
        break;
    case 3:
        if (from >= 1 && from <= 3) {
            if (pending[page][from] == 1) pend[page][slot] = pend[page][from];
            else load_file(page, from, &pend[page][slot]);
            pending[page][slot] = 1;
        }
        break;
    case 4:
        for (int pg = 1; pg <= 8; pg++)
            for (int sl = 1; sl <= 3; sl++) {
                if (!pending[pg][sl]) continue;
                char p[256];
                path(pg, sl, p, sizeof p);
                if (pending[pg][sl] == 2 || empty(&pend[pg][sl])) remove(p);
                else if (write_file(pg, sl, &pend[pg][sl]) == 0) eb_log("profile: saved with page %d slot %d", pg, sl);
                pending[pg][sl] = 0;
            }
        break;
    }
}

void pp_init(void)
{
    next_news = inv_save_news;                             /* (rematch.c hears too) */
    inv_save_news = save_news;
}

static uint32_t party_exp(void)
{
    uint32_t s = 0;
    int n = g_wram[GS_PARTY_N];
    for (int i = 0; i < n && i < 6; i++) {
        int c = g_wram[GS_PARTY + i];
        if (c < 1 || c > 4) continue;
        const uint8_t *e = &g_wram[CHARS + (c - 1) * CH_SIZE + CH_EXP];
        s += (uint32_t)e[0] | (uint32_t)e[1] << 8 | (uint32_t)e[2] << 16 | (uint32_t)e[3] << 24;
    }
    return s;
}

static int popcount32(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

static const char *const OUTCOME[4] = { "", "won", "lost (a game over)", "ran away or ended" };

static void battle_over(int outcome, const char *how)
{
    if (outcome == 1) {
        rec.battles_won++;
        if (bt_boss) {
            int cyc = eb_game_ngplus();
            eb_record_boss_won(&rec, bt_boss, cyc, bt_rematch);
            char name[40] = "";
            ei_enemy_name(g_rom, bt_boss, name, sizeof name);
            eb_log("profile: %s beaten (cycle %d%s)", name, cyc, bt_rematch ? ", a rematch" : "");
        }
    } else if (outcome == 2) rec.game_overs++;
    else if (!bt_boss) rec.ran_away++;
    eb_log("profile: battle %s%s (frame %u)", OUTCOME[outcome], how, g_hw.frame);
    bt_on = 0;
}

void pp_frame(int in_game)
{
    in_game_now = in_game;
    if (!in_game) { bt_on = ep_on = 0; walk_known = 0; return; }
    int mode = w16(BATTLE_MODE) != 0, flag = w16(BATTLE_FLAG) != 0;
    if (mode && !ep_on) { ep_on = 1; ep_fought = 0; ep_exp = party_exp(); }
    if (flag && !bt_on) {
        bt_on = 1; ep_fought = 1;
        int group = w16(BATTLE_GROUP);
        bt_boss = eb_rm_group_boss(g_rom, 0x300000, group);
        bt_rematch = rematch_fighting();
        bt_down = eb_record_enemies_down(g_wram);
    }
    if (bt_on) {
        uint32_t d = eb_record_enemies_down(g_wram);
        rec.enemies_beaten += (uint32_t)popcount32(d & ~bt_down);
        bt_down = d;
        if (!flag) battle_over(eb_record_outcome(g_wram), "");
    }
    if (!mode && ep_on) {
        ep_on = 0;
        if (!ep_fought && party_exp() > ep_exp) {          /* won at once: no battle, the EXP came all the same */
            int n = w16(ENEMIES_N);
            rec.battles_won++;
            rec.enemies_beaten += (uint32_t)(n >= 1 && n <= 32 ? n : 1);
            eb_log("profile: battle won straight away (frame %u)", g_hw.frame);
        }
    }
    /* walking: the leader's steps on the map (not a door or a teleport) */
    int x = (int16_t)w16(GS_LEADER_X), y = (int16_t)w16(GS_LEADER_Y);
    if (!mode && !flag && walk_known) {
        int dx = x - walk_x, dy = y - walk_y;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        int big = dx > dy ? dx : dy, small = dx > dy ? dy : dx, d = big + small / 2;   /* (about the distance) */
        if (d <= 12) rec.walked += (uint32_t)d;
    }
    walk_x = x; walk_y = y; walk_known = 1;
}

void pp_online(int what)
{
    if (cur_slot < 1) return;
    if (what == 0) rec.hosted++;
    else if (what == 1) rec.joined++;
    else if (what == 2) rec.trades++;
}

int pp_leave_battle(void)
{
    if (!bt_on) return -1;
    int o = eb_record_outcome(g_wram);
    if (o == 1) { battle_over(1, ", the game closed after it"); return 1; }
    battle_over(2, o == 2 ? ", the game closed" : ", the game closed in it: given up");
    return 0;
}

const eb_record *pp_record(void) { return &rec; }

/* ---- the menu ---------------------------------------------------------- */
static void char_name(int c, char *out, int cap)
{
    const uint8_t *n = &g_wram[CHARS + (c - 1) * CH_SIZE];
    int k = 0;
    for (int i = 0; i < 5 && k < cap - 1; i++) {
        int ch = n[i];
        if (!ch) break;
        ch -= 0x30;                                        /* (the game's letters are ASCII + 0x30) */
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        out[k++] = (char)ch;
    }
    out[k] = 0;
}

/* a boss as the list shows it: no "the" in front, and the name the game
 * puts in its own (Ness's Nightmare: the name the player gave Ness) */
static void boss_name(int enemy, const char *ness_name, char *out, int cap)
{
    char raw[40] = "";
    if (!ei_enemy_name(g_rom, enemy, raw, sizeof raw)) { snprintf(out, (size_t)cap, "Boss %d", enemy); return; }
    const char *r = raw;
    if (!memcmp(r, "the ", 4)) r += 4;                     /* (raw is 40 bytes: in bounds) */
    const char *ness = ness_name && ness_name[0] ? ness_name : "Ness";
    int k = 0;
    for (; *r && k < cap - 1; r++) {
        if (*r == '|') {                                   /* (the game's code for Ness's name) */
            for (const char *q = ness; *q && k < cap - 1; q++) out[k++] = *q;
        } else out[k++] = *r;
    }
    out[k] = 0;
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 'a' + 'A');
}

/* the save being played, as a profile (the party from the game, the record) */
static void profile_now(eb_profile *p)
{
    memset(p, 0, sizeof *p);
    int n = g_wram[GS_PARTY_N];
    for (int i = 0; i < n && i < 6 && p->nparty < 4; i++) {
        int ch = g_wram[GS_PARTY + i];
        if (ch >= 1 && ch <= 4) p->party[p->nparty++] = (uint8_t)ch;
    }
    for (int c = 1; c <= 4; c++) {
        char_name(c, p->name[c - 1], sizeof p->name[0]);
        p->level[c - 1] = g_wram[CHARS + (c - 1) * CH_SIZE + CH_LEVEL];
    }
    p->timer = (uint32_t)g_wram[TIMER] | (uint32_t)g_wram[TIMER + 1] << 8 | (uint32_t)g_wram[TIMER + 2] << 16 | (uint32_t)g_wram[TIMER + 3] << 24;
    p->rec = rec;
}

const char *pp_device_name(void)
{
#if defined(__WIIU__)
    return "Wii U";
#elif defined(_WIN32) && (defined(_M_ARM64) || defined(__aarch64__))
    return "Windows ARM";
#elif defined(_WIN32)
    return "Windows";
#elif defined(__ANDROID__)
    return "Android";
#elif defined(__APPLE__)
    return "a Mac";
#else
    return "Linux";
#endif
}

/* a profile's lines for the menu: yours (title NULL), or someone's (device:
 * what they play on, "" not known) */
static void profile_show(const eb_profile *p, const char *title, const char *device, int cycle)
{
    static char line[EB_PROFILE_LINES][48];
    const char *lines[EB_PROFILE_LINES];
    int nl = 0;
    char a[16], b[16], c[24];
    /* the party, two to a line */
    char party[2][48] = { "", "" };
    for (int i = 0; i < p->nparty && i < 4; i++) {
        int ch = p->party[i];
        if (ch < 1 || ch > 4) continue;
        char *l = party[i / 2];
        size_t len = strlen(l);
        snprintf(l + len, sizeof party[0] - len, "%s%s Lv %d", len ? ", " : "", p->name[ch - 1], p->level[ch - 1]);
    }
    for (int i = 0; i < 2; i++) if (party[i][0]) snprintf(line[nl++], sizeof line[0], "%s", party[i]);
    char mode[24];
    snprintf(line[nl++], sizeof line[0], "Game mode: %s", eb_ng_mode_name(cycle, mode, sizeof mode));   /* (in its New Game+ colour) */
    eb_menu_profile_mode(title != NULL, eb_ng_tier(cycle));
    if (device && device[0]) snprintf(line[nl++], sizeof line[0], "Device: %s", device);
    long min = (long)((double)p->timer / 60.0988 / 60.0);
    snprintf(line[nl++], sizeof line[0], "Play time: %ldh %02ldm", min / 60, min % 60);
    const eb_record *r = &p->rec;
    eb_record_number(r->battles_won, a, sizeof a);
    snprintf(line[nl++], sizeof line[0], "Battles won: %s", a);
    eb_record_number(r->enemies_beaten, a, sizeof a);
    snprintf(line[nl++], sizeof line[0], "Enemies beaten: %s", a);
    eb_record_number(r->game_overs, a, sizeof a);
    snprintf(line[nl++], sizeof line[0], "Game overs: %s", a);
    eb_record_number(r->ran_away, a, sizeof a);
    snprintf(line[nl++], sizeof line[0], "Ran away: %s", a);
    eb_record_distance(r->walked, c, sizeof c);
    snprintf(line[nl++], sizeof line[0], "Walked: %s", c);
    eb_record_number(r->hosted, a, sizeof a);
    eb_record_number(r->joined, b, sizeof b);
    snprintf(line[nl++], sizeof line[0], "Online: %s hosted, %s joined", a, b);
    eb_record_number(r->trades, a, sizeof a);
    snprintf(line[nl++], sizeof line[0], "Trades: %s", a);
    for (int i = 0; i < nl; i++) lines[i] = line[i];

    static char bosses[48];
    eb_record_number(eb_record_bosses_won(r), a, sizeof a);
    int kinds = eb_record_bosses_kinds(r);
    snprintf(bosses, sizeof bosses, "Bosses beaten: %d (%s %s)", kinds, a, eb_record_bosses_won(r) == 1 ? "win" : "wins");

    /* the bosses: each playthrough's in the order the story meets them */
    static char bl[EB_RECORD_BOSSES][48];
    const char *bls[EB_RECORD_BOSSES];
    int order[EB_RECORD_BOSSES], nb = eb_record_order(r, order);
    for (int i = 0; i < nb; i++) {
        const eb_record_boss *x = &r->boss[order[i]];
        char name[40] = "", var[24];
        boss_name(x->enemy, p->name[0], name, sizeof name);
        eb_record_variant(x, var, sizeof var);
        eb_record_number(x->wins, a, sizeof a);
        snprintf(bl[i], sizeof bl[0], "%s%s: %s", name, var, a);
        bls[i] = bl[i];
    }
    if (title) eb_menu_show_profile_of(title, lines, nl, bosses, bls, nb);
    else eb_menu_set_profile(lines, nl, bosses, bls, nb);
}

void pp_menu_refresh(void)
{
    backfill();
    eb_profile p;
    profile_now(&p);
    profile_show(&p, NULL, pp_device_name(), eb_game_ngplus());
}

int pp_profile_bytes(uint8_t *out, int cap)
{
    if (!in_game_now) return 0;
    backfill();
    static eb_profile p;
    profile_now(&p);
    return eb_profile_write(&p, out, cap);
}

int pp_show_profile_of(const char *title, const uint8_t *data, int n, const char *device, int cycle)
{
    static eb_profile p;
    if (!eb_profile_read(&p, data, n)) return 0;
    profile_show(&p, title, device, cycle);
    return 1;
}
