/* Saves whose event flags were written 6 bytes early (common/savefix.c). */
#include "savefix.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* a block as the game saves it: header, game_state, six party blocks, flags */
static void good_block(uint8_t *b, uint8_t seed)
{
    memset(b, 0, EB_SAVE_BLOCK);
    memcpy(b, "HAL Laboratory, inc.", 20);
    for (int i = 0; i < EB_SAVE_GS_SIZE; i++) b[32 + i] = (uint8_t)(i * 7 + seed);
    for (int c = 0; c < 6; c++) {
        uint8_t *cs = b + 32 + EB_SAVE_GS_SIZE + c * 95;
        for (int i = 0; i < 89; i++) cs[i] = (uint8_t)(c * 13 + i + seed);
        cs[92] = 0xFF; cs[93] = 0xFF;                  /* unknown92, as the game keeps it */
    }
    for (int i = 0; i < EB_SAVE_FLAGS_SIZE; i++) b[32 + EB_SAVE_GS_SIZE + EB_SAVE_CHARS_SIZE + i] = (uint8_t)(i * 3 + 1);
    eb_save_checksum(b);
}

int main(void)
{
    static uint8_t sram[8192], want[8192];
    good_block(sram, 1);
    memcpy(sram + EB_SAVE_BLOCK, sram, EB_SAVE_BLOCK);    /* its second copy */
    good_block(sram + 2 * EB_SAVE_BLOCK, 9);               /* another slot, made by the game */
    memcpy(want, sram, sizeof sram);
    CHECK(eb_save_fix_shifted(sram, sizeof sram) == 0 && !memcmp(sram, want, sizeof sram));   /* good saves: untouched */

    /* the old Save when closing: party blocks 564 bytes long, flags right after */
    for (int k = 0; k < 2; k++) {
        uint8_t *b = sram + k * EB_SAVE_BLOCK;
        memmove(b + 32 + EB_SAVE_GS_SIZE + 564, b + 32 + EB_SAVE_GS_SIZE + EB_SAVE_CHARS_SIZE, EB_SAVE_FLAGS_SIZE);
        memset(b + 32 + EB_SAVE_GS_SIZE + 564 + EB_SAVE_FLAGS_SIZE, 0, 6);
        eb_save_checksum(b);
    }
    CHECK(eb_save_fix_shifted(sram, sizeof sram) == 2);
    CHECK(!memcmp(sram, want, sizeof sram));                  /* just as the game would have saved it */
    CHECK(eb_save_checksum_ok(sram) && eb_save_checksum_ok(sram + EB_SAVE_BLOCK));
    CHECK(eb_save_fix_shifted(sram, sizeof sram) == 0);        /* once only */

    /* a new game's block (sixth party block all zero) and an empty slot: left alone */
    memset(sram + 4 * EB_SAVE_BLOCK, 0, EB_SAVE_BLOCK);
    memcpy(sram + 4 * EB_SAVE_BLOCK, "HAL Laboratory, inc.", 20);
    eb_save_checksum(sram + 4 * EB_SAVE_BLOCK);
    memcpy(want, sram, sizeof sram);
    CHECK(eb_save_fix_shifted(sram, sizeof sram) == 0 && !memcmp(sram, want, sizeof sram));
    printf(fails ? "test_savefix: %d failed\n" : "test_savefix: all passed\n", fails);
    return fails != 0;
}
