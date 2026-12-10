/* See levels.h. */
#include "levels.h"

#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

void eb_levels_write_table(uint8_t *image)
{
    for (int c = 0; c < 4; c++) {
        const uint8_t *src = image + EB_EXP_TABLE + (size_t)c * 100 * 4;
        uint8_t *dst = image + EB_EXP_TABLE_LONG + (size_t)c * 256 * 4;
        for (int l = 0; l < 100; l++) wr32(dst + l * 4, rd32(src + l * 4));
        /* past 99: each level takes 2% more than the one before, from the
         * game's own last step (98 to 99), up to nine digits in all */
        uint64_t total = rd32(src + 99 * 4);
        double step = (double)(rd32(src + 99 * 4) - rd32(src + 98 * 4));
        for (int l = 100; l < 256; l++) {
            step *= 1.02;
            total += (uint64_t)(step + 0.5);
            if (total > EB_EXP_MAX) total = EB_EXP_MAX;
            wr32(dst + l * 4, (uint32_t)total);
        }
    }
}

uint8_t *eb_levels_rom_image(const uint8_t *rom, size_t rom_len)
{
    if (rom_len != EB_ROM_LEN) return NULL;
    uint8_t *img = (uint8_t *)malloc(EB_ROM_IMAGE_LEN);
    if (!img) return NULL;
    memcpy(img, rom, EB_ROM_LEN);
    memset(img + EB_ROM_LEN, 0, EB_ROM_IMAGE_LEN - EB_ROM_LEN);
    eb_levels_write_table(img);
    return img;
}

uint32_t eb_levels_exp_for(const uint8_t *image, int character, int level)
{
    if (character < 0 || character > 3 || level < 0 || level > 255) return 0;
    return rd32(image + EB_EXP_TABLE_LONG + ((size_t)character * 256 + (size_t)level) * 4);
}
