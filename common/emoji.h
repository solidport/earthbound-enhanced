/* Emoji for the online chat: small pixel pictures of the port's own,
 * written in a line as one byte each (EB_EMOJI_FIRST and on), which every
 * player's game draws the same. */
#ifndef EB_EMOJI_H
#define EB_EMOJI_H

#include <stdint.h>

#define EB_EMOJI_FIRST 0x80
#define EB_EMOJI_COUNT 20
#define EB_EMOJI_SIZE  8          /* each is 8 x 8 dots */

/* which emoji a byte is (0..EB_EMOJI_COUNT-1), or -1 for none */
static inline int eb_emoji_index(unsigned char c)
{
    return c >= EB_EMOJI_FIRST && c < EB_EMOJI_FIRST + EB_EMOJI_COUNT ? c - EB_EMOJI_FIRST : -1;
}

/* one dot of emoji i: 0 see-through, else 0xRRGGBB | 0x1000000 */
uint32_t eb_emoji_dot(int i, int x, int y);

/* a short name for each ("smile", "heart"...), for logs and tests */
const char *eb_emoji_name(int i);

#endif
