/* The online chat window, drawn sharp at the screen's own resolution on a
 * layer the GPU puts over the picture: its letters can be smaller than the
 * game's own, and stay crisp on any TV and on the GamePad. */
#ifndef EB_CHATLAYER_H
#define EB_CHATLAYER_H

#include <stdint.h>

typedef struct {
    const char *const *lines;   /* oldest first */
    const int *kinds;           /* NP_LINE_*: the colour */
    const long long *times;     /* when each came (0: no time shown) */
    int n;
    int scroll;                 /* the newest lines left out (looking back) */
    int typing;                 /* the chat box is open: more lines, just above it */
    int size;                   /* 0 small, 1 medium, 2 large */
    /* typing "@Pa": the players to pick from, at the bottom (and the one picked) */
    const char *const *names;
    int nnames, pick;
    const char *names_hint;     /* (under them: the keys) */
} eb_chat_view;

/* a line of this kind (to you alone, as a whisper) has "Trade" in it as a
 * link: drawn lit and underlined; a tap or a click on the line follows it */
#define EB_CHAT_KIND_TRADE 15
#define EB_CHAT_LINKS 16

/* a line's kind may also say how long the name it starts with is, and that
 * name's New Game+ colour (ngcolour.h): the name drawn in it */
#define EB_CHAT_KIND(k)            ((k) & 0xFF)
#define EB_CHAT_NAME_TIER(k)       (((k) >> 8) & 0xF)
#define EB_CHAT_NAME_LEN(k)        (((k) >> 16) & 0xFF)
#define EB_CHAT_NAMED(k, tier, len) ((k) | (tier) << 8 | (len) << 16)

/* names_y, names_row: where the names start, and each one's height; the
 * rows with a link (their y from the window's top, and which line) */
typedef struct {
    int x, y, w, h, names_y, names_row, nnames;
    int nlinks, link_y[EB_CHAT_LINKS], link_line[EB_CHAT_LINKS], row_h;
} eb_chat_rect;

/* Lays the window out for a picture pic_w x 224 shown dst_w x dst_h pixels:
 * where it goes (r, in those pixels from the picture's top-left) and, if px
 * is given (r->w x r->h, RGBA8888 as 0xRRGGBBAA), draws it there. Returns 0
 * when there is nothing to show. older/newer (may be NULL): there are lines
 * before the first shown, or after the last (scrolled back). */
int eb_chat_layer(const eb_chat_view *v, int pic_w, int dst_w, int dst_h, uint32_t *px, eb_chat_rect *r,
                  int *older, int *newer);

/* the window as last laid out for a screen (0 TV, 1 GamePad), in the
 * picture's own pixels (pic_w x 224): for taps, clicks and the wheel */
void eb_chat_layer_remember(int screen, const eb_chat_rect *r, int pic_w, int dst_w, int dst_h, int older, int newer);
/* where (x, y in the picture) falls on a screen's window: 0 outside, 1 the
 * window, 2 its "older" arrow, 3 its "newer" arrow, 4 + i the name i */
int  eb_chat_layer_hit(int screen, int x, int y);
/* the line (its index in the view's lines) of a link at (x, y) on a
 * screen's window, or -1 */
int  eb_chat_layer_link(int screen, int x, int y);

/* tests: a line's "HH:MM" (local time) */
void eb_chat_time_text(long long t, char out[8]);

#endif
