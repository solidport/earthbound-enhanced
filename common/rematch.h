/* Boss rematches (online play).
 *
 * A boss the party has beaten waits again at its old spot, a day after it
 * was last beaten, while the player is in an online game. Talking to it
 * asks for a rematch; the fight is the boss's own battle, twice as tough
 * and worth twice the EXP and money. Its story scene never runs again.
 *
 * Which bosses: those that stand on the map as a character until they are
 * beaten (the character's event flag is set by the fight's own script, and
 * the character then goes): the eight Your Sanctuary guardians, Master
 * Belch, the Guardian Diggers, the Clumsy Robot, Master Barf, Mini Barf,
 * Starman Deluxe, the Guardian General and the Krakens. Where each stands,
 * how it looks and its battle all come from the player's ROM.
 *
 * Plain data in and out (ROM image without a copier header, work RAM), so
 * it can be tested; frontend/rematch.c does the rest. */
#ifndef EB_REMATCH_H
#define EB_REMATCH_H

#include <stddef.h>
#include <stdint.h>

#define EB_RM_COUNT   22                 /* bosses; their order is kept in the save's file: only add at the end */
#define EB_RM_DAY     (24 * 60 * 60)     /* seconds until a beaten boss is back */
#define EB_RM_SCRIPT  0xEFF600u          /* where the rematch text goes: unused space at the end of bank EF */
#define EB_RM_SCRIPT_MAX 0x200           /* bytes there that may be used (the bank has 0xA16 to spare) */

typedef struct {
    int      ok;                         /* found as expected in this ROM */
    uint16_t npc;                        /* the character that stands there until beaten */
    uint16_t group;                      /* its battle */
    uint16_t enemy;                      /* the boss itself (its name) */
    uint16_t flag;                       /* event flag: set once beaten */
    uint16_t sprite;                     /* how it looks on the map */
    uint8_t  dir;
    int16_t  x, y;                       /* where it stands (world position, like the party leader's) */
} eb_rm_boss;

/* All the bosses, from the ROM; returns how many were found as expected
 * (the rest are left out: ok = 0). */
int eb_rm_bosses(const uint8_t *rom, size_t len, eb_rm_boss out[EB_RM_COUNT]);

/* The boss's name as the game says it ("the Guardian Digger", "Kraken");
 * capital: "The Guardian Digger" for the start of a sentence. */
int eb_rm_name(const uint8_t *rom, const eb_rm_boss *b, int capital, char *out, int cap);

/* The rematch text, in the game's own text codes, to sit at base: asks
 * (yes/no), fights, and says it was beaten again. The text starts at
 * base + 4 (4 marker bytes first, EB_RM_MARK). Returns its length, or 0 if
 * it would not fit in cap. */
#define EB_RM_MARK "EBRM"
int eb_rm_script(const uint8_t *rom, const eb_rm_boss *b, uint32_t base, uint8_t *out, int cap);

/* 1 if the script space in this image is free for the rematch text: all
 * zero, or already holding one (the marker) */
int eb_rm_space_ok(const uint8_t *rom, size_t len);

/* The battle's enemies twice as tough and worth twice the EXP and money,
 * in a writable image; their old data goes to keep (up to keep_cap bytes).
 * Returns the bytes kept (for eb_rm_unscale), 0 if nothing was changed. */
int  eb_rm_scale(uint8_t *rom, size_t len, int group, uint8_t *keep, int keep_cap);
void eb_rm_unscale(uint8_t *rom, size_t len, const uint8_t *keep, int kept);

/* A battle of the story's bosses (ENEMY_GROUP::BOSS_START on): its boss,
 * the first enemy in it the game marks as one; 0 for any other battle */
int  eb_rm_group_boss(const uint8_t *rom, size_t len, int group);

/* back yet? beaten: its flag is set; last: when it was last beaten (0 not
 * known: beaten before this was kept, so back now) */
int eb_rm_ready(int beaten, long long last, long long now);
/* the event flag in work RAM (128 KiB) */
int eb_rm_flag(const uint8_t *wram, int flag);
/* the party leader at lx,ly facing dir (0 up, clockwise to 7) can talk to
 * a boss standing at bx,by */
int eb_rm_facing(int lx, int ly, int dir, int bx, int by);

#endif
