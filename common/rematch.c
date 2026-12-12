/* See rematch.h. Table layouts from ebsrc (USA): npc_config, the sprite
 * placement table, the battle entry table and enemy_data. */
#include "rematch.h"
#include "eb_items.h"

#include <stdio.h>
#include <string.h>

#define NPC_CONFIG      0x0F8985u        /* NPC_CONFIG_TABLE: npc_config, 17 bytes each */
#define NPC_SIZE        17u
#define PLACE_PTRS      0x0F61E7u        /* SPRITE_PLACEMENT_PTR_TABLE: 32 x 40 areas of 256 x 256 pixels */
#define PLACE_BANK      0x0F0000u
#define PLACE_AREAS     1280
#define BATTLE_PTRS     0x10C60Du        /* BTL_ENTRY_PTR_TABLE: 8 bytes a battle */
#define ENEMIES         0x159589u        /* ENEMY_CONFIGURATION_TABLE: enemy_data, 94 bytes each */
#define ENEMY_SIZE      94u
#define ENEMY_COUNT     231
#define BOSS_GROUPS     448              /* ENEMY_GROUP::BOSS_START */
#define LAST_GROUP      483

/* enemy_data */
enum { EN_HP = 33, EN_PP = 35, EN_EXP = 37, EN_MONEY = 41, EN_OFFENSE = 56, EN_DEFENSE = 58, EN_BOSS = 86 };
/* npc_config */
enum { NC_SPRITE = 1, NC_DIR = 3, NC_FLAG = 6, NC_SHOW = 8 };

/* the character and its battle; the order is the save file's */
static const struct { uint16_t npc, group; } BOSSES[EB_RM_COUNT] = {
    {  209, 450 },   /* Titanic Ant (Giant Step) */
    {  451, 455 },   /* Mondo Mole (Lilliput Steps) */
    {  705, 457 },   /* Trillionage Sprout (Milky Well) */
    {  676, 465 },   /* Shrooom! (Rainy Circle) */
    {  995, 463 },   /* Plague Rat of Doom (Magnet Hill) */
    { 1118, 464 },   /* Thunder and Storm (Pink Cloud) */
    { 1246, 470 },   /* Electro Specter (Lumine Hall) */
    { 1276, 471 },   /* Carbon Dog (Fire Spring) */
    {  697, 456 },   /* Master Belch */
    {  831, 459 },   /* the Guardian Diggers */
    {  832, 459 },
    {  833, 459 },
    {  837, 459 },
    {  838, 459 },
    {  883, 462 },   /* Clumsy Robot */
    { 1229, 469 },   /* Master Barf */
    {  590, 482 },   /* Mini Barf */
    {  672, 466 },   /* Starman Deluxe */
    { 1180, 468 },   /* Guardian General */
    { 1354, 467 },   /* the Krakens */
    { 1355, 467 },
    { 1356, 467 },
};

