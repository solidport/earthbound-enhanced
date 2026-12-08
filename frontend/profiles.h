/* Profiles (milestone M3): separate save sets, each with its own Item
 * Randomizer setting, chosen when the profile is created and locked after.
 *
 *   Profile 0  "Original game"  saves/earthbound.srm       (always there)
 *   Profile n  "Randomizer ..."  saves/rando-<mode>-<code>.srm
 *
 * The randomizer works on a copy of the ROM in memory each time a profile
 * starts; the ROM file is never changed (see docs/RANDOMIZER.md). */
#ifndef EB_PROFILES_H
#define EB_PROFILES_H

#include "randomizer.h"

#define EB_MAX_PROFILES 8

typedef struct {
    eb_rando_settings rando;      /* mode ORIGINAL for profile 0 */
    char label[32];               /* "Original game", "Balanced 3FBV-FQFQ" */
} eb_profile_t;

int  prof_count(void);
const eb_profile_t *prof_get(int i);
const char *const *prof_labels(void);          /* for menu choices */
int  prof_load(void);                          /* reads profiles.ini; returns count */
/* Adds a profile (randomizer settings locked from now on); returns its
 * index, or -1 if the list is full or it already exists. */
int  prof_add(const eb_rando_settings *r);
void prof_save_path(int i, char *out, size_t cap);
const char *prof_mode_name(eb_rando_mode m);

#endif
