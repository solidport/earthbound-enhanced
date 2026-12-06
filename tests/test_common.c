/* Host-side tests: SHA-1 vectors, and the ROM check if EB_TEST_ROM is set. */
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
