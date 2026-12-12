/* Player Profile: a save's record (see record.h). */
#include "record.h"

#include <stdio.h>
#include <string.h>

void eb_record_clear(eb_record *p) { memset(p, 0, sizeof *p); }

void eb_record_boss_won(eb_record *p, int enemy, int cycle, int rematch)
{
    if (enemy <= 0 || enemy > 0xFFFF) return;
    if (cycle < 0) cycle = 0;
    if (cycle > 255) cycle = 255;
    rematch = rematch != 0;
    for (int i = 0; i < p->nboss; i++) {
        eb_record_boss *b = &p->boss[i];
        if (b->enemy == enemy && b->cycle == cycle && b->rematch == rematch) {
            if (b->wins < 0xFFFFFFFFu) b->wins++;
            return;
        }
    }
    if (p->nboss >= EB_RECORD_BOSSES) return;     /* (more kinds than kept: not likely) */
    eb_record_boss *b = &p->boss[p->nboss++];
    b->enemy = (uint16_t)enemy;
    b->cycle = (uint8_t)cycle;
    b->rematch = (uint8_t)rematch;
    b->wins = 1;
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
    char c[12] = "";
    if (b->cycle == 1) snprintf(c, sizeof c, " NG+");
    else if (b->cycle > 1) snprintf(c, sizeof c, " NG+%d", b->cycle);
    snprintf(out, (size_t)cap, "%s%s", c, b->rematch ? " (rematch)" : "");
}

int eb_record_order(const eb_record *p, int order[EB_RECORD_BOSSES])
{
    int n = 0;
    for (int i = 0; i < p->nboss; i++) {
        int seen = 0;                                   /* (this boss already listed with its variants) */
        for (int k = 0; k < i && !seen; k++) seen = p->boss[k].enemy == p->boss[i].enemy;
        if (seen) continue;
        int first = n;
        for (int k = i; k < p->nboss; k++) {
            if (p->boss[k].enemy != p->boss[i].enemy) continue;
            int key = p->boss[k].cycle * 2 + p->boss[k].rematch, at = n++;
            while (at > first) {                        /* (by cycle, then rematch) */
                const eb_record_boss *q = &p->boss[order[at - 1]];
                if (q->cycle * 2 + q->rematch <= key) break;
                order[at] = order[at - 1];
                at--;
            }
            order[at] = k;
        }
    }
    return n;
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
