/* See profiles.h. */
#include "profiles.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROFILES_FILE EB_DATA_ROOT "/profiles.ini"

static eb_profile_t prof[EB_MAX_PROFILES];
static const char *labels[EB_MAX_PROFILES];
static int count;

const char *prof_mode_name(eb_rando_mode m)
{
    switch (m) {
    case EB_RANDO_SHUFFLE:  return "Shuffle";
    case EB_RANDO_BALANCED: return "Balanced";
    case EB_RANDO_CHAOS:    return "Chaos";
    default:                return "Original";
    }
}

static void make_label(eb_profile_t *p)
{
    if (p->rando.mode == EB_RANDO_ORIGINAL) { snprintf(p->label, sizeof p->label, "Original game"); return; }
    char code[12];
    eb_rando_seed_code(p->rando.seed, code);
    snprintf(p->label, sizeof p->label, "%s %s", prof_mode_name(p->rando.mode), code);
}

static void reset(void)
{
    memset(prof, 0, sizeof prof);
    prof[0].rando.mode = EB_RANDO_ORIGINAL;
    make_label(&prof[0]);
    count = 1;
}

int prof_count(void) { return count; }
const eb_profile_t *prof_get(int i) { return (i >= 0 && i < count) ? &prof[i] : &prof[0]; }

const char *const *prof_labels(void)
{
    for (int i = 0; i < count; i++) labels[i] = prof[i].label;
    return labels;
}

int prof_load(void)
{
    reset();
    FILE *f = fopen(PROFILES_FILE, "r");
    if (!f) return count;
    char line[128];
    while (fgets(line, sizeof line, f) && count < EB_MAX_PROFILES) {
        int mode, gift, shops, drops;
        unsigned long seed;
        /* randomizer=<mode>,<seed hex>,<gift boxes>,<shops>,<enemy drops> */
        if (sscanf(line, "randomizer=%d,%lx,%d,%d,%d", &mode, &seed, &gift, &shops, &drops) != 5) continue;
        if (mode < EB_RANDO_SHUFFLE || mode > EB_RANDO_CHAOS) continue;
        eb_profile_t *p = &prof[count++];
        p->rando.mode = (eb_rando_mode)mode;
        p->rando.seed = (uint32_t)seed;
        p->rando.gift_boxes = (uint8_t)!!gift;
        p->rando.shops = (uint8_t)!!shops;
        p->rando.enemy_drops = (uint8_t)!!drops;
        make_label(p);
    }
    fclose(f);
    return count;
}

static int save_all(void)
{
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.tmp", PROFILES_FILE);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "# EarthBound Enhanced profiles. Each has its own save file; its randomizer\n"
               "# settings were chosen when it was created and stay locked.\n");
    for (int i = 1; i < count; i++)
        fprintf(f, "randomizer=%d,%08lX,%d,%d,%d\n", (int)prof[i].rando.mode, (unsigned long)prof[i].rando.seed,
                prof[i].rando.gift_boxes, prof[i].rando.shops, prof[i].rando.enemy_drops);
    if (fclose(f) != 0) return -1;
    remove(PROFILES_FILE);
    return rename(tmp, PROFILES_FILE);
}

int prof_add(const eb_rando_settings *r)
{
    if (r->mode == EB_RANDO_ORIGINAL || count >= EB_MAX_PROFILES) return -1;
    for (int i = 1; i < count; i++)
        if (prof[i].rando.mode == r->mode && prof[i].rando.seed == r->seed) return -1;
    eb_profile_t *p = &prof[count];
    memset(p, 0, sizeof *p);
    p->rando = *r;
    make_label(p);
    count++;
    if (save_all() != 0) { count--; return -1; }
    return count - 1;
}

void prof_save_path(int i, char *out, size_t cap)
{
    const eb_profile_t *p = prof_get(i);
    if (i <= 0 || p->rando.mode == EB_RANDO_ORIGINAL) { snprintf(out, cap, "%s", EB_SRAM_FILE); return; }
    char code[12], c2[12];
    eb_rando_seed_code(p->rando.seed, code);
    int k = 0;
    for (int j = 0; code[j] && k < 10; j++) if (code[j] != '-') c2[k++] = code[j];
    c2[k] = 0;
    snprintf(out, cap, "%s/rando-%s-%s.srm", EB_SAVE_DIR, prof_mode_name(p->rando.mode), c2);
}