static unsigned rd16(const uint8_t *p) { return (unsigned)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* the battle's list of enemies: (count, enemy) pairs up to 0xFF */
static const uint8_t *battle_list(const uint8_t *rom, size_t len, int group)
{
    size_t at = BATTLE_PTRS + (size_t)group * 8;
    if (group < 0 || group > LAST_GROUP || at + 4 > len) return NULL;
    uint32_t p = rd32(rom + at);
    if (p < 0xC00000u || (p & 0x3FFFFFu) + 3 * 8 > len) return NULL;
    return rom + (p & 0x3FFFFFu);
}

static int find_spot(const uint8_t *rom, size_t len, unsigned npc, int16_t *x, int16_t *y)
{
    if (PLACE_PTRS + PLACE_AREAS * 2 > len) return 0;
    for (int s = 0; s < PLACE_AREAS; s++) {
        unsigned p = rd16(rom + PLACE_PTRS + (size_t)s * 2);
        if (!p) continue;
        size_t at = PLACE_BANK | p;
        if (at + 2 > len) continue;
        unsigned n = rd16(rom + at);
        at += 2;
        for (unsigned k = 0; k < n && at + 4 <= len; k++, at += 4)
            if (rd16(rom + at) == npc) {
                *x = (int16_t)((s % 32) * 256 + rom[at + 3]);
                *y = (int16_t)((s / 32) * 256 + rom[at + 2]);
                return 1;
            }
    }
    return 0;
}

int eb_rm_group_boss(const uint8_t *rom, size_t len, int group)
{
    if (!rom || group < BOSS_GROUPS || group > LAST_GROUP) return 0;
    const uint8_t *l = battle_list(rom, len, group);
    if (!l) return 0;
    for (int k = 0; k < 8 && l[3 * k] != 0xFF; k++) {         /* (count, enemy) pairs up to 0xFF */
        unsigned e = rd16(l + 3 * k + 1);
        if (!e || e >= ENEMY_COUNT || ENEMIES + (size_t)(e + 1) * ENEMY_SIZE > len) continue;
        if (rom[ENEMIES + (size_t)e * ENEMY_SIZE + EN_BOSS]) return (int)e;
    }
    return 0;
}

int eb_rm_bosses(const uint8_t *rom, size_t len, eb_rm_boss out[EB_RM_COUNT])
{
    int n = 0;
    memset(out, 0, sizeof(eb_rm_boss) * EB_RM_COUNT);
    for (int i = 0; i < EB_RM_COUNT; i++) {
        eb_rm_boss *b = &out[i];
        b->npc = BOSSES[i].npc;
        b->group = BOSSES[i].group;
        size_t c = NPC_CONFIG + (size_t)b->npc * NPC_SIZE;
        if (c + NPC_SIZE > len) continue;
        b->sprite = (uint16_t)rd16(rom + c + NC_SPRITE);
        b->dir = (uint8_t)(rom[c + NC_DIR] & 7);
        b->flag = (uint16_t)rd16(rom + c + NC_FLAG);
        /* shown until its flag is set, which the fight sets */
        if (rom[c + NC_SHOW] != 1 || !b->flag || b->flag > 1024 || !b->sprite) continue;
        const uint8_t *l = battle_list(rom, len, b->group);
        if (!l || l[0] == 0xFF) continue;
        b->enemy = (uint16_t)rd16(l + 1);
        if (!b->enemy || b->enemy >= ENEMY_COUNT || ENEMIES + (size_t)(b->enemy + 1) * ENEMY_SIZE > len) continue;
        if (!rom[ENEMIES + (size_t)b->enemy * ENEMY_SIZE + EN_BOSS]) continue;     /* a boss, as the game marks them */
        if (!find_spot(rom, len, b->npc, &b->x, &b->y)) continue;
        b->ok = 1;
        n++;
    }
    return n;
}

int eb_rm_name(const uint8_t *rom, const eb_rm_boss *b, int capital, char *out, int cap)
{
    if (!ei_enemy_name(rom, b->enemy, out, cap)) return 0;
    if (capital && out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 'a' + 'A');   /* (no ctype: the engine module can't use its table) */
    return 1;
}

/* ---- the text ----------------------------------------------------------- */
typedef struct { uint8_t *p; int n, cap, bad; } tx_t;
static void put(tx_t *t, int b) { if (t->n < t->cap) t->p[t->n] = (uint8_t)b; else t->bad = 1; t->n++; }
static void put32(tx_t *t, uint32_t v) { for (int i = 0; i < 4; i++) put(t, (int)(v >> (8 * i)) & 0xFF); }
/* letters as the game keeps them (ASCII + 0x30); '@' starts a line with the game's bullet */
static void say(tx_t *t, const char *s)
{
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        put(t, c >= 0x20 && c < 0x80 ? c + 0x30 : 0x6F);   /* (anything else as '?') */
    }
}
static void pause(tx_t *t, int frames) { put(t, 0x10); put(t, frames); }        /* 10 xx */
static void next(tx_t *t) { put(t, 0x03); put(t, 0x00); }                      /* wait for a button, new line */
/* a pointer to be filled in later: where it is */
static int hole(tx_t *t) { int at = t->n; put32(t, 0); return at; }
static void fill(tx_t *t, int at, uint32_t v) { for (int i = 0; i < 4 && at + i < t->cap; i++) t->p[at + i] = (uint8_t)(v >> (8 * i)); }

int eb_rm_script(const uint8_t *rom, const eb_rm_boss *b, uint32_t base, uint8_t *out, int cap)
{
    char Name[40], name[40], line[96];
    if (!eb_rm_name(rom, b, 1, Name, sizeof Name) || !eb_rm_name(rom, b, 0, name, sizeof name)) return 0;
    tx_t t = { out, 0, cap, 0 };
    for (int i = 0; i < 4; i++) put(&t, EB_RM_MARK[i]);   /* (as they are: never read as text) */
    snprintf(line, sizeof line, "@%s is back, and it wants a rematch!", Name);
    say(&t, line); next(&t);
    say(&t, "@It looks twice as tough now..."); pause(&t, 30);
    say(&t, " but the EXP and money are doubled, too!"); next(&t);
    say(&t, "@Will you fight?"); put(&t, 0x00);
    /* Yes / No (19 02 ... 02, shown with 1C 07 02, chosen with 11, 12), then
     * 09 02: on to one of two places; B (none chosen) goes on below */
    put(&t, 0x19); put(&t, 0x02); say(&t, "Yes"); put(&t, 0x02);
    put(&t, 0x19); put(&t, 0x02); say(&t, "No"); put(&t, 0x02);
    put(&t, 0x1C); put(&t, 0x07); put(&t, 0x02); put(&t, 0x11); put(&t, 0x12);
    put(&t, 0x09); put(&t, 0x02);
    int yes = hole(&t), no = hole(&t);
    fill(&t, no, base + (uint32_t)t.n);
    say(&t, "@You decided to come back later."); put(&t, 0x03); put(&t, 0x02);
    fill(&t, yes, base + (uint32_t)t.n);
    /* all windows shut (18 04), the battle (1F 23), lost: the end (1B 03) */
    put(&t, 0x18); put(&t, 0x04);
    put(&t, 0x1F); put(&t, 0x23); put(&t, b->group & 0xFF); put(&t, b->group >> 8);
    put(&t, 0x1B); put(&t, 0x03);
    int lost = hole(&t);
    put(&t, 0x18); put(&t, 0x01); put(&t, 0x01);          /* the text window again */
    snprintf(line, sizeof line, "@You beat %s again!", name);
    say(&t, line); next(&t);
    say(&t, "@It will be back for another round in 24 hours."); put(&t, 0x03); put(&t, 0x02);
    fill(&t, lost, base + (uint32_t)t.n);
    put(&t, 0x02);
    return t.bad ? 0 : t.n;
}

