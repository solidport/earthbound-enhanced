#include "randomizer.h"
#include "rominfo.h"

#include <string.h>

/* Item ids that are not key items by type but are kept in place anyway
 * because they are quest rewards or tied to scripted moments. Grow this list
 * from playtesting rather than loosening the type rules. */
static const uint8_t deny_list[] = {
    209, /* Monkey's Love: Monkey Caves reward */
};

/* ------------------------------------------------------------------ RNG -- */
/* xoshiro128** seeded via splitmix32: small, fast, identical on every
 * platform (no libc rand), so a seed means the same game everywhere. */
typedef struct { uint32_t s[4]; } rng_t;

static uint32_t splitmix32(uint32_t *x)
{
    uint32_t z = (*x += 0x9E3779B9u);
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    return z ^ (z >> 16);
}

static void rng_seed(rng_t *r, uint32_t seed, uint32_t stream)
{
    uint32_t x = seed ^ (stream * 0x632BE5ABu);
    for (int i = 0; i < 4; i++) r->s[i] = splitmix32(&x);
}

static uint32_t rotl(uint32_t v, int k) { return (v << k) | (v >> (32 - k)); }

static uint32_t rng_next(rng_t *r)
{
    uint32_t *s = r->s;
    uint32_t result = rotl(s[1] * 5, 7) * 9;
    uint32_t t = s[1] << 9;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
    s[2] ^= t; s[3] = rotl(s[3], 11);
    return result;
}

/* Unbiased integer in [0, n). */
static uint32_t rng_below(rng_t *r, uint32_t n)
{
    uint32_t limit = (uint32_t)(-(int32_t)n) % n;   /* 2^32 mod n */
    for (;;) {
        uint32_t v = rng_next(r);
        if (v >= limit) return v % n;
    }
}

/* ------------------------------------------------------------ item data -- */
static uint8_t item_type(const uint8_t *rom, unsigned id)
{
    return rom[EB_ITEM_TABLE + id * EB_ITEM_SIZE + EB_ITEM_TYPE_OFS];
}

