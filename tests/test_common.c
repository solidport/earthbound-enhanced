/* Host-side tests: SHA-1 vectors, and the ROM check if EB_TEST_ROM is set. */
#include "profile.h"
#include "randomizer.h"
#include "rominfo.h"
#include "sha1.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void expect_str(const char *what, const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL %s\n  got  %s\n  want %s\n", what, got, want);
        failures++;
    } else {
        printf("ok   %s\n", what);
    }
}


/* Randomizer checks against the real ROM: determinism, key items never
 * moved, only valid items placed, every mode works. */
static int test_randomizer(const uint8_t *orig, size_t len)
{
    int bad = 0;
    uint8_t *a = malloc(len), *b = malloc(len);
    const char *names[] = { "off", "shuffle", "balanced", "chaos" };

    for (int mode = EB_RANDO_SHUFFLE; mode <= EB_RANDO_CHAOS; mode++) {
        eb_rando_settings s;
        eb_rando_result ra, rb;
        eb_rando_defaults(&s, 0x1234ABCDu);
        s.mode = (eb_rando_mode)mode;
        memcpy(a, orig, len);
        memcpy(b, orig, len);
        if (eb_rando_apply(a, len, &s, &ra) != 0 || eb_rando_apply(b, len, &s, &rb) != 0) {
            printf("FAIL rando %s: apply failed\n", names[mode]); bad++; continue;
        }
        int same = memcmp(a, b, len) == 0;

        /* every changed byte must be inside a randomizable slot, and both old
         * and new values must be safe items */
        unsigned changed = 0, illegal = 0;
        for (size_t i = 0; i < len; i++) {
            if (a[i] == orig[i]) continue;
            changed++;
            int in_box = i >= EB_NPC_TABLE && i < EB_NPC_TABLE + EB_NPC_COUNT * EB_NPC_SIZE &&
                         (i - EB_NPC_TABLE) % EB_NPC_SIZE == EB_NPC_ITEM_OFS &&
                         orig[i - EB_NPC_ITEM_OFS] == EB_NPC_TYPE_ITEM_BOX;
            int in_shop = i >= EB_STORE_TABLE && i < EB_STORE_TABLE + EB_STORE_COUNT * EB_STORE_SLOTS;
            int in_drop = i >= EB_ENEMY_TABLE && i < EB_ENEMY_TABLE + EB_ENEMY_COUNT * EB_ENEMY_SIZE &&
                          (i - EB_ENEMY_TABLE) % EB_ENEMY_SIZE == EB_ENEMY_DROP_OFS;
            if (!(in_box || in_shop || in_drop) ||
                !eb_rando_item_is_safe(orig, orig[i]) || !eb_rando_item_is_safe(orig, a[i]))
                illegal++;
        }

        /* a different seed must give a different game */
        eb_rando_settings s2 = s;
        s2.seed ^= 1;
        memcpy(b, orig, len);
        eb_rando_apply(b, len, &s2, &rb);
        int differs = memcmp(a, b, len) != 0;

        int ok = same && illegal == 0 && changed > 50 && differs;
        printf("%s rando %-8s boxes %u shops %u drops %u pool %u | %u bytes changed, %u illegal%s%s\n",
               ok ? "ok  " : "FAIL", names[mode], ra.gift_boxes, ra.shop_slots, ra.enemy_drops,
               ra.pool_size, changed, illegal, same ? "" : ", NOT deterministic",
               differs ? "" : ", seed has no effect");
        bad += !ok;
    }

    /* profile lock */
    eb_profile_header p;
    eb_rando_settings s;
    eb_rando_defaults(&s, 42);
    eb_profile_create(&p, "Ness", &s, 0x00000300u);
    int lock_ok = (p.locked & EB_PROFILE_LOCK_RANDOMIZER) && !eb_profile_rando_editable(&p) &&
                  p.rando.seed == 42;
    eb_profile_create(&p, "Ness", NULL, 0x00000300u);
    lock_ok &= !(p.locked & EB_PROFILE_LOCK_RANDOMIZER) && p.rando.mode == EB_RANDO_OFF;
    printf("%s profile randomizer lock\n", lock_ok ? "ok  " : "FAIL");
    bad += !lock_ok;

    free(a);
    free(b);
    return bad;
}

