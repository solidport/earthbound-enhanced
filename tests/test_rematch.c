/* common/rematch.c: when a boss is back and whether the party faces it
 * (always), and against the real ROM (EB_ROM=path; skipped without it):
 * where the bosses stand, the rematch text, and twice as tough. */
#include "rematch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static unsigned rd16(const uint8_t *p) { return (unsigned)(p[0] | p[1] << 8); }

/* walk the text the way the game reads it, for the codes the rematch text
 * uses; 1 if it ends where expected and every pointer lands inside it */
static int walk(const uint8_t *s, int n, uint32_t base, int *battle_group, int *menus)
{
    int i = 4;                                              /* (the marker) */
    *battle_group = -1; *menus = 0;
    int ends = 0;
    while (i < n) {
        uint8_t c = s[i];
        if (c >= 0x50) { i++; continue; }                   /* a letter */
        switch (c) {
        case 0x00: case 0x03: case 0x11: case 0x12: i++; break;
        case 0x02: ends++; i++; break;
        case 0x10: i += 2; break;
        case 0x18: i += s[i + 1] == 0x01 ? 3 : 2; break;    /* 18 01 xx (open), 18 04 (close all) */
        case 0x19: i += 2; while (i < n && s[i] != 0x02) i++; i++; break;   /* 19 02 "..." 02 */
        case 0x1C: i += 3; break;                           /* 1C 07 02 */
        case 0x1F: *battle_group = (int)rd16(s + i + 2); i += 4; break;     /* 1F 23 gg gg */
        case 0x1B: case 0x09: {                             /* 1B 03 ptr / 09 02 ptr ptr */
            int k = c == 0x09 ? s[i + 1] : 1;
            if (c == 0x09) (*menus)++;
            for (int j = 0; j < k; j++) {
                uint32_t p = (uint32_t)s[i + 2 + 4 * j] | (uint32_t)s[i + 3 + 4 * j] << 8 | (uint32_t)s[i + 4 + 4 * j] << 16;
                if (p < base + 4 || p >= base + (uint32_t)n || s[i + 5 + 4 * j]) return 0;
            }
            i += 2 + 4 * k;
            break;
        }
        default: return 0;
        }
    }
    return i == n && ends == 3;
}