static unsigned item_cost(const uint8_t *rom, unsigned id)
{
    const uint8_t *p = rom + EB_ITEM_TABLE + id * EB_ITEM_SIZE + EB_ITEM_COST_OFS;
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

int eb_rando_item_is_safe(const uint8_t *rom, unsigned id)
{
    if (id == EB_ITEM_NONE || id >= EB_ITEM_COUNT) return 0;
    for (size_t i = 0; i < sizeof deny_list; i++)
        if (deny_list[i] == id) return 0;
    switch (item_type(rom, id)) {
    case 4:  case 8:                      /* teddy bears, broken gadgets */
    case 16: case 17:                     /* weapons */
    case 20: case 24: case 28:            /* armour */
    case 32: case 36: case 40: case 44:   /* food, drink, condiments */
    case 48:                              /* healing */
    case 52: case 53:                     /* battle items */
        return 1;
    default:                              /* 0, 56, 58, 59 = key items */
        return 0;
    }
}

/* ----------------------------------------------------------------- pools -- */
#define TIERS 6

typedef struct {
    uint8_t  ids[EB_ITEM_COUNT];
    unsigned count;
    uint8_t  tier_of[256];                /* item id -> tier */
    unsigned tier_start[TIERS + 1];       /* ids[] sorted by cost, split in tiers */
} pool_t;

static void pool_build(pool_t *p, const uint8_t *rom, int need_cost)
{
    memset(p, 0, sizeof *p);
    for (unsigned id = 1; id < EB_ITEM_COUNT; id++) {
        if (!eb_rando_item_is_safe(rom, id)) continue;
        if (need_cost && item_cost(rom, id) == 0) continue;
        p->ids[p->count++] = (uint8_t)id;
    }
    /* stable insertion sort by cost, then id: deterministic ordering */
    for (unsigned i = 1; i < p->count; i++) {
        uint8_t v = p->ids[i];
        unsigned c = item_cost(rom, v);
        unsigned j = i;
        while (j > 0 && (item_cost(rom, p->ids[j - 1]) > c ||
                         (item_cost(rom, p->ids[j - 1]) == c && p->ids[j - 1] > v))) {
            p->ids[j] = p->ids[j - 1];
            j--;
        }
        p->ids[j] = v;
    }
    for (unsigned t = 0; t <= TIERS; t++) p->tier_start[t] = p->count * t / TIERS;
    for (unsigned t = 0; t < TIERS; t++)
        for (unsigned i = p->tier_start[t]; i < p->tier_start[t + 1]; i++)
            p->tier_of[p->ids[i]] = (uint8_t)t;
}

static int pool_has(const pool_t *p, uint8_t id)
{
    for (unsigned i = 0; i < p->count; i++) if (p->ids[i] == id) return 1;
    return 0;
}

/* Pick a replacement for `orig` according to the mode. */
static uint8_t pick(const pool_t *p, rng_t *r, eb_rando_mode mode, uint8_t orig)
{
    if (p->count == 0) return orig;
    if (mode == EB_RANDO_BALANCED && pool_has(p, orig)) {
        unsigned t = p->tier_of[orig];
        unsigned lo = p->tier_start[t], hi = p->tier_start[t + 1];
        if (hi > lo) return p->ids[lo + rng_below(r, hi - lo)];
    }
    return p->ids[rng_below(r, p->count)];
}

/* Fisher-Yates over a list of slot pointers' values (Shuffle mode). */
static void shuffle_values(uint8_t **slots, unsigned n, rng_t *r)
{
    for (unsigned i = n; i > 1; i--) {
        unsigned j = rng_below(r, i);
        uint8_t tmp = *slots[i - 1];
        *slots[i - 1] = *slots[j];
        *slots[j] = tmp;
    }
}

/* --------------------------------------------------------------- public -- */
void eb_rando_defaults(eb_rando_settings *s, uint32_t seed)
{
    memset(s, 0, sizeof *s);
    s->mode = EB_RANDO_BALANCED;
    s->seed = seed;
    s->gift_boxes = s->shops = s->enemy_drops = 1;
}

enum { STREAM_BOXES = 1, STREAM_SHOPS = 2, STREAM_DROPS = 3 };

int eb_rando_apply(uint8_t *rom, size_t len, const eb_rando_settings *s, eb_rando_result *out)
{
    eb_rando_result res;
    memset(&res, 0, sizeof res);
    if (out) *out = res;
    if (len != EB_ROM_SIZE) return -1;
    if (rom[EB_ITEM_TABLE + EB_ITEM_TYPE_OFS] != 0xFF) return -1;   /* entry 0 "Null" */
    if (s->mode == EB_RANDO_OFF) return 0;

    static pool_t any, buyable;            /* static: keeps the Wii U stack small */
    static uint8_t *slots[EB_NPC_COUNT + EB_STORE_COUNT * EB_STORE_SLOTS + EB_ENEMY_COUNT];
    pool_build(&any, rom, 0);
    pool_build(&buyable, rom, 1);
    res.pool_size = any.count;
    rng_t r;

    /* Gift boxes */
    if (s->gift_boxes) {
        unsigned n = 0;
        for (unsigned k = 0; k < EB_NPC_COUNT; k++) {
            uint8_t *e = rom + EB_NPC_TABLE + k * EB_NPC_SIZE;
            if (e[0] == EB_NPC_TYPE_ITEM_BOX && eb_rando_item_is_safe(rom, e[EB_NPC_ITEM_OFS]))
                slots[n++] = &e[EB_NPC_ITEM_OFS];
        }
        rng_seed(&r, s->seed, STREAM_BOXES);
        if (s->mode == EB_RANDO_SHUFFLE) shuffle_values(slots, n, &r);
        else for (unsigned i = 0; i < n; i++) *slots[i] = pick(&any, &r, s->mode, *slots[i]);
        res.gift_boxes = n;
    }

    /* Shops: only items with a price, and no duplicates within one shop */
    if (s->shops) {
        rng_seed(&r, s->seed, STREAM_SHOPS);
        unsigned n = 0;
        for (unsigned st = 0; st < EB_STORE_COUNT; st++)
            for (unsigned k = 0; k < EB_STORE_SLOTS; k++) {
                uint8_t *slot = rom + EB_STORE_TABLE + st * EB_STORE_SLOTS + k;
                if (pool_has(&buyable, *slot)) slots[n++] = slot;
            }
        if (s->mode == EB_RANDO_SHUFFLE) shuffle_values(slots, n, &r);
        else for (unsigned i = 0; i < n; i++) *slots[i] = pick(&buyable, &r, s->mode, *slots[i]);

        /* fix duplicates inside a shop (keeps menus clean) */
        for (unsigned st = 0; st < EB_STORE_COUNT; st++) {
            uint8_t *shop = rom + EB_STORE_TABLE + st * EB_STORE_SLOTS;
            for (unsigned a = 0; a < EB_STORE_SLOTS; a++) {
                if (!pool_has(&buyable, shop[a])) continue;
                for (int tries = 0; tries < 16; tries++) {
                    int dup = 0;
                    for (unsigned b = 0; b < a; b++) if (shop[b] == shop[a]) dup = 1;
                    if (!dup) break;
                    shop[a] = pick(&buyable, &r, s->mode == EB_RANDO_SHUFFLE ? EB_RANDO_BALANCED : s->mode, shop[a]);
                }
            }
        }
        res.shop_slots = n;
    }

    /* Enemy drops: replace the item, keep the original drop rate */
    if (s->enemy_drops) {
        unsigned n = 0;
        for (unsigned k = 0; k < EB_ENEMY_COUNT; k++) {
            uint8_t *e = rom + EB_ENEMY_TABLE + k * EB_ENEMY_SIZE;
            if (eb_rando_item_is_safe(rom, e[EB_ENEMY_DROP_OFS])) slots[n++] = &e[EB_ENEMY_DROP_OFS];
        }
        rng_seed(&r, s->seed, STREAM_DROPS);
        if (s->mode == EB_RANDO_SHUFFLE) shuffle_values(slots, n, &r);
        else for (unsigned i = 0; i < n; i++) *slots[i] = pick(&any, &r, s->mode, *slots[i]);
        res.enemy_drops = n;
    }

    if (out) *out = res;
    return 0;
}

/* Crockford base32 without I, L, O, U. 7 chars carry 35 bits (32 used),
 * plus 1 check char: "XXXX-XXXX". */
static const char b32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static unsigned check_of(uint32_t seed)
{
    uint32_t x = seed;
    return splitmix32(&x) & 31u;
}

void eb_rando_seed_code(uint32_t seed, char *out)
{
    char c[8];
    uint64_t v = seed;
    for (int i = 6; i >= 0; i--) { c[i] = b32[v & 31u]; v >>= 5; }
    c[7] = b32[check_of(seed)];
    memcpy(out, c, 4);
    out[4] = '-';
    memcpy(out + 5, c + 4, 4);
    out[9] = '\0';
}

int eb_rando_parse_seed_code(const char *code, uint32_t *seed)
{
    uint64_t v = 0;
    int n = 0;
    unsigned check = 0;
    for (const char *p = code; *p; p++) {
        char ch = *p;
        if (ch == '-' || ch == ' ') continue;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
        if (ch == 'O') ch = '0';
        if (ch == 'I' || ch == 'L') ch = '1';
        const char *f = strchr(b32, ch);
        if (!f || !ch) return 0;
        if (n < 7) v = (v << 5) | (uint64_t)(f - b32);
        else if (n == 7) check = (unsigned)(f - b32);
        else return 0;
        n++;
    }
    if (n != 8 || v > 0xFFFFFFFFu) return 0;
    if (check != check_of((uint32_t)v)) return 0;
    *seed = (uint32_t)v;
    return 1;
}
