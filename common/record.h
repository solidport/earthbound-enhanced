/* Player Profile: a save's record (Enhanced Options > Player Profile).
 *
 * Kept with each save slot, next to the game's own save, and saved when it
 * is: battles won, enemies beaten, battles run from, game overs, how far
 * the party has walked, online games and trades, and each boss beaten: how
 * many times, in which New Game+ cycle, and whether it was a rematch.
 *
 * Plain data in and out, so it can be tested; frontend/playerprofile.c
 * watches the game and keeps the files. */
#ifndef EB_RECORD_H
#define EB_RECORD_H

#include <stddef.h>
#include <stdint.h>

#define EB_RECORD_BOSSES 96               /* boss, cycle and rematch kept apart */
#define EB_RECORD_FILE   (8 + 4 * 16 + 8 * EB_RECORD_BOSSES)   /* the most a file can be */

typedef struct {
    uint16_t enemy;                        /* the boss (the game's enemy number) */
    uint8_t  cycle;                        /* New Game+ cycle: 0 the first playthrough */
    uint8_t  rematch;                      /* 1: a rematch (online, twice as tough) */
    uint32_t wins;
} eb_record_boss;

typedef struct {
    uint32_t battles_won, enemies_beaten, ran_away, game_overs;
    uint32_t walked;                       /* pixels the leader has walked on the map */
    uint32_t hosted, joined, trades;       /* online games hosted and joined, trades done */
    int nboss;
    eb_record_boss boss[EB_RECORD_BOSSES]; /* in the order first beaten */
} eb_record;

void eb_record_clear(eb_record *p);
/* a boss beaten once more (in this cycle; a rematch or not) */
void eb_record_boss_won(eb_record *p, int enemy, int cycle, int rematch);
/* the same, that many wins at once (another record's line added in) */
void eb_record_boss_add(eb_record *p, int enemy, int cycle, int rematch, uint32_t wins);
uint32_t eb_record_bosses_won(const eb_record *p);    /* all boss victories */
int eb_record_bosses_kinds(const eb_record *p);       /* how many different bosses (any cycle) */

/* the file: returns its length (EB_RECORD_FILE at most), or 0 if cap is
 * too small; reading returns 1 if it was a profile (fields it doesn't know
 * are skipped, those it lacks stay 0) */
int eb_record_write(const eb_record *p, uint8_t *out, int cap);
int eb_record_read(eb_record *p, const uint8_t *in, int n);

/* "1,234" */
void eb_record_number(uint32_t v, char *out, int cap);
/* how far walked, as the menu says it ("3.2 km", "850 m"): a pixel taken
 * as 5 cm (Ness, 24 pixels tall, is then about 1.2 m) */
void eb_record_distance(uint32_t pixels, char *out, int cap);
/* a boss line's tag: "", " (NG+1)", " (NG+2)", " (rematch)", " (NG+1, rematch)" */
void eb_record_variant(const eb_record_boss *b, char *out, int cap);
/* where a boss comes in the story, the first met 0 (the game's enemy
 * number); one the story doesn't name comes after the rest */
int eb_record_story_rank(int enemy);
/* the boss lines in the order to show them: the first playthrough's bosses
 * in the order the story meets them, then New Game+ 1's the same way, and
 * so on (a rematch just after the same boss). order gets indexes into
 * p->boss; returns how many */
int eb_record_order(const eb_record *p, int order[EB_RECORD_BOSSES]);
/* Bosses beaten before the profile was kept: what the save's event flags
 * say (work RAM, 128 KiB) for this playthrough (cycle), each line raised to
 * at least that many wins. Returns how many lines it raised. */
int eb_record_backfill(eb_record *p, const uint8_t *wram, int cycle);

/* ---- a battle, from work RAM (128 KiB) ----------------------------------
 * The battlers as the game keeps them (BATTLERS_TABLE): who is still up on
 * each side, counted the way the game's COUNT_CHARS does (side 0 the
 * party, 1 the enemies: conscious, not a party helper, not knocked out or
 * diamondized). */
int eb_record_side_up(const uint8_t *wram, int side);
/* the enemies knocked out so far (a bit for each battler slot) */
uint32_t eb_record_enemies_down(const uint8_t *wram);
/* how a battle ended, once it has: 1 won (no enemy up), 2 lost (nobody in
 * the party up), 3 neither (ran away, or the story ended it) */
int eb_record_outcome(const uint8_t *wram);

/* ---- a profile to show another player (online: asked for, sent over) ---- */
typedef struct {
    uint8_t  nparty;                  /* in the party (the four, not guests), in order */
    uint8_t  party[4];                /* each one's character (1..4) */
    char     name[4][6];              /* characters 1..4: the names given them (ASCII) */
    uint8_t  level[4];                /* characters 1..4 */
    uint32_t timer;                   /* frames played */
    eb_record rec;
} eb_profile;
#define EB_PROFILE_FILE (4 + 1 + 4 + 4 * 6 + 4 + 4 + EB_RECORD_FILE)
/* "EBV1", then the party and the record's file; returns the length (0: no room) */
int eb_profile_write(const eb_profile *p, uint8_t *out, int cap);
int eb_profile_read(eb_profile *p, const uint8_t *in, int n);   /* 1 if it is one */

#endif