int main(void)
{
    /* back a day after it was last beaten; never if not beaten */
    CHECK(!eb_rm_ready(0, 0, 1000000));
    CHECK(eb_rm_ready(1, 0, 1000000));                      /* beaten before times were kept */
    CHECK(!eb_rm_ready(1, 1000000, 1000000 + EB_RM_DAY - 1));
    CHECK(eb_rm_ready(1, 1000000, 1000000 + EB_RM_DAY));
    CHECK(eb_rm_ready(1, 1000000, 999000));                 /* the clock went back */

    /* talking to it: in front of the leader, close by */
    CHECK(eb_rm_facing(100, 100, 0, 100, 70));              /* up, it's above */
    CHECK(!eb_rm_facing(100, 100, 4, 100, 70));             /* down, it's above */
    CHECK(eb_rm_facing(100, 100, 2, 130, 110));             /* right, a little below */
    CHECK(!eb_rm_facing(100, 100, 2, 200, 100));            /* too far */
    CHECK(eb_rm_facing(100, 100, 6, 104, 96));              /* standing on it */
    CHECK(eb_rm_facing(100, 100, 3, 130, 130));             /* diagonally */
    CHECK(!eb_rm_facing(100, 100, 2, 105, 140));            /* off to the side */

    /* event flags as the game keeps them (flag 1: bit 0 of the first byte) */
    static uint8_t wram[0x20000];
    wram[0x9C08 + (0xBE - 1) / 8] |= (uint8_t)(1 << ((0xBE - 1) % 8));
    CHECK(eb_rm_flag(wram, 0xBE) && !eb_rm_flag(wram, 0xBF) && !eb_rm_flag(wram, 0) && !eb_rm_flag(wram, 2000));

    const char *path = getenv("EB_ROM");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) { printf("(no EB_ROM: ROM checks skipped)\n"); printf(fails ? "test_rematch: %d failed\n" : "test_rematch: all passed\n", fails); return fails != 0; }
    static uint8_t img[0x400000];
    size_t len = fread(img, 1, sizeof img, f);
    fclose(f);
    uint8_t *rom = img + (len % 0x8000 == 512 ? 512 : 0);
    len -= (size_t)(rom - img);

    eb_rm_boss b[EB_RM_COUNT];
    CHECK(eb_rm_bosses(rom, len, b) == EB_RM_COUNT);
    /* the Titanic Ant guards Giant Step: the shadowy guardian, flag 0xBE */
    CHECK(b[0].ok && b[0].group == 450 && b[0].enemy == 37 && b[0].flag == 0xBE && b[0].sprite == 333);
    CHECK(b[0].x == 1088 && b[0].y == 2144);
    /* a battle's own boss (boss battles only): the Titanic Ant's, Mondo Mole's; none in an ordinary one */
    CHECK(eb_rm_group_boss(rom, len, 450) == 37);
    CHECK(eb_rm_group_boss(rom, len, 455) == b[1].enemy && b[1].enemy);
    CHECK(eb_rm_group_boss(rom, len, 100) == 0 && eb_rm_group_boss(rom, len, 999) == 0);
    for (int i = 0; i < EB_RM_COUNT; i++) CHECK(eb_rm_group_boss(rom, len, b[i].group) == b[i].enemy);
    char name[40];
    CHECK(eb_rm_name(rom, &b[0], 1, name, sizeof name) && !strcmp(name, "Titanic Ant"));
    CHECK(eb_rm_name(rom, &b[9], 1, name, sizeof name) && !strcmp(name, "The Guardian Digger"));
    CHECK(eb_rm_name(rom, &b[9], 0, name, sizeof name) && !strcmp(name, "the Guardian Digger"));
    for (int i = 0; i < EB_RM_COUNT; i++) {
        CHECK(b[i].ok);
        CHECK(b[i].x > 0 && b[i].x < 8192 && b[i].y > 0 && b[i].y < 10240);
        for (int j = 0; j < i; j++) CHECK(b[i].npc != b[j].npc && b[i].flag != b[j].flag);
    }

    /* the text: fits, reads through, and fights the boss's own battle */
    CHECK(eb_rm_space_ok(rom, len));
    for (int i = 0; i < EB_RM_COUNT; i++) {
        uint8_t s[EB_RM_SCRIPT_MAX];
        int n = eb_rm_script(rom, &b[i], EB_RM_SCRIPT, s, sizeof s);
        CHECK(n > 0 && n <= EB_RM_SCRIPT_MAX);
        int g = -1, menus = 0;
        CHECK(n > 0 && walk(s, n, EB_RM_SCRIPT, &g, &menus) && g == b[i].group && menus == 1);
        CHECK(!memcmp(s, EB_RM_MARK, 4));
    }
    {   /* once written there, still free for the next one; not if something else is there */
        uint8_t *at = rom + (EB_RM_SCRIPT & 0x3FFFFF);
        uint8_t s[EB_RM_SCRIPT_MAX];
        int n = eb_rm_script(rom, &b[3], EB_RM_SCRIPT, s, sizeof s);
        memcpy(at, s, (size_t)n);
        CHECK(eb_rm_space_ok(rom, len));
        at[0] = 1;
        CHECK(!eb_rm_space_ok(rom, len));
        memset(at, 0, EB_RM_SCRIPT_MAX);
        CHECK(eb_rm_space_ok(rom, len));
        CHECK(!eb_rm_script(rom, &b[3], EB_RM_SCRIPT, s, 40));   /* too small: nothing */
    }

    /* twice as tough, twice the reward; then as it was. The Titanic Ant's
     * battle has two Black Antoids too */
    {
        static uint8_t before[0x300000];
        memcpy(before, rom, sizeof before);
        const uint8_t *ant = rom + 0x159589 + 37 * 94;
        unsigned hp = rd16(ant + 33), off = rd16(ant + 56);
        uint32_t exp = (uint32_t)ant[37] | (uint32_t)ant[38] << 8 | (uint32_t)ant[39] << 16;
        unsigned money = rd16(ant + 41);
        uint8_t keep[1024];
        int kept = eb_rm_scale(rom, len, 450, keep, sizeof keep);
        CHECK(kept == 2 * (2 + 94));
        CHECK(rd16(ant + 33) == hp * 2 && rd16(ant + 56) == off * 2 && rd16(ant + 41) == money * 2);
        CHECK(((uint32_t)ant[37] | (uint32_t)ant[38] << 8 | (uint32_t)ant[39] << 16) == exp * 2);
        const uint8_t *antoid = rom + 0x159589 + 209 * 94;
        CHECK(rd16(antoid + 33) == 2 * rd16(before + 0x159589 + 209 * 94 + 33));
        eb_rm_unscale(rom, len, keep, kept);
        CHECK(!memcmp(before, rom, sizeof before));
        /* the strongest stay within what the battle code can count */
        kept = eb_rm_scale(rom, len, 470, keep, sizeof keep);       /* Electro Specter */
        const uint8_t *es = rom + 0x159589 + 116 * 94;
        CHECK(kept > 0 && rd16(es + 33) <= 32767 && rd16(es + 56) <= 6500);
        eb_rm_unscale(rom, len, keep, kept);
        CHECK(!memcmp(before, rom, sizeof before));
        CHECK(eb_rm_scale(rom, len, 450, keep, 50) == 0);           /* no room to keep it: nothing changed */
        CHECK(!memcmp(before, rom, sizeof before));
    }

    printf(fails ? "test_rematch: %d failed\n" : "test_rematch: all passed\n", fails);
    return fails != 0;
}