int main(void)
{
    char hex[41];
    eb_sha1_hex("", 0, hex);
    expect_str("sha1 empty", hex, "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    eb_sha1_hex("abc", 3, hex);
    expect_str("sha1 abc", hex, "a9993e364706816aba3e25717850c26c9cd0d89d");
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    eb_sha1_hex(two, strlen(two), hex);
    expect_str("sha1 448-bit", hex, "84983e441c3bd26ebaae4aa1f95129e5e54670f1");

    char *million = malloc(1000000);
    memset(million, 'a', 1000000);
    eb_sha1_hex(million, 1000000, hex);
    expect_str("sha1 million a", hex, "34aa973cd4c4daa4f61eeb2bdbad27316534016f");

    /* A wrong-size blob must never be accepted. */
    eb_rom_info info;
    if (eb_rom_identify((const uint8_t *)million, 1000000, &info) != 0) {
        printf("FAIL junk accepted as ROM\n"); failures++;
    } else printf("ok   junk rejected\n");
    free(million);

    /* Seed codes round-trip and reject typos */
    {
        char code[10];
        uint32_t back = 0;
        int bad = 0;
        uint32_t seeds[] = { 0, 1, 0xDEADBEEFu, 0xFFFFFFFFu, 123456789u };
        for (unsigned i = 0; i < 5; i++) {
            eb_rando_seed_code(seeds[i], code);
            if (!eb_rando_parse_seed_code(code, &back) || back != seeds[i]) bad++;
        }
        eb_rando_seed_code(0xDEADBEEFu, code);
        code[2] = code[2] == 'A' ? 'B' : 'A';                 /* typo */
        if (eb_rando_parse_seed_code(code, &back)) bad++;
        printf("%s seed codes (e.g. %s)\n", bad ? "FAIL" : "ok  ", code);
        failures += bad;
    }

    const char *rom = getenv("EB_TEST_ROM");
    if (rom && *rom) {
        FILE *f = fopen(rom, "rb");
        if (!f) { printf("FAIL cannot open %s\n", rom); return 1; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        rewind(f);
        uint8_t *buf = malloc((size_t)n + 512);
        if (fread(buf + 512, 1, (size_t)n, f) != (size_t)n) { printf("FAIL read\n"); return 1; }
        fclose(f);

        int ok = eb_rom_identify(buf + 512, (size_t)n, &info);
        printf("%s real ROM (%s, title \"%s\")\n", ok ? "ok  " : "FAIL", info.sha1, info.title);
        failures += !ok;

        memset(buf, 0, 512);  /* same ROM with a copier header */
        ok = eb_rom_identify(buf, (size_t)n + 512, &info);
        printf("%s headered ROM (header stripped: %d)\n", ok && info.had_header ? "ok  " : "FAIL", info.had_header);
        failures += !(ok && info.had_header);

        failures += test_randomizer(buf + 512, (size_t)n);

        buf[512 + 0x100] ^= 0xFF;  /* one flipped byte = modified ROM */
        ok = eb_rom_identify(buf + 512, (size_t)n, &info);
        printf("%s modified ROM detected as \"%s\"\n",
               (!ok && info.kind == EB_ROM_MODIFIED) ? "ok  " : "FAIL", eb_rom_kind_name(info.kind));
        failures += !(!ok && info.kind == EB_ROM_MODIFIED);
        free(buf);
    } else {
        printf("skip real ROM test (set EB_TEST_ROM)\n");
    }

    printf(failures ? "\n%d FAILURE(S)\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
