/* Item Randomizer (Enhanced Mode).
 *
 * Works on an in-memory copy of the verified US ROM at profile load time.
 * Nothing is written back to the ROM file: a profile stores only the mode
 * and seed, and the same seed always produces the same game.
 *
 * What it changes: gift box contents, shop stock and enemy item drops.
 * What it never touches: key items (types 0, 56, 58, 59), items given by
 * events/NPC scripts, and any slot that holds a key item in the original.
 * That keeps every story path reachable.
 */
#ifndef EB_RANDOMIZER_H
#define EB_RANDOMIZER_H

#include <stddef.h>
#include <stdint.h>

/* Table locations in the US ROM (file offsets, headerless). Verified against
 * SHA-1 d67a8ef3...815a and the ebsrc disassembly structures. */
#define EB_ITEM_TABLE        0x155000u
#define EB_ITEM_COUNT        254u
#define EB_ITEM_SIZE         39u     /* struct item */
#define EB_ITEM_TYPE_OFS     25u
#define EB_ITEM_COST_OFS     26u
#define EB_ITEM_FLAGS_OFS    28u

#define EB_STORE_TABLE       0x1576B2u
#define EB_STORE_COUNT       66u
#define EB_STORE_SLOTS       7u

#define EB_ENEMY_TABLE       0x159589u
#define EB_ENEMY_COUNT       231u
#define EB_ENEMY_SIZE        94u     /* struct enemy_data (USA) */
#define EB_ENEMY_BOSS_OFS    86u
#define EB_ENEMY_DROP_OFS    88u

#define EB_NPC_TABLE         0x0F8985u
#define EB_NPC_COUNT         1584u
#define EB_NPC_SIZE          17u     /* struct npc_config */
#define EB_NPC_TYPE_ITEM_BOX 2u
#define EB_NPC_ITEM_OFS      13u

#define EB_ITEM_NONE         0u

typedef enum {
    EB_RANDO_ORIGINAL = 0,  /* the unmodified game (default) */
    EB_RANDO_OFF = EB_RANDO_ORIGINAL,
    EB_RANDO_SHUFFLE,   /* same items, new places: economy stays as designed */
    EB_RANDO_BALANCED,  /* random items of similar value: early game stays fair */
    EB_RANDO_CHAOS      /* anything from the safe pool, anywhere */
} eb_rando_mode;

typedef struct {
    eb_rando_mode mode;
    uint32_t seed;
    uint8_t  gift_boxes;   /* 1 = randomize gift box contents */
    uint8_t  shops;        /* 1 = randomize shop stock */
    uint8_t  enemy_drops;  /* 1 = randomize enemy drops */
    uint8_t  reserved;
} eb_rando_settings;

typedef struct {
    unsigned gift_boxes;   /* slots changed */
    unsigned shop_slots;
    unsigned enemy_drops;
    unsigned pool_size;    /* number of items eligible */
} eb_rando_result;

/* Default: Balanced, everything on, seed must still be chosen by the caller. */
void eb_rando_defaults(eb_rando_settings *s, uint32_t seed);

/* Returns 1 if item id may be placed or replaced by the randomizer. */
int eb_rando_item_is_safe(const uint8_t *rom, unsigned item);

/* Apply to a 3 MiB headerless ROM image in place. Returns 0 on success,
 * -1 if the image does not look like the supported ROM. */
int eb_rando_apply(uint8_t *rom, size_t len, const eb_rando_settings *s, eb_rando_result *out);

/* 8-character seed code players can share, e.g. "K7QM-2XPA". out >= 10 bytes. */
void eb_rando_seed_code(uint32_t seed, char *out);
int  eb_rando_parse_seed_code(const char *code, uint32_t *seed);

#endif
