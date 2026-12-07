/* Profile (character) header shared by Offline and Online modes.
 *
 * "Game-changing" options such as the Item Randomizer are chosen on the
 * New Game screen and written here once. After creation they are read-only
 * for the life of the profile, in Offline and Online modes alike: the
 * Enhanced Options menu shows them greyed out with a lock icon.
 */
#ifndef EB_PROFILE_H
#define EB_PROFILE_H

#include "randomizer.h"
#include <stdint.h>

#define EB_PROFILE_MAGIC   0x45425046u   /* "EBPF" */
#define EB_PROFILE_VERSION 1u

/* Options locked at creation */
#define EB_PROFILE_LOCK_RANDOMIZER  0x0001u
#define EB_PROFILE_LOCK_NEW_GAME_PLUS 0x0002u   /* reserved for NG+ (M2) */

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t locked;              /* EB_PROFILE_LOCK_* bits set at creation */
    eb_rando_settings rando;      /* mode OFF unless chosen at New Game */
    uint32_t created_build;       /* EB_VERSION as 0xMMmmpp00 */
    uint32_t ng_plus_cycle;       /* 0 = first playthrough */
    char     name[24];            /* profile name shown in menus */
} eb_profile_header;

/* Initialise a brand-new profile. Pass rando == NULL for no randomizer. */
static inline void eb_profile_create(eb_profile_header *p, const char *name,
                                     const eb_rando_settings *rando, uint32_t build)
{
    unsigned i;
    for (i = 0; i < sizeof *p; i++) ((uint8_t *)p)[i] = 0;
    p->magic = EB_PROFILE_MAGIC;
    p->version = EB_PROFILE_VERSION;
    p->created_build = build;
    if (rando && rando->mode != EB_RANDO_OFF) {
        p->rando = *rando;
        p->locked |= EB_PROFILE_LOCK_RANDOMIZER;
    }
    for (i = 0; name && name[i] && i < sizeof p->name - 1; i++) p->name[i] = name[i];
}

/* Randomizer settings can only be chosen when creating a profile. */
static inline int eb_profile_rando_editable(const eb_profile_header *p)
{
    return p == 0;   /* existing profiles: never editable */
}

#endif