int eb_rm_space_ok(const uint8_t *rom, size_t len)
{
    size_t at = EB_RM_SCRIPT & 0x3FFFFFu;
    if (at + EB_RM_SCRIPT_MAX > len) return 0;
    if (!memcmp(rom + at, EB_RM_MARK, 4)) return 1;
    for (int i = 0; i < EB_RM_SCRIPT_MAX; i++) if (rom[at + i]) return 0;
    return 1;
}

/* ---- twice as tough ----------------------------------------------------- */
#define CAP16       32767u               /* as New Game+ (ngplus.c): the battle code's numbers are signed */
#define CAP_OFFENSE 6500u
static void wr16(uint8_t *p, uint32_t v, uint32_t cap) { if (v > cap) v = cap; p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

int eb_rm_scale(uint8_t *rom, size_t len, int group, uint8_t *keep, int keep_cap)
{
    const uint8_t *l = battle_list(rom, len, group);
    if (!l) return 0;
    int kept = 0;
    uint16_t done[8];
    int nd = 0;
    for (int k = 0; k < 8 && l[k * 3] != 0xFF; k++) {
        unsigned id = rd16(l + k * 3 + 1);
        if (!id || id >= ENEMY_COUNT) continue;
        int seen = 0;
        for (int j = 0; j < nd; j++) seen |= done[j] == id;
        if (seen) continue;
        if (kept + 2 + (int)ENEMY_SIZE > keep_cap) break;
        uint8_t *e = rom + ENEMIES + (size_t)id * ENEMY_SIZE;
        keep[kept] = (uint8_t)id; keep[kept + 1] = (uint8_t)(id >> 8);
        memcpy(keep + kept + 2, e, ENEMY_SIZE);
        kept += 2 + (int)ENEMY_SIZE;
        done[nd++] = (uint16_t)id;
        wr16(e + EN_HP, rd16(e + EN_HP) * 2u, CAP16);
        wr16(e + EN_PP, rd16(e + EN_PP) * 2u, CAP16);
        wr16(e + EN_OFFENSE, rd16(e + EN_OFFENSE) * 2u, CAP_OFFENSE);
        wr16(e + EN_DEFENSE, rd16(e + EN_DEFENSE) * 2u, CAP16);
        uint64_t x = (uint64_t)rd32(e + EN_EXP) * 2u;
        if (x > 0xFFFFFFFFu) x = 0xFFFFFFFFu;
        for (int i = 0; i < 4; i++) e[EN_EXP + i] = (uint8_t)(x >> (8 * i));
        wr16(e + EN_MONEY, rd16(e + EN_MONEY) * 2u, CAP16);
    }
    return kept;
}

void eb_rm_unscale(uint8_t *rom, size_t len, const uint8_t *keep, int kept)
{
    for (int at = 0; at + 2 + (int)ENEMY_SIZE <= kept; at += 2 + (int)ENEMY_SIZE) {
        unsigned id = rd16(keep + at);
        if (id >= ENEMY_COUNT || ENEMIES + (size_t)(id + 1) * ENEMY_SIZE > len) continue;
        memcpy(rom + ENEMIES + (size_t)id * ENEMY_SIZE, keep + at + 2, ENEMY_SIZE);
    }
}

/* ---- when and where ----------------------------------------------------- */
int eb_rm_ready(int beaten, long long last, long long now)
{
    if (!beaten) return 0;
    if (last <= 0 || now < last) return 1;               /* not known, or the clock went back */
    return now - last >= EB_RM_DAY;
}

int eb_rm_flag(const uint8_t *wram, int flag)
{
    if (flag < 1 || flag > 1024) return 0;
    return (wram[0x9C08 + ((flag - 1) >> 3)] >> ((flag - 1) & 7)) & 1;   /* EVENT_FLAGS */
}

int eb_rm_facing(int lx, int ly, int dir, int bx, int by)
{
    static const int fx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, fy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
    int vx = bx - lx, vy = by - ly;
    if (vx >= -12 && vx <= 12 && vy >= -12 && vy <= 12) return 1;  /* right next to it */
    if (vx < -48 || vx > 48 || vy < -48 || vy > 48) return 0;
    int d = dir & 7;
    long dot = (long)vx * fx[d] + (long)vy * fy[d];
    if (dot <= 0) return 0;
    long f2 = (long)fx[d] * fx[d] + (long)fy[d] * fy[d];
    return 4 * dot * dot >= ((long)vx * vx + (long)vy * vy) * f2;   /* within 60 degrees of straight ahead */
}
