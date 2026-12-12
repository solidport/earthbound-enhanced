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
    /* (100 and 200 aren't in the story's list: in the order first beaten) the
     * first playthrough's, its rematch just after; then New Game+ 1, 2 */
    CHECK(r.boss[order[0]].enemy == 100 && r.boss[order[0]].cycle == 0 && !r.boss[order[0]].rematch);
    CHECK(r.boss[order[1]].enemy == 100 && r.boss[order[1]].cycle == 0 && r.boss[order[1]].rematch);
    CHECK(r.boss[order[2]].enemy == 200 && r.boss[order[2]].cycle == 0);
    CHECK(r.boss[order[3]].enemy == 100 && r.boss[order[3]].cycle == 1);
    CHECK(r.boss[order[4]].enemy == 100 && r.boss[order[4]].cycle == 2 && r.boss[order[4]].wins == 2);
    char v[32];
    eb_record_variant(&r.boss[order[0]], v, sizeof v); CHECK(!strcmp(v, ""));
    eb_record_variant(&r.boss[order[1]], v, sizeof v); CHECK(!strcmp(v, " (rematch)"));
    eb_record_variant(&r.boss[order[3]], v, sizeof v); CHECK(!strcmp(v, " (NG+1)"));
    eb_record_variant(&r.boss[order[4]], v, sizeof v); CHECK(!strcmp(v, " (NG+2)"));
    {   /* the story's order inside each playthrough, whatever order they were beaten in */
        eb_record s2;
        eb_record_clear(&s2);
        eb_record_boss_won(&s2, 218, 0, 0);          /* Giygas */
        eb_record_boss_won(&s2, 131, 1, 0);          /* Frank, New Game+ 1 */
        eb_record_boss_won(&s2, 131, 0, 0);          /* Frank */
        eb_record_boss_won(&s2, 214, 1, 0);          /* Starman Junior, New Game+ 1 */
        eb_record_boss_won(&s2, 214, 0, 0);          /* Starman Junior */
        eb_record_boss_won(&s2, 49, 0, 1);           /* a Kraken rematch */
        eb_record_boss_won(&s2, 49, 0, 0);           /* a Kraken */
        int o[EB_RECORD_BOSSES], m = eb_record_order(&s2, o);
        static const int want[][3] = { { 214, 0, 0 }, { 131, 0, 0 }, { 49, 0, 0 }, { 49, 0, 1 }, { 218, 0, 0 }, { 214, 1, 0 }, { 131, 1, 0 } };
        CHECK(m == 7);
        for (int i = 0; i < 7 && i < m; i++)
            CHECK(s2.boss[o[i]].enemy == want[i][0] && s2.boss[o[i]].cycle == want[i][1] && s2.boss[o[i]].rematch == want[i][2]);
        CHECK(eb_record_story_rank(214) == 0 && eb_record_story_rank(131) < eb_record_story_rank(21));
        eb_record_boss b2 = { 49, 1, 1, 1 };
        eb_record_variant(&b2, v, sizeof v); CHECK(!strcmp(v, " (NG+1, rematch)"));
    }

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

    /* bosses beaten before the profile was kept: from the save's event flags */
    {
        memset(wram, 0, sizeof wram);
        eb_record f;
        eb_record_clear(&f);
        CHECK(eb_record_backfill(&f, wram, 0) == 0 && f.nboss == 0);     /* (nothing beaten yet) */
#define SETF(n) (wram[0x9C08 + ((n) - 1) / 8] |= (uint8_t)(1 << (((n) - 1) % 8)))
        SETF(0x40);                                   /* Frank and Frankystein Mark II */
        SETF(0x115); SETF(0x117);                     /* two of the Guardian Diggers */
        SETF(0xBE);                                   /* Titanic Ant */
        eb_record_boss_won(&f, 37, 0, 0);             /* (Titanic Ant already counted twice: kept) */
        eb_record_boss_won(&f, 37, 0, 0);
        eb_record_boss_won(&f, 131, 0, 1);            /* (a rematch: left as it is) */
        int raised = eb_record_backfill(&f, wram, 2);  /* (a New Game+ 2 save: the flags are that playthrough's) */
        CHECK(raised == 7);                           /* (and the police: before the Diggers in the story) */
        for (int i = 0; i < f.nboss; i++)
            if (f.boss[i].enemy == 37) CHECK(f.boss[i].cycle == 2 ? f.boss[i].wins == 1 : f.boss[i].wins == 2);
        eb_record_clear(&f);
        eb_record_boss_won(&f, 37, 0, 0); eb_record_boss_won(&f, 37, 0, 0);
        eb_record_boss_won(&f, 131, 0, 1);
        raised = eb_record_backfill(&f, wram, 0);
        CHECK(raised == 6);                           /* Frank, Frankystein, the Diggers, Starman Junior, the police */
        uint32_t frank = 0, frank_rm = 0, franky = 0, dig = 0, ant = 0, sj = 0;
        for (int i = 0; i < f.nboss; i++) {
            const eb_record_boss *b = &f.boss[i];
            if (b->enemy == 131 && !b->rematch) frank = b->wins;
            if (b->enemy == 131 && b->rematch) frank_rm = b->wins;
            if (b->enemy == 130) franky = b->wins;
            if (b->enemy == 42) dig = b->wins;
            if (b->enemy == 37) ant = b->wins;
            if (b->enemy == 214) sj = b->wins;
        }
        CHECK(frank == 1 && frank_rm == 1 && franky == 1 && dig == 2 && ant == 2 && sj == 1);
        CHECK(eb_record_backfill(&f, wram, 0) == 0);  /* (again: nothing more) */
        /* later bosses tell of the ones before them with no flag of their own */
        eb_record_clear(&f);
        SETF(0x42);                                   /* Everdred: the police were beaten before */
        SETF(0x4B);                                   /* Evil Mani-Mani: and the store's spook */
        eb_record_backfill(&f, wram, 0);
        int cop = 0, strong = 0, spook = 0, nightmare = 0;
        for (int i = 0; i < f.nboss; i++) {
            cop |= f.boss[i].enemy == 54; strong |= f.boss[i].enemy == 228;
            spook |= f.boss[i].enemy == 2; nightmare |= f.boss[i].enemy == 21;
        }
        CHECK(cop && strong && spook && !nightmare);
        memset(wram, 0, sizeof wram);
        eb_record_clear(&f);
        SETF(0xBE);                                   /* Titanic Ant alone: not the police yet */
        eb_record_backfill(&f, wram, 0);
        CHECK(f.nboss == 2);                          /* (Titanic Ant, Starman Junior) */
        /* another record's lines added in (New Game+): wins summed, new lines added */
        eb_record_clear(&f);
        eb_record_boss_won(&f, 131, 1, 0);
        eb_record_boss_add(&f, 131, 1, 0, 4);
        eb_record_boss_add(&f, 93, 0, 0, 3);
        eb_record_boss_add(&f, 93, 0, 0, 0);          /* (nothing: no line) */
        eb_record_boss_add(&f, 220, 2, 0, 2);         /* (Giygas: the one line) */
        CHECK(f.nboss == 3 && f.boss[0].wins == 5 && f.boss[1].enemy == 93 && f.boss[1].wins == 3 && f.boss[2].enemy == 218);
        /* Giygas: one line, whichever stage's number */
        eb_record_clear(&f);
        eb_record_boss_won(&f, 219, 0, 0); eb_record_boss_won(&f, 229, 0, 0);
        CHECK(f.nboss == 1 && f.boss[0].enemy == 218 && f.boss[0].wins == 2);
#undef SETF
    }

    /* a profile for another player: written and read back the same */
    {
        eb_profile a, b;
        memset(&a, 0, sizeof a);
        eb_record_clear(&a.rec);
        a.nparty = 2; a.party[0] = 1; a.party[1] = 2;
        memcpy(a.name[0], "Ness", 5); memcpy(a.name[1], "Paula", 5);
        a.level[0] = 21; a.level[1] = 14; a.timer = 1234567;
        a.rec.battles_won = 77; a.rec.trades = 3;
        for (int i = 0; i < 90; i++) eb_record_boss_add(&a.rec, 2 + i, i % 3, i & 1, (uint32_t)i + 1);
        static uint8_t buf[EB_PROFILE_FILE];
        int n = eb_profile_write(&a, buf, sizeof buf);
        CHECK(n > 41 && n <= EB_PROFILE_FILE);
        CHECK(eb_profile_read(&b, buf, n));
        CHECK(b.nparty == 2 && b.party[1] == 2 && !strcmp(b.name[1], "Paula") && b.level[0] == 21 && b.timer == 1234567);
        CHECK(b.rec.battles_won == 77 && b.rec.trades == 3 && b.rec.nboss == 90 && b.rec.boss[89].wins == 90);
        CHECK(!eb_profile_read(&b, buf, 30));          /* (cut short: not one) */
        buf[0] = 'X';
        CHECK(!eb_profile_read(&b, buf, n));
    }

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
