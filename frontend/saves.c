/* See saves.h. */
#include "saves.h"
#include "profiles.h"
#include "platform.h"

#include <stdio.h>
#include <string.h>

#define SLOTS_FILE EB_SAVE_DIR "/slots.ini"
#define TIMES_FILE EB_SAVE_DIR "/slottimes.ini"

static eb_slot_meta meta[EB_SAVE_PAGES + 1][4];
static unsigned char has[EB_SAVE_PAGES + 1][4];
static long long saved_at[EB_SAVE_PAGES + 1][4];

static int write_times(void)
{
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.tmp", TIMES_FILE);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "# EarthBound Enhanced: when each save slot was last saved (seconds since 1970).\n");
    for (int p = 1; p <= EB_SAVE_PAGES; p++)
        for (int s = 1; s <= 3; s++)
            if (saved_at[p][s]) fprintf(f, "page%d.slot%d=%lld\n", p, s, saved_at[p][s]);
    if (fclose(f) != 0) return -1;
    remove(TIMES_FILE);
    return rename(tmp, TIMES_FILE);
}

long long saves_time_get(int page, int slot)
{
    if (page < 1 || page > EB_SAVE_PAGES || slot < 1 || slot > 3) return 0;
    return saved_at[page][slot];
}

int saves_time_set(int page, int slot, long long t)
{
    if (page < 1 || page > EB_SAVE_PAGES || slot < 1 || slot > 3) return -1;
    if (saved_at[page][slot] == t) return 0;
    saved_at[page][slot] = t;
    return write_times();
}

const char *saves_mode_name(eb_rando_mode m) { return prof_mode_name(m); }

void saves_page_path(int page, char *out, size_t cap)
{
    if (page <= 1) snprintf(out, cap, "%s", EB_SRAM_FILE);
    else snprintf(out, cap, "%s/earthbound-page%d.srm", EB_SAVE_DIR, page);
}

static int write_all(void)
{
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.tmp", SLOTS_FILE);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "# EarthBound Enhanced: settings locked to each save slot when it was started.\n"
               "# page<p>.slot<s>=randomizer mode,seed,gift boxes,shops,enemy drops,new game+ cycle\n");
    for (int p = 1; p <= EB_SAVE_PAGES; p++)
        for (int s = 1; s <= 3; s++) {
            if (!has[p][s]) continue;
            const eb_slot_meta *m = &meta[p][s];
            fprintf(f, "page%d.slot%d=%d,%08lX,%d,%d,%d,%d\n", p, s, (int)m->rando.mode, (unsigned long)m->rando.seed,
                    m->rando.gift_boxes, m->rando.shops, m->rando.enemy_drops, m->ngplus);
        }
    if (fclose(f) != 0) return -1;
    remove(SLOTS_FILE);
    return rename(tmp, SLOTS_FILE);
}

int saves_get(int page, int slot, eb_slot_meta *m)
{
    memset(m, 0, sizeof *m);
    if (page < 1 || page > EB_SAVE_PAGES || slot < 1 || slot > 3 || !has[page][slot]) return 0;
    *m = meta[page][slot];
    return 1;
}

int saves_set(int page, int slot, const eb_slot_meta *m)
{
    if (page < 1 || page > EB_SAVE_PAGES || slot < 1 || slot > 3) return -1;
    has[page][slot] = m->rando.mode != EB_RANDO_ORIGINAL || m->ngplus;
    meta[page][slot] = *m;
    return write_all();
}

void saves_label(const eb_slot_meta *m, char *out, size_t cap)
{
    char code[12] = "";
    if (m->rando.mode != EB_RANDO_ORIGINAL) eb_rando_seed_code(m->rando.seed, code);
    if (m->ngplus && m->rando.mode != EB_RANDO_ORIGINAL)
        snprintf(out, cap, "NG+%d, %s %s", m->ngplus, saves_mode_name(m->rando.mode), code);
    else if (m->ngplus) snprintf(out, cap, "New Game+ %d", m->ngplus);
    else if (m->rando.mode != EB_RANDO_ORIGINAL) snprintf(out, cap, "%s %s", saves_mode_name(m->rando.mode), code);
    else snprintf(out, cap, "Original");
}

static int file_exists(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* 0.4.23 kept each randomizer profile in its own save file. Each becomes a
 * save page, and its slots keep that profile's randomizer. */
static int migrate_profiles(void)
{
    int n = prof_load(), moved = 0;
    if (n <= 1) return 0;
    for (int i = 1; i < n; i++) {
        char from[256], to[256];
        prof_save_path(i, from, sizeof from);
        if (!file_exists(from)) continue;
        int page = 0;
        for (int p = 2; p <= EB_SAVE_PAGES && !page; p++) {
            saves_page_path(p, to, sizeof to);
            if (!file_exists(to) && !has[p][1] && !has[p][2] && !has[p][3]) page = p;
        }
        if (!page) break;
        if (rename(from, to) != 0) continue;
        eb_slot_meta m;
        memset(&m, 0, sizeof m);
        m.rando = prof_get(i)->rando;
        for (int s = 1; s <= 3; s++) { has[page][s] = 1; meta[page][s] = m; }
        moved++;
    }
    write_all();
    char old[256];
    snprintf(old, sizeof old, "%s/profiles.ini", EB_DATA_ROOT);
    char bak[256];
    snprintf(bak, sizeof bak, "%s/profiles.ini.old", EB_DATA_ROOT);
    remove(bak);
    rename(old, bak);
    return moved;
}

int saves_init(void)
{
    memset(meta, 0, sizeof meta);
    memset(has, 0, sizeof has);
    memset(saved_at, 0, sizeof saved_at);
    FILE *tf = fopen(TIMES_FILE, "r");
    if (tf) {
        char line[96];
        while (fgets(line, sizeof line, tf)) {
            int p, s;
            long long t;
            if (sscanf(line, "page%d.slot%d=%lld", &p, &s, &t) != 3) continue;
            if (p >= 1 && p <= EB_SAVE_PAGES && s >= 1 && s <= 3 && t > 0) saved_at[p][s] = t;
        }
        fclose(tf);
    }
    FILE *f = fopen(SLOTS_FILE, "r");
    if (f) {
        char line[160];
        while (fgets(line, sizeof line, f)) {
            int p, s, mode, g, sh, d, ng;
            unsigned long seed;
            if (sscanf(line, "page%d.slot%d=%d,%lx,%d,%d,%d,%d", &p, &s, &mode, &seed, &g, &sh, &d, &ng) != 8) continue;
            if (p < 1 || p > EB_SAVE_PAGES || s < 1 || s > 3 || mode < 0 || mode > EB_RANDO_CHAOS) continue;
            eb_slot_meta *m = &meta[p][s];
            m->rando.mode = (eb_rando_mode)mode;
            m->rando.seed = (uint32_t)seed;
            m->rando.gift_boxes = (uint8_t)!!g; m->rando.shops = (uint8_t)!!sh; m->rando.enemy_drops = (uint8_t)!!d;
            m->ngplus = ng < 0 ? 0 : ng;
            has[p][s] = 1;
        }
        fclose(f);
    }
    return migrate_profiles();
}
