/* New Game+ (milestone M2).
 *
 * When the credits of a finished game start, the party is captured
 * (levels, stats, and optionally gear and money). The player picks a save
 * slot; a new game started there gets the party back, and enemies are
 * tougher each cycle. Key items never carry over, so the story can't break.
 *
 * Pure functions on the ROM image and work RAM, so they can be tested. */
#ifndef EB_NGPLUS_H
#define EB_NGPLUS_H

#include <stddef.h>
#include <stdint.h>

#define EB_CHAR_SIZE      95u        /* struct char_struct (USA) */
#define EB_WR_PARTY_CHARS 0x99CEu    /* PARTY_CHARACTERS: 6 x char_struct */
#define EB_WR_GAME_STATE  0x97F5u    /* GAME_STATE */
#define EB_GS_MONEY       60u        /* game_state::money_carried (dword) */
#define EB_GS_BANK        64u        /* game_state::bank_balance (dword) */
#define EB_NGP_CHARS      4u         /* Ness, Paula, Jeff, Poo */

#define EB_NGP_MAGIC 0x4E47502Bu     /* "NGP+" */

typedef struct {
    uint32_t magic;
    uint32_t cycle;                  /* the cycle this carry starts: 1 = first New Game+ */
    uint32_t gear;                   /* 1: equipment, items and money carry over */
    uint32_t money, bank;
    uint8_t  chars[EB_NGP_CHARS][EB_CHAR_SIZE];
} eb_ngplus_carry;

/* Enemy strength for a cycle, in tenths: 10 (normal), then +5 a cycle (x1.5,
 * x2, x2.5 ...) up to x32 from cycle 62 on. The stats themselves stop where
 * the battle code's numbers would run out (HP 32767, offense 6500). */
#define EB_NGP_FACTOR10_MAX 320

/* New Game+'s experience bonus, on top of the enemies' strength (an
 * Enhanced Options setting, 0..3): x1, x2, x3 or x5. */
int eb_ngplus_exp_times(int setting);
/* Multiply every enemy's experience by `times` (saturating); returns how
 * many enemies changed. */
int eb_ngplus_bonus_exp(uint8_t *rom, size_t len, int times);
int  eb_ngplus_factor10(int cycle);
/* Scale enemy HP, PP, offense, defense, EXP and money in a 3 MiB headerless
 * ROM image. Bosses too. Returns the number of enemies changed. */
int  eb_ngplus_scale_enemies(uint8_t *rom, size_t len, int cycle);

/* From work RAM (128 KiB) at the end of a finished game. */
void eb_ngplus_capture(eb_ngplus_carry *c, const uint8_t *wram, int next_cycle);
/* Into work RAM right after a new game was set up. rom (headerless) tells
 * key items apart. Names, story progress and the new game's own items stay
 * as they are unless gear is set. */
void eb_ngplus_apply(const eb_ngplus_carry *c, uint8_t *wram, const uint8_t *rom);

#endif
