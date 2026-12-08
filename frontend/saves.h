/* Save pages and per-slot settings.
 *
 * The game has three save slots. EarthBound Enhanced keeps several "pages"
 * of them: page 1 is the usual saves/earthbound.srm, page n is
 * saves/earthbound-page<n>.srm. On the file screen L and R flip pages.
 *
 * Each slot can carry settings chosen in the game's own new-game setup and
 * locked for that save: the Item Randomizer and the New Game+ cycle. They
 * live in saves/slots.ini, keyed by page and slot. */
#ifndef EB_SAVES_H
#define EB_SAVES_H

#include "randomizer.h"
#include <stddef.h>
#include <time.h>

#define EB_SAVE_PAGES 8

typedef struct {
    eb_rando_settings rando;   /* mode ORIGINAL = no randomizer */
    int ngplus;                /* New Game+ cycle, 0 = first playthrough */
} eb_slot_meta;

/* Reads slots.ini and turns 0.4.23 randomizer profiles (profiles.ini) into
 * save pages. Returns the number of profiles moved. */
int  saves_init(void);
void saves_page_path(int page, char *out, size_t cap);
/* slot 1..3. Returns 1 if the slot has settings (randomizer or NG+). */
int  saves_get(int page, int slot, eb_slot_meta *m);
int  saves_set(int page, int slot, const eb_slot_meta *m);   /* 0 ok */
void saves_label(const eb_slot_meta *m, char *out, size_t cap);  /* "Chaos 3FNT-DBHJ", "Original" */
const char *saves_mode_name(eb_rando_mode m);

/* When each slot was last saved (seconds since 1970, local clock), kept in
 * saves/slottimes.ini. 0: not known. Set 0 to forget (slot erased). */
long long saves_time_get(int page, int slot);
int  saves_time_set(int page, int slot, long long t);   /* 0 ok */

#endif
