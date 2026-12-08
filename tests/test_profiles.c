/* Profiles list (frontend/profiles.c): runs in a scratch folder. */
#include "profiles.h"
#include <stdio.h>
#include <string.h>

static int bad;
#define CHECK(c, what) do { if (c) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); bad++; } } while (0)

int main(void)
{
    remove("./profiles.ini");
    CHECK(prof_load() == 1 && prof_get(0)->rando.mode == EB_RANDO_ORIGINAL, "fresh: only the original game");
    char path[256];
    prof_save_path(0, path, sizeof path);
    CHECK(!strcmp(path, "./saves/earthbound.srm"), "original keeps saves/earthbound.srm");

    eb_rando_settings r;
    eb_rando_defaults(&r, 0x1234ABCDu);
    r.mode = EB_RANDO_BALANCED;
    int a = prof_add(&r);
    CHECK(a == 1, "add balanced");
    CHECK(prof_add(&r) == -1, "same mode and seed refused");
    r.mode = EB_RANDO_CHAOS; r.shops = 0;
    CHECK(prof_add(&r) == 2, "add chaos without shops");

    CHECK(prof_load() == 3, "reloaded from profiles.ini");
    const eb_profile_t *p = prof_get(2);
    CHECK(p->rando.mode == EB_RANDO_CHAOS && p->rando.seed == 0x1234ABCDu && !p->rando.shops && p->rando.gift_boxes,
          "settings survive the round trip");
    char code[12];
    eb_rando_seed_code(0x1234ABCDu, code);
    char want[40];
    snprintf(want, sizeof want, "Balanced %s", code);
    CHECK(!strcmp(prof_labels()[1], want), want);
    prof_save_path(1, path, sizeof path);
    CHECK(!strncmp(path, "./saves/rando-Balanced-", 23) && !strchr(path + 23, '-'), path);

    for (unsigned s = 1; prof_count() < EB_MAX_PROFILES; s++) { r.seed = s; prof_add(&r); }
    r.seed = 999;
    CHECK(prof_add(&r) == -1 && prof_count() == EB_MAX_PROFILES, "list full");
    remove("./profiles.ini");
    printf(bad ? "\n%d failed\n" : "\nall passed\n", bad);
    return bad != 0;
}
