/* Levels past 99 (New Game+).
 *
 * The game stops its characters at level 99: the limit is a constant in its
 * code and its experience table (EXP_TABLE) has 100 levels for each of the
 * four. The translator changes that code (native/translator/recomp65.c,
 * LEVEL_CHANGES) so the limit comes from the runtime (g_eb_max_level: 99 as
 * in the original, 255 in New Game+) and the table read is a longer one,
 * 256 levels a character, which lives in the ROM image's expanded bank
 * ($F0:0000, past the end of the 3 MiB cartridge, where nothing else is).
 * Levels 0 to 99 there are the game's own; 100 to 255 carry on its curve.
 */
#ifndef EB_LEVELS_H
#define EB_LEVELS_H

#include <stddef.h>
#include <stdint.h>

#define EB_LEVEL_LIMIT_ORIGINAL 99
#define EB_LEVEL_LIMIT_NGPLUS   255

#define EB_ROM_LEN           0x300000u   /* the cartridge (USA) */
#define EB_ROM_IMAGE_LEN     0x400000u   /* the image the game reads: the cartridge, then the expanded bank */
#define EB_EXP_TABLE         0x158F49u   /* EXP_TABLE ($D5:8F49): 4 characters x 100 levels x 4 bytes */
#define EB_EXP_TABLE_LONG    0x300000u   /* the longer one ($F0:0000): 4 x 256 x 4 */
#define EB_EXP_MAX           999999999u  /* nine digits */

/* The image the game reads: a copy of the 3 MiB ROM followed by the
 * expanded bank with the longer table (malloc'd, EB_ROM_IMAGE_LEN bytes).
 * NULL when out of memory or rom_len is not EB_ROM_LEN. */
uint8_t *eb_levels_rom_image(const uint8_t *rom, size_t rom_len);

/* Write the longer table into an image (from its own EXP_TABLE). */
void eb_levels_write_table(uint8_t *image);

/* Experience a character (0 Ness, 1 Paula, 2 Jeff, 3 Poo) needs for a level
 * (1..255), from an image. */
uint32_t eb_levels_exp_for(const uint8_t *image, int character, int level);

#endif
