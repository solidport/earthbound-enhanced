/* See savefix.h. */
#include "savefix.h"

#include <string.h>

static const char sig[] = "HAL Laboratory, inc.";
#define FLAGS_AT (32 + EB_SAVE_GS_SIZE + EB_SAVE_CHARS_SIZE)   /* 1075 */

static void sums(const uint8_t *b, unsigned *add, unsigned *xo)
{
    *add = 0; *xo = 0;
    for (int i = 32; i < EB_SAVE_BLOCK; i += 2) { *add += b[i] + b[i + 1]; *xo ^= (unsigned)(b[i] | b[i + 1] << 8); }
}

void eb_save_checksum(uint8_t *b)
{
    unsigned add, xo;
    sums(b, &add, &xo);
    b[28] = (uint8_t)add; b[29] = (uint8_t)(add >> 8);
    b[30] = (uint8_t)xo; b[31] = (uint8_t)(xo >> 8);
}

int eb_save_checksum_ok(const uint8_t *b)
{
    unsigned add, xo;
    sums(b, &add, &xo);
    return (add & 0xFFFF) == (unsigned)(b[28] | b[29] << 8) && xo == (unsigned)(b[30] | b[31] << 8);
}

int eb_save_fix_shifted(uint8_t *sram, size_t len)
{
    static const uint8_t tail_used[6] = { 0, 0, 0, 0xFF, 0xFF, 0 }, tail_new[6] = { 0 };
    int fixed = 0;
    for (size_t at = 0; at + EB_SAVE_BLOCK <= len; at += EB_SAVE_BLOCK) {
        uint8_t *b = sram + at;
        if (memcmp(b, sig, sizeof sig - 1) != 0 || !eb_save_checksum_ok(b)) continue;
        int any = 0;
        for (int i = 32; i < 32 + EB_SAVE_GS_SIZE && !any; i++) any = b[i] != 0;
        if (!any) continue;                                /* (an empty slot) */
        uint8_t *tail = b + FLAGS_AT - 6;                  /* the sixth party block's last six bytes */
        if (!memcmp(tail, tail_used, 6) || !memcmp(tail, tail_new, 6)) continue;
        memmove(tail + 6, tail, EB_SAVE_FLAGS_SIZE);       /* the flags where the game reads them */
        memcpy(tail, tail_used, 6);
        eb_save_checksum(b);
        fixed++;
    }
    return fixed;
}
