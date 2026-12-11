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
    ei_name(r, 17, name, sizeof name);
    printf("item 17: %s\n", name);
    /* key items never trade; eggs and chicks change over time */
    static const int keys[] = { 1, 125, 158, 170, 176, 177, 181, 183, 184, 192, 196, 202, 253, 104, 105, 166 };
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) { CHECK(ei_key(r, keys[i])); CHECK(!ei_tradeable(r, keys[i])); }
    CHECK(!ei_tradeable(r, 168) && !ei_tradeable(r, 169));
    /* rare finds; shop goods and pizza aren't */
    static const int rare[] = { 25, 33, 48, 62, 72, 80, 99, 101, 113, 227, 219 };
    for (unsigned i = 0; i < sizeof rare / sizeof rare[0]; i++) { ei_name(r, rare[i], name, sizeof name); if (!ei_rare(r, rare[i])) printf("not rare: %s\n", name); CHECK(ei_rare(r, rare[i])); }
    CHECK(!ei_rare(r, 95) && !ei_rare(r, 17));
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
    printf(fails ? "test_items: %d failed\n" : "test_items: all passed\n", fails);
    return fails != 0;
}
