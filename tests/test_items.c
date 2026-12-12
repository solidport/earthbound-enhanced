/* common/eb_items.c against the real ROM (EB_ROM=path; skipped without it)
 * and a made-up party in RAM. */
#include "eb_items.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint8_t w[0x20000];
static void put_char(int ch, const char *name, const uint8_t *items, const uint8_t *eq)
{
    uint8_t *c = w + EI_PARTY_CHARS + (ch - 1) * EI_CHAR_SIZE;
    for (int i = 0; name[i]; i++) c[i] = (uint8_t)(name[i] + 0x30);
    memcpy(c + EI_ITEMS, items, 14);
    memcpy(c + EI_EQUIP, eq, 4);
}

int main(void)
{
    /* RAM: Ness (1) and Paula (2) in the party, Jeff (3) not */
    uint8_t ness[14] = { 17, 99, 95, 17, 0 }, ness_eq[4] = { 4, 0, 0, 0 };     /* the 2nd 17 is equipped (slot 4) */
    uint8_t paula[14] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 }, paula_eq[4] = { 0, 3, 0, 14 };
    uint8_t jeff[14] = { 0 }, none[4] = { 0 };
    put_char(1, "Ness", ness, ness_eq);
    put_char(2, "Paula", paula, paula_eq);
    put_char(3, "Jeff", jeff, none);
    w[EI_PARTY] = 1; w[EI_PARTY + 1] = 2; w[EI_PARTY + 2] = 7;            /* 7: someone travelling with them */
    int chars[4];
    CHECK(ei_party(w, chars) == 2 && chars[0] == 1 && chars[1] == 2);
    {   /* who's travelling with them, and what everyone hears when someone joins */
        uint8_t mem[EI_MEMBERS];
        ei_members(w, mem);
        CHECK(mem[1] && mem[2] && mem[7] && !mem[3] && !mem[0]);
        char t[96], lead[16];
        CHECK(ei_leader_name(w, lead, sizeof lead) && !strcmp(lead, "Ness"));
        CHECK(!ei_join_line(w, 1, 0, t, sizeof t));                      /* Ness himself: no news */
        CHECK(ei_join_line(w, 2, 0, t, sizeof t) && strstr(t, "Paula") && strstr(t, "Ness"));
        /* the dog goes by the name the player gave him */
        const char *dog = "Bingo";
        for (int i = 0; dog[i]; i++) w[EI_GS + 36 + i] = (uint8_t)(dog[i] + 0x30);
        CHECK(ei_join_line(w, 7, 0, t, sizeof t) && strstr(t, "Bingo") && strstr(t, "Ness"));
        CHECK(ei_join_line(w, 7, 1, t, sizeof t) && strstr(t, "Bingo"));
        /* Picky (Pokey's brother) in the party list; Buzz Buzz by his flag (18) */
        CHECK(ei_join_line(w, 6, 0, t, sizeof t) && strstr(t, "Picky") && strstr(t, "Ness"));
        CHECK(!mem[EI_BUZZ_BUZZ]);
        w[0x9C08 + 2] |= 0x02;                                          /* event flag 18 */
        ei_members(w, mem);
        CHECK(mem[EI_BUZZ_BUZZ] && mem[1] && mem[7]);
        for (unsigned p = 0; p < 2; p++) {
            CHECK(ei_join_line(w, EI_BUZZ_BUZZ, p, t, sizeof t) && strstr(t, "Buzz Buzz") && strstr(t, "Ness") && strlen(t) <= 80);
            printf("join: %s\n", t);
        }
        w[0x9C08 + 2] &= (uint8_t)~0x02;
        w[0x9C08 + 2] |= 0x01;                                          /* (flag 17: not his) */
        ei_members(w, mem);
        CHECK(!mem[EI_BUZZ_BUZZ]);
        w[0x9C08 + 2] = 0;
        memset(w + EI_GS + 36, 0, 6);
        CHECK(ei_join_line(w, 7, 0, t, sizeof t) && strstr(t, "King"));
        CHECK(ei_join_line(w, 13, 0, t, sizeof t) && strstr(t, "Flying Man"));
        CHECK(!ei_join_line(w, EI_MEMBERS, 0, t, sizeof t) && !ei_join_line(w, 0, 0, t, sizeof t));
        /* every line, with the longest names (5 letters; the dog 6), fits a chat line (80) */
        put_char(1, "Nesss", ness, ness_eq); put_char(2, "Paula", paula, paula_eq);
        put_char(3, "Jeffy", jeff, none); put_char(4, "Poooo", jeff, none);
        for (int i = 0; i < 6; i++) w[EI_GS + 36 + i] = (uint8_t)('W' + 0x30);
        for (int m = 2; m < EI_MEMBERS; m++)
            for (unsigned p = 0; p < 2; p++) {
                int ok = ei_join_line(w, m, p, t, sizeof t);
                CHECK(ok);
                if (ok) CHECK(strlen(t) <= 80 && strstr(t, "Nesss") && !strchr(t, '%'));
            }
        /* while Ness is away, whoever leads */
        w[EI_PARTY] = 3; w[EI_PARTY + 1] = 8; w[EI_PARTY + 2] = 0;
        CHECK(ei_join_line(w, 8, 0, t, sizeof t) && strstr(t, "Tony") && strstr(t, "Jeffy"));
        memset(w + EI_GS + 36, 0, 6);
        put_char(1, "Ness", ness, ness_eq); put_char(3, "Jeff", jeff, none); memset(w + EI_PARTY_CHARS + 3 * EI_CHAR_SIZE, 0, 5);
        w[EI_PARTY] = 1; w[EI_PARTY + 1] = 2; w[EI_PARTY + 2] = 7;
    }
    int ch, slot;
    CHECK(ei_find(w, 17, &ch, &slot) && ch == 1 && slot == 0);             /* not the equipped one in slot 3 */
    CHECK(ei_free_slots(w) == 10);
    /* removing slot 1 moves the rest up and the equipped slot number with them */
    ei_remove(w, 1, 1);
    const uint8_t *n = w + EI_PARTY_CHARS + EI_ITEMS;
    CHECK(n[0] == 17 && n[1] == 95 && n[2] == 17 && n[3] == 0);
    CHECK(w[EI_PARTY_CHARS + EI_EQUIP] == 3);
    CHECK(ei_equipped(w, 1, 2) && !ei_equipped(w, 1, 0));
    /* Paula's 14th slot is equipped: removing her 2nd shifts both numbers */
    ei_remove(w, 2, 1);
    const uint8_t *pe = w + EI_PARTY_CHARS + EI_CHAR_SIZE + EI_EQUIP;
    CHECK(pe[1] == 2 && pe[3] == 13);
    CHECK(ei_add(w, 200) == 1 && n[3] == 200);
    ei_set_money(w, 12345);
    CHECK(ei_money(w) == 12345);
    uint16_t counts[256];
    w[EI_ESCARGO + 5] = 99;
    ei_counts(w, counts);
    CHECK(counts[99] == 1 && counts[17] == 2 && counts[0] == 0);

    {   /* battle news lines, with names as long as they come: always a chat line (80) */
        char t[160];
        static const char *const enemies[] = { "", "Frank", "the Master Criminal Worm", "the Plague Rat of Doom" };
        static const char *const moves[] = { "", "PSI Fire", "PSI Starstorm" };
        for (int e = 0; e < 4; e++)
            for (int m = 0; m < 3; m++)
                for (unsigned p = 0; p < 6; p++) {
                    CHECK(ei_ko_line(t, sizeof t, "Paula", "Nesss", enemies[e], moves[m], p) && strlen(t) <= 80 && strstr(t, "Paula from Nesss's party"));
                    if (e) CHECK(strlen(t) <= 80);
                    CHECK(ei_beaten_line(t, sizeof t, "Nesss", enemies[e], p) && strlen(t) <= 80 && strstr(t, "Nesss"));
                }
        CHECK(ei_ko_line(t, sizeof t, "Ness", "", "the Starman", "PSI Fire", 0) && strstr(t, "Starman") && strstr(t, "PSI Fire") && !strstr(t, "party"));
        CHECK(ei_ko_line(t, sizeof t, "Paula", "Ness", "Frank", "", 0) && strstr(t, "Frank") && strstr(t, "Paula from Ness's party"));
        CHECK(ei_beaten_line(t, sizeof t, "Ness", "Frank", 0) && strstr(t, "Frank"));
        /* SMAAAAASH!!: who on whom, or the enemy on who (its name starting the sentence) */
        for (int e = 0; e < 4; e++)
            for (unsigned p = 0; p < 6; p++)
                for (int mine = 0; mine < 2; mine++) {
                    CHECK(ei_smash_line(t, sizeof t, mine, "Paula", "Nesss", enemies[e], p) && strlen(t) <= 80);
                    CHECK(strstr(t, "SMAAAAASH!!") && strstr(t, "Paula from Nesss's party"));
                }
        ei_smash_line(t, sizeof t, 1, "Ness", "", "the Spiteful Crow", 0);
        CHECK(strstr(t, "Ness") && strstr(t, "the Spiteful Crow") && !strstr(t, "party"));
        ei_smash_line(t, sizeof t, 0, "Paula", "Ness", "the Spiteful Crow", 0);
        CHECK(strstr(t, "The Spiteful Crow") && strstr(t, "Paula from Ness's party"));
        printf("smash: %s\n", t);
        /* notable foes (the Starmen, the Krakens, Evil Mani-Mani): a line as the fight begins and when it's won */
        CHECK(ei_enemy_notable(67) && ei_enemy_notable(188) && ei_enemy_notable(137) && ei_enemy_notable(49) && !ei_enemy_notable(1) && !ei_enemy_notable(0));
        for (int e = 0; e < 4; e++)
            for (unsigned p = 0; p < 8; p++)
                for (int won = 0; won < 2; won++)
                    CHECK(ei_foe_line(t, sizeof t, "Nesss", enemies[e], won, p) && strlen(t) <= 80 && strstr(t, "Nesss"));
        ei_foe_line(t, sizeof t, "Ness", "the Starman Super", 1, 0);
        printf("foe: %s\n", t);
    }

    const char *path = getenv("EB_ROM");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) { printf("(no EB_ROM: item table checks skipped)\n"); printf(fails ? "test_items: %d failed\n" : "test_items: all passed\n", fails); return fails != 0; }
    static uint8_t rom[0x400000];
    size_t len = fread(rom, 1, sizeof rom, f);
    fclose(f);
    const uint8_t *r = rom + (len % 0x8000 == 512 ? 512 : 0);
    char name[32];
    ei_name(r, 99, name, sizeof name);
    CHECK(!strcmp(name, "Magic truffle"));
    {   /* key item news: the Franklin badge has its own line; every key item's line fits a chat line */
        char t[96];
        CHECK(ei_key_news(r, 1) && ei_key_line(r, 1, "Ness", 0, t, sizeof t) && !strcmp(t, "Ness got the Franklin badge! Lightning, you're grounded!"));
        CHECK(!ei_key_news(r, 173) && !ei_key_line(r, 173, "Ness", 0, t, sizeof t));   /* Temporary goods */
        CHECK(!ei_key_news(r, 99));                                                    /* a Magic truffle: not a key item */
        int n = 0;
        for (int id = 1; id < 254; id++)
            for (unsigned p = 0; p < 4; p++) {
                if (!ei_key_line(r, id, "Nesss", p, t, sizeof t)) continue;
                n++;
                CHECK(strlen(t) <= 80 && strstr(t, "Nesss") && !strchr(t, '%'));
                if (strlen(t) > 80) printf("too long: %s\n", t);
            }
        CHECK(n > 100);
    }
    ei_name(r, 17, name, sizeof name);
    printf("item 17: %s\n", name);
    /* enemies by the name the game uses for them, and PSI moves */
    char en[40];
    CHECK(ei_enemy_name(r, 1, en, sizeof en) && !strcmp(en, "the Insane Cultist"));
    CHECK(ei_enemy_name(r, 40, en, sizeof en) && !strcmp(en, "Plague Rat of Doom"));
    CHECK(!ei_enemy_name(r, 0, en, sizeof en) && !ei_enemy_name(r, 999, en, sizeof en));
    CHECK(ei_move_name(r, 10, en, sizeof en) && !strcmp(en, "PSI Fire"));
    CHECK(ei_move_name(r, 14, en, sizeof en) && !strcmp(en, "PSI Freeze"));
    CHECK(!ei_move_name(r, 4, en, sizeof en) && !ei_move_name(r, 0, en, sizeof en));
    {   /* bosses, and PSI Teleport's places: every line fits a chat line */
        char t[160];
        int bosses = 0;
        for (int id = 1; id < EI_ENEMY_COUNT; id++) {
            if (!ei_enemy_boss(r, id)) continue;
            bosses++;
            ei_enemy_name(r, id, en, sizeof en);
            for (unsigned p = 0; p < 4; p++) {
                CHECK(ei_boss_line(t, sizeof t, "Nesss", en, p) && strlen(t) <= 80 && strstr(t, "Nesss"));
                CHECK(ei_boss_start_line(t, sizeof t, "Nesss", en, p) && strlen(t) <= 80 && strstr(t, "Nesss"));
                if (strlen(t) > 80) printf("too long: %s\n", t);
            }
        }
        printf("%d bosses\n", bosses);
        CHECK(bosses > 20 && ei_enemy_boss(r, 3) == 0);   /* (the Armored Frog; the first Insane Cultist is a boss in the ROM) */
        CHECK(ei_teleport_place(r, 1, en, sizeof en) && !strcmp(en, "Onett"));
        CHECK(ei_teleport_place(r, 10, en, sizeof en) && !strcmp(en, "Deep Darkness"));
        CHECK(!ei_teleport_place(r, 0, en, sizeof en) && !ei_teleport_place(r, 13, en, sizeof en) && !ei_teleport_place(r, 99, en, sizeof en));
        for (int d = 1; d < 16; d++)
            for (unsigned p = 0; p < 3; p++) {
                ei_teleport_place(r, d, en, sizeof en);
                CHECK(ei_teleport_line(t, sizeof t, "Nesss", en, 1, p) && strlen(t) <= 80 && strstr(t, "Nesss"));
                CHECK(ei_teleport_line(t, sizeof t, "Nesss", en, 0, p) && strlen(t) <= 80 && strstr(t, "Nesss"));
            }
        ei_teleport_line(t, sizeof t, "Ness", "Onett", 1, 0);
        CHECK(!strcmp(t, "Whoosh! Ness teleported to Onett!"));
    }
    {
        int longest = 0;
        for (int id = 1; id < EI_ENEMY_COUNT; id++)
            if (ei_enemy_name(r, id, en, sizeof en) && (int)strlen(en) > longest) longest = (int)strlen(en);
        printf("longest enemy name: %d\n", longest);
        CHECK(longest <= 30);
    }
    /* key items never trade; eggs and chicks change over time */
    static const int keys[] = { 1, 125, 158, 170, 176, 177, 181, 183, 184, 192, 196, 202, 253, 104, 105, 166 };
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) { CHECK(ei_key(r, keys[i])); CHECK(!ei_tradeable(r, keys[i])); }
    CHECK(!ei_tradeable(r, 168) && !ei_tradeable(r, 169));
    /* rare finds; shop goods and pizza aren't */
    static const int rare[] = { 25, 33, 48, 62, 72, 80, 99, 101, 113, 227, 219 };
    for (unsigned i = 0; i < sizeof rare / sizeof rare[0]; i++) { ei_name(r, rare[i], name, sizeof name); if (!ei_rare(r, rare[i])) printf("not rare: %s\n", name); CHECK(ei_rare(r, rare[i])); }
    CHECK(!ei_rare(r, 95) && !ei_rare(r, 17) && !ei_rare(r, 18));
    /* worth $1000 or more, though some shop sells it: rare too (both Big League Bats, the Ultimate Bat) */
    CHECK(ei_sold(r, 22) && ei_rare(r, 22) && ei_rare(r, 213) && ei_rare(r, 214) && ei_cost(r, 22) == 3080);
    int nrare = 0, ntrade = 0;
    for (int id = 1; id < 254; id++) { nrare += ei_rare(r, id); ntrade += ei_tradeable(r, id); }
    printf("%d tradeable items, %d of them rare finds\n", ntrade, nrare);

    /* the second page: Ness has a key item (Franklin badge, 1), an equipped
     * bat (17, slot 3), a teddy bear (2) and goods; page 2 has three goods */
    {
        static uint8_t w2[0x20000];
        uint8_t *c = w2 + EI_PARTY_CHARS;
        uint8_t inv[14] = { 99, 1, 17, 95, 2, 101, 0 };
        memcpy(c + EI_ITEMS, inv, 14);
        c[EI_EQUIP] = 3;                           /* the bat, slot 3 */
        w2[EI_PARTY] = 1;
        ei_pages_t pg;
        memset(&pg, 0, sizeof pg);
        pg.other[0][0] = 113; pg.other[0][1] = 114; pg.other[0][2] = 227;
        uint16_t before[256], after[256];
        ei_counts_all(w2, &pg, before);
        CHECK(ei_flip(r, w2, &pg) == 0);
        const uint8_t *it = c + EI_ITEMS;
        /* pinned first (badge, bat, bear), then page 2's goods */
        CHECK(it[0] == 1 && it[1] == 17 && it[2] == 2 && it[3] == 113 && it[4] == 114 && it[5] == 227 && it[6] == 0);
        CHECK(c[EI_EQUIP] == 2);                   /* the bat moved to slot 2, still equipped */
        CHECK(pg.other[0][0] == 99 && pg.other[0][1] == 95 && pg.other[0][2] == 101 && pg.other[0][3] == 0);
        CHECK(pg.shown == 1);
        ei_counts_all(w2, &pg, after);
        CHECK(!memcmp(before, after, sizeof before));   /* nothing lost, nothing made */
        CHECK(ei_flip(r, w2, &pg) == 0);           /* and back */
        CHECK(it[0] == 1 && it[1] == 17 && it[2] == 2 && it[3] == 99 && it[4] == 95 && it[5] == 101 && it[6] == 0);
        CHECK(c[EI_EQUIP] == 2 && pg.shown == 0);
        CHECK(pg.other[0][0] == 113 && pg.other[0][2] == 227);
        /* a page that would not fit beside the pinned: nothing changes */
        for (int k = 0; k < 14; k++) pg.other[0][k] = 99;
        uint8_t keep[14]; memcpy(keep, it, 14);
        CHECK(ei_flip(r, w2, &pg) == 1);
        CHECK(!memcmp(keep, it, 14) && pg.shown == 0);
        CHECK(ei_other_count(&pg) == 14);
    }
    /* page 2 as a bag (0.9.5): Ness carries a key item, an equipped bat in
     * slot 3, a teddy bear and goods; Paula a full page 1; the bag holds
     * three goods for Ness, one for Paula */
    {
        static uint8_t w3[0x20000];
        uint8_t *ness = w3 + EI_PARTY_CHARS, *paula = ness + EI_CHAR_SIZE;
        uint8_t inv[14] = { 99, 1, 17, 95, 2, 101, 0 };
        memcpy(ness + EI_ITEMS, inv, 14);
        ness[EI_EQUIP] = 3;
        for (int k = 0; k < 14; k++) paula[EI_ITEMS + k] = (uint8_t)(k < 13 ? 99 : 1);   /* 13 cookies (99), a badge */
        paula[EI_EQUIP + 1] = 0;
        w3[EI_PARTY] = 1; w3[EI_PARTY + 1] = 2; w3[EI_GS + 175] = 2;
        ei_pages_t pg;
        memset(&pg, 0, sizeof pg);
        pg.other[0][0] = 113; pg.other[0][1] = 17; pg.other[0][2] = 227;
        pg.other[1][0] = 114;
        uint16_t before[256], after[256];
        ei_counts_all(w3, &pg, before);
        uint8_t hand0[14]; memcpy(hand0, ness + EI_ITEMS, 14);
        ei_bag_show(w3, &pg);
        const uint8_t *it = ness + EI_ITEMS;
        /* the bag alone: none of page 1 (no badge, no equipped bat, no bear) */
        CHECK(pg.shown == 1 && it[0] == 113 && it[1] == 17 && it[2] == 227 && it[3] == 0);
        CHECK(ness[EI_EQUIP] == 0 && pg.eq[0][0] == 3);
        CHECK(paula[EI_ITEMS] == 114 && paula[EI_ITEMS + 1] == 0);
        ei_counts_all(w3, &pg, after);
        CHECK(!memcmp(before, after, sizeof before));
        ei_bag_hide(w3, &pg);
        CHECK(pg.shown == 0 && !memcmp(it, hand0, 14) && ness[EI_EQUIP] == 3);
        CHECK(pg.other[0][0] == 113 && pg.other[0][1] == 17 && pg.other[0][2] == 227);
        /* used up in the bag (Paula's 114): the bag closes up */
        ei_bag_show(w3, &pg);
        paula[EI_ITEMS] = 0;
        ei_bag_hide(w3, &pg);
        CHECK(pg.other[1][0] == 0);
        pg.other[1][0] = 114;
        ei_counts_all(w3, &pg, before);
        /* taking the second bat out of the bag (Use, equip): into Ness's
         * first free slot, page 1 shown, the bag closes up */
        ei_bag_show(w3, &pg);
        CHECK(ei_bag_take(r, w3, &pg, 1, 1) == 6);
        CHECK(pg.shown == 0 && it[6] == 17 && ness[EI_EQUIP] == 3);
        CHECK(pg.other[0][0] == 113 && pg.other[0][1] == 227 && pg.other[0][2] == 0);
        ei_counts_all(w3, &pg, after);
        CHECK(!memcmp(before, after, sizeof before));
        /* Paula's page 1 is full: her 114 swaps with her last cookie */
        ei_bag_show(w3, &pg);
        CHECK(ei_bag_take(r, w3, &pg, 2, 0) == 12);
        CHECK(paula[EI_ITEMS + 12] == 114 && paula[EI_ITEMS + 13] == 1 && pg.other[1][0] == 99);
        ei_counts_all(w3, &pg, after);
        CHECK(!memcmp(before, after, sizeof before));
        /* overflow: Paula is full, Ness is not: anyone -> nothing moves */
        int who;
        CHECK(ei_bag_make_room(r, w3, &pg, 0xFF, &who) == 0 && who == 0);
        /* Paula herself: her last cookie (slot 12, the 114 now) goes in the bag */
        CHECK(ei_bag_room(r, w3, &pg, 2) == 2);
        CHECK(ei_bag_make_room(r, w3, &pg, 2, &who) == 114 && who == 2);
        CHECK(paula[EI_ITEMS + 12] == 1 && paula[EI_ITEMS + 13] == 0);   /* the badge moved up: a slot free */
        CHECK(pg.other[1][0] == 99 && pg.other[1][1] == 114);
        /* everyone full: the first with room in the bag */
        paula[EI_ITEMS + 13] = 99;
        for (int k = 0; k < 14; k++) if (!ness[EI_ITEMS + k]) ness[EI_ITEMS + k] = 95;
        ei_counts_all(w3, &pg, before);
        CHECK(ei_bag_room(r, w3, &pg, 0xFF) == 1);
        int id = ei_bag_make_room(r, w3, &pg, 0xFF, &who);
        CHECK(id == 95 && who == 1 && ness[EI_ITEMS + 13] == 0 && ness[EI_EQUIP] == 3);
        ei_counts_all(w3, &pg, after);
        CHECK(!memcmp(before, after, sizeof before));
        /* a full bag and page 1: no room */
        for (int k = 0; k < 14; k++) pg.other[1][k] = 99;
        CHECK(ei_bag_room(r, w3, &pg, 2) == 0);
        CHECK(ei_bag_make_room(r, w3, &pg, 2, &who) == 0 && who == 0);
        /* the hooks: never while the bag is shown */
        int mv, mc;
        ei_bag_show(w3, &pg);
        CHECK(ei_bag_hook(r, w3, &pg, 0, 2, 0, &mv, &mc) == 2 && ei_bag_hook(r, w3, &pg, 1, 0, 0, &mv, &mc) == 0);
        CHECK(ei_bag_hook(r, w3, &pg, 2, 2, 99, &mv, &mc) == 2 && mv == 0);
        ei_bag_hide(w3, &pg);
        /* a 0.9.4 file shown on page 2 (pinned on both): back to page 1 */
        ei_pages_t old;
        memset(&old, 0, sizeof old);
        static uint8_t w4[0x20000];
        uint8_t *n4 = w4 + EI_PARTY_CHARS;
        uint8_t v[14] = { 1, 17, 2, 113, 114, 0 };          /* page 2 shown: pinned, then page 2's goods */
        memcpy(n4 + EI_ITEMS, v, 14);
        n4[EI_EQUIP] = 2;
        old.other[0][0] = 99; old.other[0][1] = 95; old.shown = 1;
        w4[EI_PARTY] = 1;
        CHECK(ei_bag_load(r, w4, &old) == 1 && old.shown == 0);
        CHECK(n4[EI_ITEMS] == 1 && n4[EI_ITEMS + 1] == 17 && n4[EI_ITEMS + 2] == 2 && n4[EI_ITEMS + 3] == 99 && n4[EI_ITEMS + 4] == 95);
        CHECK(old.other[0][0] == 113 && old.other[0][1] == 114 && n4[EI_EQUIP] == 2);
        /* room on page 1 again: the bag's goods come back, oldest first,
         * after the last good on page 1 (equipment where it was) */
        uint16_t c0[256], c1[256];
        ei_counts_all(w4, &old, c0);
        int first, whose;
        CHECK(ei_bag_backfill(w4, &old, &first, &whose) == 2 && first == 113 && whose == 1);
        CHECK(n4[EI_ITEMS + 5] == 113 && n4[EI_ITEMS + 6] == 114 && !old.other[0][0] && n4[EI_EQUIP] == 2);
        ei_counts_all(w4, &old, c1);
        CHECK(!memcmp(c0, c1, sizeof c0));
        for (int k = 0; k < 14; k++) if (!n4[EI_ITEMS + k]) n4[EI_ITEMS + k] = 95;   /* page 1 full: nothing comes back */
        old.other[0][0] = 99;
        CHECK(ei_bag_backfill(w4, &old, &first, &whose) == 0 && old.other[0][0] == 99);
        n4[EI_ITEMS + 13] = 0;                                   /* one slot: one good */
        CHECK(ei_bag_backfill(w4, &old, &first, &whose) == 1 && n4[EI_ITEMS + 13] == 99 && !old.other[0][0]);
        ei_bag_show(w4, &old);                                   /* never while page 2 is shown */
        CHECK(ei_bag_backfill(w4, &old, &first, &whose) == 0);
        ei_bag_hide(w4, &old);
    }
    /* 0.9.17: anyone (a present): each one's two pages before the next one's.
     * Ness's page 1 is full, his bag has room, Paula has room on page 1: it's
     * Ness's (his last good that can go moves to his page 2), not Paula's */
    {
        static uint8_t w5[0x20000];
        uint8_t *ness = w5 + EI_PARTY_CHARS, *paula = ness + EI_CHAR_SIZE;
        for (int k = 0; k < 14; k++) ness[EI_ITEMS + k] = (uint8_t)(k == 0 ? 1 : 99);   /* a badge, 13 cookies */
        paula[EI_ITEMS] = 95;
        w5[EI_PARTY] = 1; w5[EI_PARTY + 1] = 2; w5[EI_GS + 175] = 2;
        ei_pages_t pg;
        memset(&pg, 0, sizeof pg);
        uint16_t before[256], after[256];
        ei_counts_all(w5, &pg, before);
        int who, mv, mc;
        CHECK(ei_bag_room(r, w5, &pg, 0xFF) == 1);
        ei_bag_hook(r, w5, &pg, 0, 0xFF, 0, &mv, &mc);                  /* the room check asks about anyone */
        CHECK(ei_bag_hook(r, w5, &pg, 1, 2, 0, &mv, &mc) == 1);         /* the game said Paula: Ness it is */
        ei_bag_hook(r, w5, &pg, 2, 0xFF, 113, &mv, &mc);                /* about to give it to anyone */
        CHECK(mv == 99 && mc == 1 && ness[EI_ITEMS + 13] == 0 && pg.other[0][0] == 99);
        ei_counts_all(w5, &pg, after);
        CHECK(!memcmp(before, after, sizeof before));
        ness[EI_ITEMS + 13] = 113;                                      /* (the game gives it: Ness's free slot) */
        /* Ness's bag full too: Paula, who has room on page 1 (nothing moves) */
        for (int k = 0; k < 14; k++) pg.other[0][k] = 99;
        CHECK(ei_bag_room(r, w5, &pg, 0xFF) == 2);
        CHECK(ei_bag_make_room(r, w5, &pg, 0xFF, &who) == 0 && who == 0);
        ei_bag_hook(r, w5, &pg, 0, 0xFF, 0, &mv, &mc);
        CHECK(ei_bag_hook(r, w5, &pg, 1, 2, 0, &mv, &mc) == 2);
        /* Paula's page 1 full as well: her page 2 */
        for (int k = 0; k < 14; k++) paula[EI_ITEMS + k] = 95;
        CHECK(ei_bag_room(r, w5, &pg, 0xFF) == 2);
        CHECK(ei_bag_make_room(r, w5, &pg, 0xFF, &who) == 95 && who == 2 && paula[EI_ITEMS + 13] == 0 && pg.other[1][0] == 95);
        paula[EI_ITEMS + 13] = 95;
        /* everyone's two pages full: no room, as the game says */
        for (int k = 0; k < 14; k++) pg.other[1][k] = 95;
        CHECK(ei_bag_room(r, w5, &pg, 0xFF) == 0);
        CHECK(ei_bag_make_room(r, w5, &pg, 0xFF, &who) == 0 && who == 0);
        ei_bag_hook(r, w5, &pg, 0, 0xFF, 0, &mv, &mc);
        CHECK(ei_bag_hook(r, w5, &pg, 1, 0, 0, &mv, &mc) == 0);
        /* only Ness's page 1 with goods that must stay (a badge and Paula's
         * first good does not count): Paula */
        memset(&pg, 0, sizeof pg);
        for (int k = 0; k < 14; k++) ness[EI_ITEMS + k] = 1;
        memset(paula + EI_ITEMS, 0, 14);
        CHECK(ei_bag_room(r, w5, &pg, 0xFF) == 2);
    }
    /* 0.9.17: Give from page 2 (as the game sees it: page 2 to page 2): the
     * good goes on to the one who got it's page 1 when it has room */
    {
        static uint8_t w6[0x20000];
        uint8_t *ness = w6 + EI_PARTY_CHARS, *paula = ness + EI_CHAR_SIZE;
        for (int k = 0; k < 14; k++) ness[EI_ITEMS + k] = 99;            /* Ness: a full page 1 */
        ness[EI_ITEMS] = 17; ness[EI_EQUIP] = 1;                        /* (a bat, equipped) */
        paula[EI_ITEMS] = 95; paula[EI_ITEMS + 1] = 17; paula[EI_EQUIP] = 2;   /* Paula: two goods, one equipped */
        w6[EI_PARTY] = 1; w6[EI_PARTY + 1] = 2; w6[EI_GS + 175] = 2;
        ei_pages_t pg;
        memset(&pg, 0, sizeof pg);
        pg.other[0][0] = 113; pg.other[0][1] = 114; pg.other[0][2] = 227;
        pg.other[1][0] = 101;
        uint16_t before[256], after[256];
        ei_counts_all(w6, &pg, before);
        ei_bag_show(w6, &pg);
        uint8_t rows[4][14];
        for (int c = 0; c < 4; c++) memcpy(rows[c], w6 + EI_PARTY_CHARS + (uint32_t)c * EI_CHAR_SIZE + EI_ITEMS, 14);
        int to, from;
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 0);   /* nothing given */
        /* the game's Give: Ness's 114 (page 2, slot 2) to Paula, after her 101 */
        ei_remove(w6, 1, 1);
        paula[EI_ITEMS + 1] = 114;
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 114 && to == 2 && from == 1);
        CHECK(paula[EI_ITEMS] == 101 && paula[EI_ITEMS + 1] == 0);      /* page 2 as it was */
        CHECK(pg.other[1][0] == 95 && pg.other[1][1] == 17 && pg.other[1][2] == 114 && pg.eq[1][0] == 2);   /* page 1: after her goods */
        ei_counts_all(w6, &pg, after);
        before[114] = before[114];                                      /* (nothing made or lost) */
        CHECK(!memcmp(before, after, sizeof before));
        /* once is enough: the same again finds nothing new */
        for (int c = 0; c < 4; c++) memcpy(rows[c], w6 + EI_PARTY_CHARS + (uint32_t)c * EI_CHAR_SIZE + EI_ITEMS, 14);
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 0);
        /* to Paula, whose page 1 is full: her page 2 keeps it */
        for (int k = 3; k < 14; k++) pg.other[1][k] = 99;
        ei_remove(w6, 1, 0);                                            /* Ness's 113 */
        paula[EI_ITEMS + 1] = 113;
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 0);
        CHECK(paula[EI_ITEMS + 1] == 113);
        /* to oneself (Paula's 101 to Paula: it goes after her last), page 1 full: stays */
        for (int c = 0; c < 4; c++) memcpy(rows[c], w6 + EI_PARTY_CHARS + (uint32_t)c * EI_CHAR_SIZE + EI_ITEMS, 14);
        paula[EI_ITEMS] = 113; paula[EI_ITEMS + 1] = 101;
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 0);
        /* Ness to himself with room on his page 1: it goes there */
        for (int c = 0; c < 4; c++) memcpy(rows[c], w6 + EI_PARTY_CHARS + (uint32_t)c * EI_CHAR_SIZE + EI_ITEMS, 14);
        pg.other[0][13] = 0;                                            /* (a slot free on his page 1) */
        CHECK(ness[EI_ITEMS] == 227 && ness[EI_ITEMS + 1] == 0);
        ness[EI_ITEMS + 1] = 0;
        /* (only one good on his page 2: giving it to himself changes nothing to see) */
        ness[EI_ITEMS + 1] = 95;
        for (int c = 0; c < 4; c++) memcpy(rows[c], w6 + EI_PARTY_CHARS + (uint32_t)c * EI_CHAR_SIZE + EI_ITEMS, 14);
        ness[EI_ITEMS] = 95; ness[EI_ITEMS + 1] = 227;                  /* the 227 to himself */
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 227 && to == 1 && from == 1);
        CHECK(ness[EI_ITEMS] == 95 && ness[EI_ITEMS + 1] == 0 && pg.other[0][13] == 227);
        /* a good dropped (one fewer, no one more): nothing */
        for (int c = 0; c < 4; c++) memcpy(rows[c], w6 + EI_PARTY_CHARS + (uint32_t)c * EI_CHAR_SIZE + EI_ITEMS, 14);
        ei_remove(w6, 1, 0);
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 0);
        /* page 1 shown: never */
        ei_bag_hide(w6, &pg);
        CHECK(ei_bag_given(w6, &pg, (const uint8_t (*)[14])rows, &to, &from) == 0);
    }
    printf(fails ? "test_items: %d failed\n" : "test_items: all passed\n", fails);
    return fails != 0;
}
