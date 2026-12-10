/* New Game+ data layer (common/ngplus.c). The ROM parts run when
 * EB_TEST_ROM points at the player's ROM. */
#include "ngplus.h"
#include "randomizer.h"
#include "rominfo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int bad;
#define CHECK(c, what) do { if (c) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); bad++; } } while (0)

int main(void)
{
    CHECK(eb_ngplus_factor10(0) == 10 && eb_ngplus_factor10(1) == 15 && eb_ngplus_factor10(2) == 20 &&
          eb_ngplus_factor10(4) == 30 && eb_ngplus_factor10(9) == 55 && eb_ngplus_factor10(61) == 315 &&
          eb_ngplus_factor10(62) == 320 && eb_ngplus_factor10(999) == 320 && eb_ngplus_factor10(1 << 30) == 320,
          "strength per cycle: x1.5, x2 ... +0.5 each, x32 from cycle 62 on");

    const char *rp = getenv("EB_TEST_ROM");
    FILE *f = rp ? fopen(rp, "rb") : NULL;
    if (!f) { printf("skip ROM tests (set EB_TEST_ROM)\n"); goto done; }
    static uint8_t file[4 << 20];
    size_t n = fread(file, 1, sizeof file, f);
    fclose(f);
    eb_rom_info info;
    if (!eb_rom_identify(file, n, &info)) { printf("FAIL not the supported ROM\n"); return 1; }
    uint8_t *rom = file + info.offset;
    static uint8_t scaled[3 << 20];
    memcpy(scaled, rom, info.size);
    int changed = eb_ngplus_scale_enemies(scaled, info.size, 1);
    const uint8_t *e0 = rom + EB_ENEMY_TABLE + 1 * EB_ENEMY_SIZE, *e1 = scaled + EB_ENEMY_TABLE + 1 * EB_ENEMY_SIZE;
    unsigned hp0 = e0[33] | e0[34] << 8, hp1 = e1[33] | e1[34] << 8;
    char m[96];
    snprintf(m, sizeof m, "NG+1 enemies: %d changed, enemy 1 HP %u -> %u", changed, hp0, hp1);
    CHECK(changed > 200 && hp1 == hp0 * 15 / 10, m);
    int outside = 0;
    for (size_t i = 0; i < info.size; i++)
        if (scaled[i] != rom[i] && (i < EB_ENEMY_TABLE || i >= EB_ENEMY_TABLE + EB_ENEMY_COUNT * EB_ENEMY_SIZE)) outside++;
    CHECK(outside == 0, "nothing changed outside the enemy table");
    {
        /* the experience setting: only experience, on top of the strength */
        static uint8_t bon[3 << 20];
        memcpy(bon, rom, info.size);
        eb_ngplus_scale_enemies(bon, info.size, 1);
        static uint8_t ref[3 << 20];
        memcpy(ref, bon, info.size);
        CHECK(eb_ngplus_exp_times(0) == 1 && eb_ngplus_exp_times(1) == 2 && eb_ngplus_exp_times(2) == 3 &&
              eb_ngplus_exp_times(3) == 5, "experience setting: x1 x2 x3 x5");
        eb_ngplus_bonus_exp(bon, info.size, 5);
        unsigned bad = 0, other = 0;
        for (size_t k = 0; k < info.size; k++) {
            if (bon[k] == ref[k]) continue;
            size_t o = k - EB_ENEMY_TABLE;
            if (k < EB_ENEMY_TABLE || o / EB_ENEMY_SIZE >= EB_ENEMY_COUNT || o % EB_ENEMY_SIZE < 37 || o % EB_ENEMY_SIZE > 40) other++;
        }
        for (unsigned i = 1; i < EB_ENEMY_COUNT; i++) {
            const uint8_t *a = ref + EB_ENEMY_TABLE + i * EB_ENEMY_SIZE, *b = bon + EB_ENEMY_TABLE + i * EB_ENEMY_SIZE;
            uint32_t x0 = a[37] | a[38] << 8 | a[39] << 16 | (uint32_t)a[40] << 24, x1 = b[37] | b[38] << 8 | b[39] << 16 | (uint32_t)b[40] << 24;
            if (x1 != x0 * 5) bad++;
        }
        CHECK(bad == 0 && other == 0, "experience x5 on top of NG+1: every enemy's experience, nothing else");
    }
    {
        /* far cycles: x32, and no stat past what the battle code can hold */
        static uint8_t far[3 << 20];
        memcpy(far, rom, info.size);
        eb_ngplus_scale_enemies(far, info.size, 500);
        unsigned top_hp = 0, top_off = 0, wrapped = 0;
        for (unsigned i = 1; i < EB_ENEMY_COUNT; i++) {
            const uint8_t *a = rom + EB_ENEMY_TABLE + i * EB_ENEMY_SIZE, *b = far + EB_ENEMY_TABLE + i * EB_ENEMY_SIZE;
            unsigned h0 = a[33] | a[34] << 8, h1 = b[33] | b[34] << 8, o0 = a[56] | a[57] << 8, o1 = b[56] | b[57] << 8;
            if (!h0) continue;
            if (h1 > top_hp) top_hp = h1;
            if (o1 > top_off) top_off = o1;
            if (h1 < h0 || o1 < o0 || h1 != (h0 * 32 > 32767 ? 32767 : h0 * 32)) wrapped++;
        }
        snprintf(m, sizeof m, "NG+500: x32, top HP %u (<= 32767), top offense %u (<= 6500)", top_hp, top_off);
        CHECK(wrapped == 0 && top_hp <= 32767 && top_off <= 6500, m);
    }

    /* a key item and an ordinary one */
    unsigned key = 0, normal = 0;
    for (unsigned id = 1; id < EB_ITEM_COUNT && (!key || !normal); id++) {
        if (!eb_rando_item_is_safe(rom, id)) { if (!key) key = id; }
        else if (!normal) normal = id;
    }
    static uint8_t wram[0x20000];
    uint8_t *ness = wram + EB_WR_PARTY_CHARS;
    ness[5] = 42;                     /* level */
    ness[10] = 0x2C; ness[11] = 0x01; /* max HP 300 */
    ness[35] = (uint8_t)key; ness[36] = (uint8_t)normal;
    ness[49] = 2;                     /* weapon: item slot 2 (the ordinary item) */
    wram[EB_WR_GAME_STATE + EB_GS_MONEY] = 0x10;
    eb_ngplus_carry c;
    eb_ngplus_capture(&c, wram, 1);
    static uint8_t fresh[0x20000];
    fresh[EB_WR_PARTY_CHARS + 5] = 1;
    c.gear = 1;
    eb_ngplus_apply(&c, fresh, rom);
    uint8_t *d = fresh + EB_WR_PARTY_CHARS;
    CHECK(d[5] == 42 && (d[69] | d[70] << 8) == 300, "level and full HP carried");
    CHECK(d[35] == normal && d[36] == 0 && d[49] == 1, "key item dropped, equipment follows its item");
    CHECK(fresh[EB_WR_GAME_STATE + EB_GS_MONEY] == 0x10, "money carried with gear");
    memset(fresh, 0, sizeof fresh);
    c.gear = 0;
    eb_ngplus_apply(&c, fresh, rom);
    CHECK(fresh[EB_WR_PARTY_CHARS + 5] == 42 && fresh[EB_WR_PARTY_CHARS + 35] == 0 &&
          fresh[EB_WR_PARTY_CHARS + 49] == 0 && fresh[EB_WR_GAME_STATE + EB_GS_MONEY] == 0,
          "without gear: levels only, nothing equipped, no money");
done:
    printf(bad ? "\n%d failed\n" : "\nall passed\n", bad);
    return bad != 0;
}
