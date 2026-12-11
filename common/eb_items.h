/* EarthBound's items as the game keeps them, for online trading and the
 * "found something rare" lines: names and kinds from the ROM, and the
 * party's goods and money in RAM. Plain data in and out, no game code. */
#ifndef EB_ITEMS_H
#define EB_ITEMS_H
#include <stdint.h>

#define EI_PARTY_CHARS   0x99CE      /* PARTY_CHARACTERS (char_struct x4, 95 bytes each) */
#define EI_CHAR_SIZE     95
#define EI_ITEMS         35          /* char_struct.items[14] */
#define EI_EQUIP         49          /* char_struct.equipment[4]: 1-based item slots, 0 none */
#define EI_GS            0x97F5      /* GAME_STATE */
#define EI_MONEY         (EI_GS + 60)
#define EI_ESCARGO       (EI_GS + 86)   /* 36 items in storage */
#define EI_PARTY         (EI_GS + 122)  /* party_members[6] */
#define EI_DELIVERY      (EI_GS + 182)  /* delivery_queue_item[3] */
#define EI_MONEY_MAX     99999u         /* the most the game lets you carry */

/* from the ROM (an image without a copier header) */
void ei_name(const uint8_t *rom, int id, char *out, int cap);
int  ei_key(const uint8_t *rom, int id);        /* story and key items: never traded */
int  ei_tradeable(const uint8_t *rom, int id);  /* not key, not one that changes over time (eggs) */
int  ei_rare(const uint8_t *rom, int id);       /* tradeable, sold in no shop, and worth a shout */

/* the party in RAM: characters 1..4 in party order */
int  ei_party(const uint8_t *wram, int chars[4]);
int  ei_char_name(const uint8_t *wram, int ch, char *out, int cap);
int  ei_equipped(const uint8_t *wram, int ch, int slot);           /* slot 0..13 */
/* an unequipped one of this item among the party: 1 and its place, or 0 */
int  ei_find(const uint8_t *wram, int id, int *ch, int *slot);
void ei_remove(uint8_t *wram, int ch, int slot);                    /* the rest move up, as the game does */
int  ei_add(uint8_t *wram, int id);                                 /* to the first with room: the character, or 0 */
int  ei_free_slots(const uint8_t *wram);
void ei_counts(const uint8_t *wram, uint16_t counts[256]);          /* everything the party owns, storage included */
uint32_t ei_money(const uint8_t *wram);
void ei_set_money(uint8_t *wram, uint32_t m);

/* tradeable goods the party holds (not equipped), for a list: item ids */
int  ei_goods(const uint8_t *rom, const uint8_t *wram, uint8_t *ids, int max);

/* ---- a second page of goods ----------------------------------------------
 * Each of the four characters keeps a second page of goods outside the
 * game's memory. Flipping swaps the goods shown (the game's own 14 slots)
 * with that page, for all four at once. Some goods never leave the page
 * the game sees ("pinned"): what is equipped, key and story items, teddy
 * bears (party members of a sort), and goods that change with time (an egg
 * becoming a chick); they show on both pages, first. So every story check,
 * equipping, using and giving works as ever on the page being shown. */
#define EI_PAGE_SLOTS 14
typedef struct {
    uint8_t other[4][EI_PAGE_SLOTS];   /* the page not shown, per character (1..4 at [0..3]); compact */
    uint8_t shown;                     /* 0: page 1 is shown, 1: page 2 */
} ei_pages_t;
int  ei_pinned(const uint8_t *rom, const uint8_t *wram, int ch, int slot);
/* flips to the other page: 0, or the character (1..4) whose goods would not
 * fit (then nothing changed) */
int  ei_flip(const uint8_t *rom, uint8_t *wram, ei_pages_t *pg);
/* how many goods the other page holds (all characters) */
int  ei_other_count(const ei_pages_t *pg);
/* counts as ei_counts, plus the other page */
void ei_counts_all(const uint8_t *wram, const ei_pages_t *pg, uint16_t counts[256]);
#endif
