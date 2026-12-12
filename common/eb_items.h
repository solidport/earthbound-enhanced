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
#define EI_RARE_COST 1000
int  ei_rare(const uint8_t *rom, int id);       /* tradeable, and sold in no shop or worth EI_RARE_COST or more: worth a shout */
int  ei_sold(const uint8_t *rom, int id);       /* some shop sells it */
int  ei_cost(const uint8_t *rom, int id);       /* its price in shops ($) */

/* enemies and their moves (battle news): an enemy's name as the game says
 * it ("the Spiteful Crow", "Frank"), and a move's name when it is one with
 * a name (PSI: "PSI Fire"); 1 if there is one */
#define EI_ENEMY_COUNT 231
int  ei_enemy_name(const uint8_t *rom, int id, char *out, int cap);
int  ei_move_name(const uint8_t *rom, int action, char *out, int cap);
/* one of a player's party by name, so no one takes them for the player:
 * "Paula from Ness's party" (owner: the player's hero), or just who (owner
 * "": the player's own hero) */
void ei_party_name(char *out, int cap, const char *who, const char *owner);
/* what everyone hears when one of the party is knocked out (who: their
 * name, owner: the player's, "" for the player's own hero; enemy, move: ""
 * if not known), and when the whole party is beaten */
int  ei_ko_line(char *out, int cap, const char *who, const char *owner, const char *enemy, const char *move, unsigned pick);
int  ei_beaten_line(char *out, int cap, const char *hero, const char *enemy, unsigned pick);
/* a SMAAAAASH!! (a critical hit): one of the party on an enemy (mine: 1), or
 * an enemy on one of the party (mine: 0). who, owner as for ei_ko_line;
 * enemy: "" if not known */
int  ei_smash_line(char *out, int cap, int mine, const char *who, const char *owner, const char *enemy, unsigned pick);
/* an enemy that is a boss (enemy_data::boss); the line when one is beaten */
int  ei_enemy_boss(const uint8_t *rom, int id);
int  ei_boss_line(char *out, int cap, const char *hero, const char *boss, unsigned pick);
/* foes worth a line though they aren't bosses: the Starmen (the Starman,
 * Super, Ghost of, Final; Junior and Deluxe are bosses too), the Krakens
 * and Evil Mani-Mani; and the lines when a fight with one begins, and when
 * it's won */
int  ei_enemy_notable(int id);
int  ei_foe_line(char *out, int cap, const char *hero, const char *foe, int won, unsigned pick);
/* the line when a battle with a boss begins */
int  ei_boss_start_line(char *out, int cap, const char *hero, const char *boss, unsigned pick);
/* PSI Teleport: a place's name (1..15; 0 when it has none); the line when
 * someone arrives there (ok) or crashes on the way (not ok) */
int  ei_teleport_place(const uint8_t *rom, int dest, char *out, int cap);
int  ei_teleport_line(char *out, int cap, const char *hero, const char *place, int ok, unsigned pick);

/* the party in RAM: characters 1..4 in party order */
int  ei_party(const uint8_t *wram, int chars[4]);
int  ei_char_name(const uint8_t *wram, int ch, char *out, int cap);
/* everyone in the party, travellers too (party_members: 1-4 the four, 5-17
 * Pokey, Picky, King, Tony, Bubble Monkey, Dungeon Man, the Flying Men,
 * the bears; and Buzz Buzz, who the game keeps out of that list: a sprite
 * that follows the party while event flag 18 is set): in[m] = 1 for each
 * member m */
#define EI_BUZZ_BUZZ 18
#define EI_MEMBERS 19
void ei_members(const uint8_t *wram, uint8_t in[EI_MEMBERS]);
/* the party leader's name: the first of the four in the party (Ness, or
 * whoever leads while he's away) */
int  ei_leader_name(const uint8_t *wram, char *out, int cap);
/* what everyone online hears when member m joins (pick: any number, to
 * vary it): 1 and the line, or 0 for no one to cheer (Ness, or unknown) */
int  ei_join_line(const uint8_t *wram, int m, unsigned pick, char *out, int cap);
/* a key item someone got (who: the hero's name): worth telling everyone?
 * (story and key items, not the placeholder the game swaps in), and the
 * line for it (pick: any number, to vary it); 0 if not news */
int  ei_key_news(const uint8_t *rom, int id);
int  ei_key_line(const uint8_t *rom, int id, const char *who, unsigned pick, char *out, int cap);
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
 * game's memory (from 0.9.5 a bag: see below). Some goods never leave the
 * page the game sees ("pinned"): what is equipped, key and story items,
 * teddy bears (party members of a sort), and goods that change with time
 * (an egg becoming a chick). ei_flip is how 0.9.3 and 0.9.4 turned pages
 * (the pinned shown on both, first); it is kept to read their files. */
