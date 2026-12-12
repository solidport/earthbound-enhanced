/* Player Profile: a save's record (see record.h). */
#include "record.h"

#include <stdio.h>
#include <string.h>

void eb_record_clear(eb_record *p) { memset(p, 0, sizeof *p); }

static int canon(int enemy);

void eb_record_boss_add(eb_record *p, int enemy, int cycle, int rematch, uint32_t wins)
{
    if (enemy <= 0 || enemy > 0xFFFF || !wins) return;
    enemy = canon(enemy);
    if (cycle < 0) cycle = 0;
    if (cycle > 255) cycle = 255;
    rematch = rematch != 0;
    for (int i = 0; i < p->nboss; i++) {
        eb_record_boss *b = &p->boss[i];
        if (b->enemy == enemy && b->cycle == cycle && b->rematch == rematch) {
            b->wins = b->wins > 0xFFFFFFFFu - wins ? 0xFFFFFFFFu : b->wins + wins;
            return;
        }
    }
    if (p->nboss >= EB_RECORD_BOSSES) return;     /* (more kinds than kept: not likely) */
    eb_record_boss *b = &p->boss[p->nboss++];
    b->enemy = (uint16_t)enemy;
    b->cycle = (uint8_t)cycle;
    b->rematch = (uint8_t)rematch;
    b->wins = wins;
}

void eb_record_boss_won(eb_record *p, int enemy, int cycle, int rematch)
{
    eb_record_boss_add(p, enemy, cycle, rematch, 1);
}

uint32_t eb_record_bosses_won(const eb_record *p)
{
    uint32_t n = 0;
    for (int i = 0; i < p->nboss; i++) n += p->boss[i].wins;
    return n;
}

int eb_record_bosses_kinds(const eb_record *p)
{
    int n = 0;
    for (int i = 0; i < p->nboss; i++) {
        int seen = 0;
        for (int k = 0; k < i && !seen; k++) seen = p->boss[k].enemy == p->boss[i].enemy;
        n += !seen;
    }
    return n;
}

