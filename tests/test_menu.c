/* Every option's explanation fits its frame in the Enhanced Options menu,
 * the Wii U's own options included (EB_MENU_ALL). The menu's font comes
 * from the ROM: without one (CI) the test is skipped.
 *   test_menu [rom] */
#include "enhanced.h"
#include "updater.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* what the menu asks of the updater: nothing happens here */
static upd_status_t st;
const upd_status_t *upd_status(void) { return &st; }
const char *upd_status_text(void) { return ""; }
void upd_check(void) {}
void upd_install(void) {}
int upd_latest_launcher(void) { return 0; }
int upd_launcher_version(void) { return 0; }
int upd_newer_launcher(void) { return 0; }
int lu_available(void) { return 0; }

static void report(const char *page, const char *label, const char *text)
{
    printf("does not fit: %s / %s: \"%s\"\n", page, label, text);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : getenv("EB_ROM");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) { printf("menu test: no ROM, skipped\n"); return 0; }
    static uint8_t rom[0x400000];
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (!eb_menu_init(rom, n)) { printf("menu test: not a ROM the menu can use\n"); return 1; }
    int bad = eb_menu_check_help(report);
    printf("menu test: %s\n", bad ? "some explanations do not fit" : "every explanation fits");
    return bad ? 1 : 0;
}
