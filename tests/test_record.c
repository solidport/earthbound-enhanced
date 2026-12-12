/* Player Profile records (common/record.h): bosses by cycle and rematch,
 * the file kept with each save, the menu's numbers, and a battle's outcome
 * read from work RAM the way the game counts who is still up. */
#include "record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static uint8_t wram[0x20000];
#define BATTLERS 0x9FAC
#define BSIZE 78
static void battler(int i, int id, int side, int conscious, int affl, int npc)
{
    uint8_t *b = wram + BATTLERS + i * BSIZE;
    memset(b, 0, BSIZE);
    b[0] = (uint8_t)id; b[1] = (uint8_t)(id >> 8);
    b[12] = (uint8_t)conscious; b[14] = (uint8_t)side; b[15] = (uint8_t)npc; b[29] = (uint8_t)affl;
}

int main(void)
{
    eb_record r;
    eb_record_clear(&r);
    /* bosses: the same boss in another cycle, or a rematch, is its own line */
    eb_record_boss_won(&r, 100, 0, 0);
    eb_record_boss_won(&r, 200, 0, 0);
    eb_record_boss_won(&r, 100, 2, 0);
    eb_record_boss_won(&r, 100, 2, 0);
    eb_record_boss_won(&r, 100, 0, 1);
    eb_record_boss_won(&r, 100, 1, 0);
    eb_record_boss_won(&r, 0, 0, 0);             /* (no boss: ignored) */
    CHECK(r.nboss == 5);
    CHECK(eb_record_bosses_won(&r) == 6);
    CHECK(eb_record_bosses_kinds(&r) == 2);
    int order[EB_RECORD_BOSSES], n = eb_record_order(&r, order);
    CHECK(n == 5);
    /* boss 100's variants together, first cycle first, then the next boss */
    CHECK(r.boss[order[0]].enemy == 100 && r.boss[order[0]].cycle == 0 && !r.boss[order[0]].rematch);
    CHECK(r.boss[order[1]].enemy == 100 && r.boss[order[1]].cycle == 0 && r.boss[order[1]].rematch);
    CHECK(r.boss[order[2]].enemy == 100 && r.boss[order[2]].cycle == 1);
    CHECK(r.boss[order[3]].enemy == 100 && r.boss[order[3]].cycle == 2 && r.boss[order[3]].wins == 2);
    CHECK(r.boss[order[4]].enemy == 200);
    char v[32];
    eb_record_variant(&r.boss[order[0]], v, sizeof v); CHECK(!strcmp(v, ""));
    eb_record_variant(&r.boss[order[1]], v, sizeof v); CHECK(!strcmp(v, " (rematch)"));
    eb_record_variant(&r.boss[order[2]], v, sizeof v); CHECK(!strcmp(v, " NG+"));
    eb_record_variant(&r.boss[order[3]], v, sizeof v); CHECK(!strcmp(v, " NG+2"));

    /* the file: back as it was; a longer one from a later version still reads */
    r.battles_won = 1234; r.enemies_beaten = 5678; r.ran_away = 9; r.game_overs = 3; r.walked = 64000;
    r.hosted = 2; r.joined = 5; r.trades = 7;
    uint8_t buf[EB_RECORD_FILE + 64];
    int len = eb_record_write(&r, buf, EB_RECORD_FILE);
    CHECK(len > 0 && len <= EB_RECORD_FILE);
    CHECK(eb_record_write(&r, buf, 10) == 0);     /* (no room: nothing) */
    eb_record back;
    CHECK(eb_record_read(&back, buf, len));
    CHECK(back.battles_won == 1234 && back.enemies_beaten == 5678 && back.ran_away == 9 && back.game_overs == 3);
    CHECK(back.walked == 64000 && back.hosted == 2 && back.joined == 5 && back.trades == 7);
    CHECK(back.nboss == 5 && eb_record_bosses_won(&back) == 6);
    CHECK(!memcmp(back.boss, r.boss, sizeof(eb_record_boss) * 5));
    {   /* a later version with one more counter: the bosses are found past it */
        uint8_t big[EB_RECORD_FILE + 64];
        memcpy(big, buf, 8 + 4 * 8);
        big[4] = 9;
        memset(big + 8 + 4 * 8, 0x55, 4);
        memcpy(big + 8 + 4 * 9, buf + 8 + 4 * 8, (size_t)(len - (8 + 4 * 8)));
        CHECK(eb_record_read(&back, big, len + 4));
        CHECK(back.trades == 7 && back.nboss == 5 && back.boss[1].enemy == 200);
    }
    CHECK(!eb_record_read(&back, (const uint8_t *)"nope", 4));
    CHECK(back.battles_won == 0);                   /* (not a profile: empty) */
    buf[1] = 'X';
    CHECK(!eb_record_read(&back, buf, len));

    /* the numbers as the menu shows them */
    char t[24];
    eb_record_number(0, t, sizeof t); CHECK(!strcmp(t, "0"));
    eb_record_number(999, t, sizeof t); CHECK(!strcmp(t, "999"));
    eb_record_number(1234, t, sizeof t); CHECK(!strcmp(t, "1,234"));
    eb_record_number(1234567, t, sizeof t); CHECK(!strcmp(t, "1,234,567"));
    eb_record_number(4294967295u, t, sizeof t); CHECK(!strcmp(t, "4,294,967,295"));
    eb_record_number(1234567, t, 5); CHECK(strlen(t) <= 4);
    eb_record_distance(0, t, sizeof t); CHECK(!strcmp(t, "0 m"));
    eb_record_distance(17000, t, sizeof t); CHECK(!strcmp(t, "850 m"));
    eb_record_distance(64000, t, sizeof t); CHECK(!strcmp(t, "3.2 km"));
    eb_record_distance(4000000, t, sizeof t); CHECK(!strcmp(t, "200 km"));

    /* a battle: who is up, counted as the game's COUNT_CHARS does */
    memset(wram, 0, sizeof wram);
    battler(0, 1, 0, 1, 0, 0);                      /* Ness, up */
    battler(1, 2, 0, 1, 1, 0);                      /* Paula, knocked out */
    battler(2, 0, 0, 1, 0, 7);                      /* a helper (not counted) */
    battler(8, 50, 1, 1, 0, 0);                     /* two enemies */
    battler(9, 50, 1, 1, 0, 0);
    CHECK(eb_record_side_up(wram, 0) == 1);
    CHECK(eb_record_side_up(wram, 1) == 2);
    CHECK(eb_record_outcome(wram) == 3);            /* (still on: neither side down) */
    CHECK(eb_record_enemies_down(wram) == 0);
    battler(8, 50, 1, 1, 1, 0);                     /* one knocked out */
    CHECK(eb_record_enemies_down(wram) == 1u << 8);
    battler(9, 50, 1, 0, 1, 0);                     /* the other too (and gone from the battle) */
    CHECK(eb_record_enemies_down(wram) == (1u << 8 | 1u << 9));
    CHECK(eb_record_outcome(wram) == 1);            /* won */
    battler(9, 50, 1, 1, 2, 0);                     /* diamondized counts as down */
    CHECK(eb_record_outcome(wram) == 1);
    battler(9, 50, 1, 1, 0, 0);
    battler(0, 1, 0, 1, 1, 0);                      /* the party all down: lost */
    CHECK(eb_record_outcome(wram) == 2);
    battler(9, 50, 1, 0, 0, 0);                     /* (it ran away: not counted as beaten) */
    CHECK(eb_record_enemies_down(wram) == 1u << 8);
    battler(8, 50, 1, 1, 1, 0);
    battler(0, 1, 0, 1, 1, 0);                      /* both sides down at once: the game calls it a win */
    CHECK(eb_record_outcome(wram) == 1);

    if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
    printf("record: bosses, the file, numbers and battles all as expected\n");
    return 0;
}