static void put32(uint8_t *o, uint32_t v) { for (int i = 0; i < 4; i++) o[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *i) { return (uint32_t)i[0] | (uint32_t)i[1] << 8 | (uint32_t)i[2] << 16 | (uint32_t)i[3] << 24; }

/* "EBP1", how many counters (2 bytes), how many bosses (2), then the
 * counters (4 bytes each) and the bosses (enemy 2, cycle 1, rematch 1,
 * wins 4). New counters only ever go at the end. */
#define NCOUNT 8
int eb_record_write(const eb_record *p, uint8_t *out, int cap)
{
    int nb = p->nboss < 0 ? 0 : p->nboss > EB_RECORD_BOSSES ? EB_RECORD_BOSSES : p->nboss;
    int len = 8 + 4 * NCOUNT + 8 * nb;
    if (cap < len) return 0;
    memcpy(out, "EBP1", 4);
    out[4] = NCOUNT; out[5] = 0;
    out[6] = (uint8_t)nb; out[7] = (uint8_t)(nb >> 8);
    const uint32_t c[NCOUNT] = { p->battles_won, p->enemies_beaten, p->ran_away, p->game_overs,
                                 p->walked, p->hosted, p->joined, p->trades };
    for (int i = 0; i < NCOUNT; i++) put32(out + 8 + 4 * i, c[i]);
    uint8_t *b = out + 8 + 4 * NCOUNT;
    for (int i = 0; i < nb; i++, b += 8) {
        b[0] = (uint8_t)p->boss[i].enemy; b[1] = (uint8_t)(p->boss[i].enemy >> 8);
        b[2] = p->boss[i].cycle; b[3] = p->boss[i].rematch;
        put32(b + 4, p->boss[i].wins);
    }
    return len;
}

int eb_record_read(eb_record *p, const uint8_t *in, int n)
{
    eb_record_clear(p);
    if (n < 8 || memcmp(in, "EBP1", 4)) return 0;
    int nc = in[4] | in[5] << 8, nb = in[6] | in[7] << 8;
    if (8 + 4 * nc > n) return 0;
    uint32_t c[NCOUNT] = { 0 };
    for (int i = 0; i < nc && i < NCOUNT; i++) c[i] = get32(in + 8 + 4 * i);
    p->battles_won = c[0]; p->enemies_beaten = c[1]; p->ran_away = c[2]; p->game_overs = c[3];
    p->walked = c[4]; p->hosted = c[5]; p->joined = c[6]; p->trades = c[7];
    const uint8_t *b = in + 8 + 4 * nc;
    for (int i = 0; i < nb && p->nboss < EB_RECORD_BOSSES && b + 8 <= in + n; i++, b += 8) {
        eb_record_boss *x = &p->boss[p->nboss];
        x->enemy = (uint16_t)(b[0] | b[1] << 8);
        x->cycle = b[2];
        x->rematch = b[3] != 0;
        x->wins = get32(b + 4);
        if (x->enemy && x->wins) p->nboss++;
    }
    return 1;
}

void eb_record_number(uint32_t v, char *out, int cap)
{
    char d[16];
    int n = snprintf(d, sizeof d, "%lu", (unsigned long)v), k = 0;
    if (cap <= 0) return;
    for (int i = 0; i < n && k < cap - 1; i++) {
        if (i && (n - i) % 3 == 0) { if (k >= cap - 2) break; out[k++] = ','; }
        out[k++] = d[i];
    }
    out[k] = 0;
}

void eb_record_distance(uint32_t pixels, char *out, int cap)
{
    unsigned long m = (unsigned long)(pixels / 20u);              /* 5 cm a pixel */
    if (m < 1000) snprintf(out, (size_t)cap, "%lu m", m);
    else if (m < 100000) snprintf(out, (size_t)cap, "%lu.%lu km", m / 1000, (m % 1000) / 100);
    else snprintf(out, (size_t)cap, "%lu km", m / 1000);
}

void eb_record_variant(const eb_record_boss *b, char *out, int cap)
{
    if (b->cycle && b->rematch) snprintf(out, (size_t)cap, " (NG+%d, rematch)", b->cycle);
    else if (b->cycle) snprintf(out, (size_t)cap, " (NG+%d)", b->cycle);
    else snprintf(out, (size_t)cap, "%s", b->rematch ? " (rematch)" : "");
}

/* the bosses in the order the story meets them (the game's enemy numbers) */
static const uint16_t STORY[] = {
    214,            /* Starman Junior */
    131, 130,       /* Frank, Frankystein Mark II */
    37,             /* Titanic Ant */
    54, 228,        /* the police, Captain Strong */
    110, 26, 41,    /* Everdred, Mr. Carpainter, Mondo Mole */
    102, 226,       /* Boogey Tent, Mini Barf */
    93, 90, 42,     /* Master Belch, Trillionage Sprout, Guardian Digger */
    2, 137, 146,    /* Dept. Store Spook, Evil Mani-Mani, Clumsy Robot */
    39, 40, 128,    /* Shrooom!, Plague Rat of Doom, Thunder and Storm */
    49, 73, 95,     /* Kraken, Guardian General, Master Barf */
    74, 116, 27,    /* Starman Deluxe, Electro Specter, Carbon Dog */
    21,             /* Ness's Nightmare */
    218,            /* Giygas */
};

/* Giygas has several enemy numbers (the final battle's stages): one line */
static int canon(int enemy)
{
    return enemy == 219 || enemy == 220 || enemy == 221 || enemy == 229 ? 218 : enemy;
}

int eb_record_story_rank(int enemy)
{
    enemy = canon(enemy);
    for (int i = 0; i < (int)(sizeof STORY / sizeof STORY[0]); i++) if (STORY[i] == enemy) return i;
    return 1000;
}

/* a line's place: its playthrough, the boss's place in the story (one the
 * story doesn't name: after the rest, in the order first beaten), then the
 * rematch after the boss itself */
static long order_key(const eb_record *p, const eb_record_boss *b)
{
    long rank = eb_record_story_rank(b->enemy);
    if (rank >= 1000) {
        int first = 0;
        while (first < p->nboss && p->boss[first].enemy != b->enemy) first++;
        rank = 1000 + first;
    }
    return ((long)b->cycle * 2000 + rank) * 2 + b->rematch;
}

int eb_record_order(const eb_record *p, int order[EB_RECORD_BOSSES])
{
    int n = 0;
    for (int i = 0; i < p->nboss && n < EB_RECORD_BOSSES; i++) {
        long key = order_key(p, &p->boss[i]);
        int at = n++;
        while (at > 0) {                                /* (in order of the key; ties: the one beaten first) */
            long kq = order_key(p, &p->boss[order[at - 1]]);
            if (kq <= key) break;
            order[at] = order[at - 1];
            at--;
        }
        order[at] = i;
    }
    return n;
}

/* the event flags that say a boss was beaten in this playthrough: either of
 * them (most), or one for each beaten (the Guardian Diggers, the Krakens) */
static const struct { uint16_t enemy; uint8_t each; uint16_t flag[5]; } BEATEN[] = {
    { 131, 0, { 0x40, 0x203 } },          /* Frank (FLG_WIN_FRANK, FLG_WIN_FRANK_ONLY) */
    { 130, 0, { 0x40 } },                 /* Frankystein Mark II */
    { 37,  0, { 0xBE } },                 /* Titanic Ant (Giant Step) */
    { 110, 0, { 0x42 } },                 /* Everdred */
    { 26,  0, { 0x44 } },                 /* Mr. Carpainter */
    { 41,  0, { 0xBF } },                 /* Mondo Mole (Lilliput Steps) */
    { 102, 0, { 0x45 } },                 /* Boogey Tent */
    { 226, 0, { 0x25B } },                /* Mini Barf */
    { 93,  0, { 0x47 } },                 /* Master Belch */
    { 90,  0, { 0xC1 } },                 /* Trillionage Sprout (Milky Well) */
    { 42,  1, { 0x115, 0x116, 0x117, 0x118, 0x119 } },   /* the Guardian Diggers */
    { 137, 0, { 0x4B } },                 /* Evil Mani-Mani */
    { 146, 0, { 0x16A } },                /* Clumsy Robot */
    { 40,  0, { 0xC2 } },                 /* Plague Rat of Doom (Magnet Hill) */
    { 128, 0, { 0xC3 } },                 /* Thunder and Storm (Pink Cloud) */
    { 39,  0, { 0xC0 } },                 /* Shrooom! (Rainy Circle) */
    { 74,  0, { 0x1B2 } },                /* Starman Deluxe */
    { 49,  1, { 0x1B4, 0x1B5, 0x1B6 } },  /* the Krakens */
    { 73,  0, { 0x1B3, 0x11B } },         /* Guardian General */
    { 95,  0, { 0x114 } },                /* Master Barf */
    { 116, 0, { 0xC4 } },                 /* Electro Specter (Lumine Hall) */
    { 27,  0, { 0xC5 } },                 /* Carbon Dog (Fire Spring) */
    { 218, 0, { 0x49 } },                 /* Giygas */
};

static int flag_set(const uint8_t *wram, int f)
{
    return f >= 1 && (wram[0x9C08 + (f - 1) / 8] >> ((f - 1) % 8) & 1);
}

static int raise_to(eb_record *p, int enemy, int cycle, uint32_t wins)
{
    for (int i = 0; i < p->nboss; i++) {
        eb_record_boss *b = &p->boss[i];
        if (b->enemy == enemy && b->cycle == cycle && !b->rematch) {
            if (b->wins >= wins) return 0;
            b->wins = wins;
            return 1;
        }
    }
    if (p->nboss >= EB_RECORD_BOSSES) return 0;
    eb_record_boss *b = &p->boss[p->nboss++];
    b->enemy = (uint16_t)enemy; b->cycle = (uint8_t)cycle; b->rematch = 0; b->wins = wins;
    return 1;
}

int eb_record_backfill(eb_record *p, const uint8_t *wram, int cycle)
{
    if (cycle < 0) cycle = 0;
    if (cycle > 255) cycle = 255;
    int raised = 0, any = 0;
    for (size_t i = 0; i < sizeof BEATEN / sizeof BEATEN[0]; i++) {
        uint32_t n = 0;
        for (int k = 0; k < 5 && BEATEN[i].flag[k]; k++) n += (uint32_t)flag_set(wram, BEATEN[i].flag[k]);
        if (!BEATEN[i].each && n > 1) n = 1;
        if (!n) continue;
        any = 1;
        raised += raise_to(p, BEATEN[i].enemy, cycle, n);
    }
    if (!any) return raised;
    /* bosses with no flag of their own, that the story has beaten before a
     * later one can be: Starman Junior before all, the police before
     * Twoson (Everdred on), the store's spook before Moonside, the
     * nightmare before Giygas */
    static const struct { uint16_t enemy, after[2]; } BEFORE[] = {
        { 54, { 110, 0 } }, { 228, { 110, 0 } }, { 2, { 137, 0 } }, { 21, { 218, 0 } },
    };
    raised += raise_to(p, 214, cycle, 1);
    for (size_t i = 0; i < sizeof BEFORE / sizeof BEFORE[0]; i++) {
        int from = eb_record_story_rank(BEFORE[i].after[0]), later = 0;
        for (size_t k = 0; k < sizeof BEATEN / sizeof BEATEN[0] && !later; k++) {
            if (eb_record_story_rank(BEATEN[k].enemy) < from) continue;
            for (int f = 0; f < 5 && BEATEN[k].flag[f]; f++) later |= flag_set(wram, BEATEN[k].flag[f]);
        }
        if (later) raised += raise_to(p, BEFORE[i].enemy, cycle, 1);
    }
    return raised;
}

/* ---- a battle ------------------------------------------------------------ */
#define BATTLERS        0x9FAC                  /* BATTLERS_TABLE */
#define BATTLER_SIZE    78
#define BATTLER_COUNT   32
#define B_ID            0
#define B_CONSCIOUS     12
#define B_SIDE          14                      /* ally_or_enemy */
#define B_NPC           15                      /* npc_id: a helper in the party */
#define B_AFFLICTION    29                      /* afflictions[0]: 1 knocked out, 2 diamondized */

int eb_record_side_up(const uint8_t *wram, int side)
{
    int n = 0;
    for (int i = 0; i < BATTLER_COUNT; i++) {
        const uint8_t *b = wram + BATTLERS + i * BATTLER_SIZE;
        if (!b[B_CONSCIOUS] || b[B_SIDE] != side || b[B_NPC]) continue;
        if (b[B_AFFLICTION] == 1 || b[B_AFFLICTION] == 2) continue;
        n++;
    }
    return n;
}

uint32_t eb_record_enemies_down(const uint8_t *wram)
{
    uint32_t m = 0;
    for (int i = 0; i < BATTLER_COUNT; i++) {
        const uint8_t *b = wram + BATTLERS + i * BATTLER_SIZE;
        if (b[B_SIDE] != 1 || b[B_NPC] || !(b[B_ID] | b[B_ID + 1])) continue;
        if (b[B_AFFLICTION] == 1) m |= 1u << i;
    }
    return m;
}

int eb_record_outcome(const uint8_t *wram)
{
    if (!eb_record_side_up(wram, 1)) return 1;
    if (!eb_record_side_up(wram, 0)) return 2;
    return 3;
}

/* ---- a profile to show another player ------------------------------------ */
int eb_profile_write(const eb_profile *p, uint8_t *out, int cap)
{
    if (cap < 4 + 1 + 4 + 24 + 4 + 4) return 0;
    memcpy(out, "EBV1", 4);
    int n = p->nparty > 4 ? 4 : p->nparty;
    out[4] = (uint8_t)n;
    for (int i = 0; i < 4; i++) out[5 + i] = i < n ? p->party[i] : 0;
    for (int c = 0; c < 4; c++) {
        memset(out + 9 + c * 6, 0, 6);
        for (int k = 0; k < 5 && p->name[c][k]; k++) out[9 + c * 6 + k] = (uint8_t)p->name[c][k];
    }
    for (int c = 0; c < 4; c++) out[33 + c] = p->level[c];
    put32(out + 37, p->timer);
    int r = eb_record_write(&p->rec, out + 41, cap - 41);
    return r ? 41 + r : 0;
}

int eb_profile_read(eb_profile *p, const uint8_t *in, int n)
{
    memset(p, 0, sizeof *p);
    eb_record_clear(&p->rec);
    if (n < 41 || memcmp(in, "EBV1", 4)) return 0;
    p->nparty = in[4] > 4 ? 4 : in[4];
    for (int i = 0; i < 4; i++) p->party[i] = in[5 + i] >= 1 && in[5 + i] <= 4 ? in[5 + i] : 0;
    for (int c = 0; c < 4; c++)
        for (int k = 0; k < 5; k++) {
            int ch = in[9 + c * 6 + k];
            if (!ch) break;
            p->name[c][k] = (char)(ch >= 0x20 && ch < 0x7F ? ch : '?');   /* (only letters the font has) */
        }
    for (int c = 0; c < 4; c++) p->level[c] = in[33 + c];
    p->timer = (uint32_t)in[37] | (uint32_t)in[38] << 8 | (uint32_t)in[39] << 16 | (uint32_t)in[40] << 24;
    return eb_record_read(&p->rec, in + 41, n - 41);
}
