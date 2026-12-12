/* New Game+ colours: each cycle its own, for a player's name (chat, name
 * tags, the Online players list, the Player Profile) and for news from that
 * cycle. The original game (0) has none: names keep their usual colour. */
#ifndef EB_NGCOLOUR_H
#define EB_NGCOLOUR_H

#include <stdint.h>
#include <stdio.h>

#define EB_NG_TIERS 9          /* New Game+ 1 .. 9, and 9 for every cycle after */

/* r, g, b for New Game+ 1 .. 9 (index 0: unused) */
static const uint8_t eb_ng_rgb[EB_NG_TIERS + 1][3] = {
    { 248, 248, 248 },
    { 152, 232, 120 },         /* 1 green */
    { 120, 200, 248 },         /* 2 blue */
    { 208, 160, 248 },         /* 3 purple */
    { 248, 128,  96 },         /* 4 orange */
    {  88, 224, 200 },         /* 5 teal */
    { 248, 120, 200 },         /* 6 pink */
    { 240,  80,  80 },         /* 7 red */
    { 208, 240,  72 },         /* 8 lime */
    { 255, 176,  32 },         /* 9 gold, and on */
};

/* a New Game+ cycle's colour (0: none, the original game) */
static inline int eb_ng_tier(int cycle) { return cycle <= 0 ? 0 : cycle > EB_NG_TIERS ? EB_NG_TIERS : cycle; }

/* "Original", "New Game+", "New Game+ 2", ... */
static inline const char *eb_ng_mode_name(int cycle, char *out, int cap)
{
    if (cycle <= 0) return "Original";
    if (cycle == 1) return "New Game+";
    snprintf(out, (size_t)cap, "New Game+ %d", cycle);
    return out;
}

#endif
