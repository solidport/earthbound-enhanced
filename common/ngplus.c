/* See ngplus.h. Offsets from ebsrc include/structs.asm (USA). */
#include "ngplus.h"
#include "randomizer.h"

#include <string.h>

/* char_struct */
enum {
    CS_LEVEL = 5, CS_EXP = 6, CS_MAX_HP = 10, CS_MAX_PP = 12,
    CS_OFFENSE = 21,              /* offense..iq: 21..27, base_offense..base_iq: 28..34 */
    CS_BASE = 28,
    CS_ITEMS = 35, CS_EQUIP = 49, /* 14 items, 4 equipment slots (1-based item slot, 0 = none) */
    CS_HP = 69, CS_HP_TARGET = 71, CS_PP = 75, CS_PP_TARGET = 77,
    CS_HP_FRAC = 67, CS_PP_FRAC = 73,
    CS_MISS = 81, CS_RESIST_END = 87, /* miss rate and resistances come from equipment */
    CS_BOOST = 87, CS_BOOST_END = 92  /* boosted speed..luck */
};

/* enemy_data (94 bytes) */
enum { EN_HP = 33, EN_PP = 35, EN_EXP = 37, EN_MONEY = 41, EN_OFFENSE = 56, EN_DEFENSE = 58 };

int eb_ngplus_factor10(int cycle)
{
    if (cycle <= 0) return 10;
    if (cycle >= 62) return EB_NGP_FACTOR10_MAX;
    return 10 + 5 * cycle;           /* 1 -> 15, 2 -> 20, ... 62 and on -> 320 */
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
/* The battle code compares HP, PP, defense and the like as signed 16-bit
 * numbers, and a heavy attack is the attacker's offense x 4, then up to 25%
 * more: so the stats stop where those stay below 32768. */
#define CAP16       32767u
#define CAP_OFFENSE 6500u
static void wr16(uint8_t *p, uint32_t v, uint32_t cap) { if (v > cap) v = cap; p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

int eb_ngplus_exp_times(int setting)
{
    static const int times[4] = { 1, 2, 3, 5 };
    return setting >= 0 && setting < 4 ? times[setting] : 2;
}

int eb_ngplus_bonus_exp(uint8_t *rom, size_t len, int times)
{
    if (times <= 1 || len < EB_ENEMY_TABLE + (size_t)EB_ENEMY_COUNT * EB_ENEMY_SIZE) return 0;
    int n = 0;
    for (unsigned i = 1; i < EB_ENEMY_COUNT; i++) {
        uint8_t *e = rom + EB_ENEMY_TABLE + (size_t)i * EB_ENEMY_SIZE;
        uint32_t x = rd32(e + EN_EXP);
        if (!x) continue;
        uint64_t y = (uint64_t)x * (uint64_t)times;
        wr32(e + EN_EXP, y > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)y);
        n++;
    }
    return n;
}

int eb_ngplus_scale_enemies(uint8_t *rom, size_t len, int cycle)
{
    int f = eb_ngplus_factor10(cycle), n = 0;
    if (f == 10 || len < EB_ENEMY_TABLE + EB_ENEMY_COUNT * EB_ENEMY_SIZE) return 0;
    for (unsigned i = 1; i < EB_ENEMY_COUNT; i++) {          /* 0 is the unused "null" enemy */
        uint8_t *e = rom + EB_ENEMY_TABLE + i * EB_ENEMY_SIZE;
        if (!rd16(e + EN_HP)) continue;
        wr16(e + EN_HP, (uint32_t)rd16(e + EN_HP) * (uint32_t)f / 10, CAP16);
        wr16(e + EN_PP, (uint32_t)rd16(e + EN_PP) * (uint32_t)f / 10, CAP16);
        wr16(e + EN_OFFENSE, (uint32_t)rd16(e + EN_OFFENSE) * (uint32_t)f / 10, CAP_OFFENSE);
        wr16(e + EN_DEFENSE, (uint32_t)rd16(e + EN_DEFENSE) * (uint32_t)f / 10, CAP16);
        uint64_t x = (uint64_t)rd32(e + EN_EXP) * (uint64_t)f / 10;
        wr32(e + EN_EXP, x > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)x);
        wr16(e + EN_MONEY, (uint32_t)rd16(e + EN_MONEY) * (uint32_t)f / 10, CAP16);
        n++;
    }
    return n;
}