#define EI_PAGE_SLOTS 14
typedef struct {
    uint8_t other[4][EI_PAGE_SLOTS];   /* the page not shown, per character (1..4 at [0..3]); compact */
    uint8_t shown;                     /* 0: page 1 is shown, 1: page 2 */
    uint8_t eq[4][4];                  /* while page 2 is shown: each one's equipment (never in files) */
} ei_pages_t;
#define EI_PAGES_FILE (4 * EI_PAGE_SLOTS + 1)   /* the part of ei_pages_t in files and replay lines */
int  ei_pinned(const uint8_t *rom, const uint8_t *wram, int ch, int slot);
/* flips to the other page: 0, or the character (1..4) whose goods would not
 * fit (then nothing changed) */
int  ei_flip(const uint8_t *rom, uint8_t *wram, ei_pages_t *pg);
/* how many goods the other page holds (all characters) */
int  ei_other_count(const ei_pages_t *pg);
/* counts as ei_counts, plus the other page */
void ei_counts_all(const uint8_t *wram, const ei_pages_t *pg, uint16_t counts[256]);

/* ---- page 2 as a bag (from 0.9.5) -----------------------------------------
 * Page 1 is what everyone carries: the game's own 14 slots, with everything
 * equipped, key items and teddy bears. Page 2 holds only goods that can go
 * (ei_pinned: no), and is shown only while the pause menu's Goods is open;
 * then the game's slots hold page 2 alone (other: page 1, eq: the
 * equipment, set to none meanwhile). No good is ever on both. */
void ei_bag_show(uint8_t *wram, ei_pages_t *pg);           /* page 1 -> page 2 shown */
void ei_bag_hide(uint8_t *wram, ei_pages_t *pg);           /* page 2 -> page 1 shown */
/* a pages file as 0.9.3 and 0.9.4 kept it, with page 2 shown (pinned goods
 * on both): back to page 1, the old way. Returns 1 if anything changed */
int  ei_bag_load(const uint8_t *rom, uint8_t *wram, ei_pages_t *pg);
/* page 2 shown: its good at slot (0-based) goes to page 1, and page 1 is
 * shown. Into a free slot, else it swaps places with the last good that can
 * go in the bag. Returns its slot on page 1 (0-based), -1 if impossible
 * (then nothing changed) */
int  ei_bag_take(const uint8_t *rom, uint8_t *wram, ei_pages_t *pg, int ch, int slot);
/* page 1 full: who (ch) could still take a good by putting one of theirs
 * in the bag. Anyone (0xFF): who gets a good, in party order, the first with
 * room on page 1 or in the bag (each one's two pages before the next one's).
 * 0: nobody */
int  ei_bag_room(const uint8_t *rom, const uint8_t *wram, const ei_pages_t *pg, int ch);
/* a good is about to be given to ch (or 0xFF anyone: the one ei_bag_room
 * names): if their page 1 has no room for it, the last good that can go
 * moves from page 1 to the bag. Returns that good (and *moved: whose), 0 if
 * nothing moved */
int  ei_bag_make_room(const uint8_t *rom, uint8_t *wram, ei_pages_t *pg, int ch, int *moved);
/* page 2 shown, and the game's Give has just handed a good from one page 2
 * to someone (before: the 14 slots of each, 1..4 at [0..3], as they were):
 * if the one who got it has room on page 1, it goes there instead. Giving to
 * oneself counts too. Returns the good (*to: whose, *from: the giver), 0 if
 * nothing moved */
int  ei_bag_given(uint8_t *wram, ei_pages_t *pg, const uint8_t before[4][EI_PAGE_SLOTS], int *to, int *from);
/* room on page 1 again (a good used, sold, given away): goods come back
 * from the bag, oldest first, into each one's free slots. Returns how many
 * (and the first one, and whose) */
int  ei_bag_backfill(uint8_t *wram, ei_pages_t *pg, int *first, int *first_ch);
/* the game's code asks (hooks): what 0 the room check is about to ask
 * (a: the character), 1 its answer (a; returns the answer), 2 a good about
 * to be given (a: the character, x: the good), 3 a good about to be used
 * (a: the character, x: its slot, 1-based; returns the slot to use). The
 * moved good and its owner for a note, else 0. A script's choice of goods
 * (4 shown, 5 a button, 6 chosen, 7 which list) is the frontend's: here
 * nothing changes (5 and 7: 0, else a) */
int  ei_bag_hook(const uint8_t *rom, uint8_t *wram, ei_pages_t *pg, int what, int a, int x, int *moved, int *moved_ch);
#endif