void eb_ngplus_capture(eb_ngplus_carry *c, const uint8_t *wram, int next_cycle)
{
    memset(c, 0, sizeof *c);
    c->magic = EB_NGP_MAGIC;
    c->cycle = (uint32_t)(next_cycle < 1 ? 1 : next_cycle);
    for (unsigned i = 0; i < EB_NGP_CHARS; i++)
        memcpy(c->chars[i], wram + EB_WR_PARTY_CHARS + i * EB_CHAR_SIZE, EB_CHAR_SIZE);
    c->money = rd32(wram + EB_WR_GAME_STATE + EB_GS_MONEY);
    c->bank = rd32(wram + EB_WR_GAME_STATE + EB_GS_BANK);
}

void eb_ngplus_apply(const eb_ngplus_carry *c, uint8_t *wram, const uint8_t *rom)
{
    if (c->magic != EB_NGP_MAGIC) return;
    for (unsigned i = 0; i < EB_NGP_CHARS; i++) {
        const uint8_t *s = c->chars[i];
        uint8_t *d = wram + EB_WR_PARTY_CHARS + i * EB_CHAR_SIZE;
        if (!s[CS_LEVEL]) continue;
        d[CS_LEVEL] = s[CS_LEVEL];
        memcpy(d + CS_EXP, s + CS_EXP, 4);
        memcpy(d + CS_MAX_HP, s + CS_MAX_HP, 4);                 /* max HP and PP */
        memcpy(d + CS_BASE, s + CS_BASE, 7);                     /* base stats */
        memcpy(d + CS_BOOST, s + CS_BOOST, CS_BOOST_END - CS_BOOST);
        if (c->gear) {
            /* items: keep everything but key items; equipment follows its item */
            uint8_t map[15] = { 0 }, items[14] = { 0 };
            unsigned k = 0;
            for (unsigned j = 0; j < 14; j++) {
                unsigned id = s[CS_ITEMS + j];
                if (!id || !eb_rando_item_is_safe(rom, id)) continue;
                items[k] = (uint8_t)id;
                map[j + 1] = (uint8_t)(k + 1);
                k++;
            }
            memcpy(d + CS_ITEMS, items, 14);
            for (unsigned j = 0; j < 4; j++) {
                unsigned slot = s[CS_EQUIP + j];
                d[CS_EQUIP + j] = slot <= 14 ? map[slot] : 0;
            }
            memcpy(d + CS_OFFENSE, s + CS_OFFENSE, 7);           /* stats with that equipment */
            memcpy(d + CS_MISS, s + CS_MISS, CS_RESIST_END - CS_MISS);
        } else {
            memcpy(d + CS_OFFENSE, s + CS_BASE, 7);              /* nothing equipped */
            memset(d + CS_EQUIP, 0, 4);
        }
        /* start healthy */
        memcpy(d + CS_HP, s + CS_MAX_HP, 2);
        memcpy(d + CS_HP_TARGET, s + CS_MAX_HP, 2);
        memcpy(d + CS_PP, s + CS_MAX_PP, 2);
        memcpy(d + CS_PP_TARGET, s + CS_MAX_PP, 2);
        memset(d + CS_HP_FRAC, 0, 2);
        memset(d + CS_PP_FRAC, 0, 2);
        memset(d + 14, 0, 7);                                    /* no afflictions */
    }
    if (c->gear) {
        wr32(wram + EB_WR_GAME_STATE + EB_GS_MONEY, c->money);
        wr32(wram + EB_WR_GAME_STATE + EB_GS_BANK, c->bank);
    }
}
