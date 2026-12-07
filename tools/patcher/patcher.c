/* ebpatch - prepares a Wii U SD card from the user's own EarthBound ROM.
 *
 * Usage:
 *   ebpatch <rom.sfc> <sd-card-root> [path/to/earthbound-wiiu.wuhb]
 *   ebpatch                (interactive prompts; you can drag files in)
 *
 * What it does:
 *   1. Verifies the ROM is EarthBound (USA) by SHA-1 (strips copier header).
 *   2. Writes it to <sd>/wiiu/apps/earthbound-wiiu/rom/earthbound.sfc
 *   3. Creates .../logs and a default .../config.ini in the same folder
 *   4. Copies the app to <sd>/wiiu/apps/earthbound-wiiu/earthbound-wiiu.wuhb
 *      (given as 3rd argument, found next to ebpatch, or asked for).
 * The repository and release builds never contain game data.
 */
#include "rominfo.h"
#include "version.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir((p), 0777)
#endif

#define WUHB_NAME "earthbound-wiiu.wuhb"
#define EB_APP_DIR "wiiu/apps/earthbound-wiiu"

static int interactive;

static void pause_if_interactive(void)
{
    if (interactive) {
        printf("\nPress Enter to close...");
        fflush(stdout);
        getchar();
    }
}

static int fail(const char *msg, const char *detail)
{
    fprintf(stderr, "\nERROR: %s%s%s\n", msg, detail ? ": " : "", detail ? detail : "");
    pause_if_interactive();
    return 1;
}

/* Remove surrounding quotes and trailing newline/whitespace (drag-and-drop on
 * Windows wraps paths containing spaces in quotes). */
static void clean_path(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = '\0';
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        memmove(s, s + 1, n - 2);
        s[n - 2] = '\0';
    }
    for (char *p = s; *p; p++) if (*p == '\\') *p = '/';
    n = strlen(s);
    while (n > 1 && s[n - 1] == '/' && !(n == 3 && s[1] == ':')) s[--n] = '\0';
}

static int mkdir_p(const char *path)
{
    char buf[1024];
    size_t n = strlen(path);
    if (n >= sizeof(buf)) return -1;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\0') {
            char c = buf[i];
            buf[i] = '\0';
            if (!(i == 2 && buf[1] == ':')) {         /* skip "E:" */
                if (MKDIR(buf) != 0 && errno != EEXIST) return -1;
            }
            buf[i] = c;
        }
    }
    return 0;
}

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0 || sz > 64L * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *data = malloc(sz ? (size_t)sz : 1);
    if (data && fread(data, 1, (size_t)sz, f) != (size_t)sz) { free(data); data = NULL; }
    fclose(f);
    *len = (size_t)sz;
    return data;
}

static int write_file(const char *path, const void *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(data, 1, len, f);
    int rc = (w == len && fclose(f) == 0) ? 0 : -1;
    if (w != len) fclose(f);
    return rc;
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); return 1; }
    return 0;
}


static int has_suffix_ci(const char *s, const char *suf)
{
    size_t a = strlen(s), b = strlen(suf);
    if (a < b) return 0;
    for (size_t i = 0; i < b; i++) {
        char c = s[a - b + i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != suf[i]) return 0;
    }
    return 1;
}

/* Look for a .wuhb in dir, then in its immediate subfolders. */
static int find_wuhb(const char *dir, char *out, size_t cap)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    char sub[1300];
    int found = 0;
    while (!found && (e = readdir(d)) != NULL) {
        if (has_suffix_ci(e->d_name, ".wuhb")) {
            snprintf(out, cap, "%s/%s", dir, e->d_name);
            found = file_exists(out);
        }
    }
    rewinddir(d);
    while (!found && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        snprintf(sub, sizeof sub, "%s/%s", dir, e->d_name);
        DIR *sd = opendir(sub);
        if (!sd) continue;
        struct dirent *f;
        while (!found && (f = readdir(sd)) != NULL) {
            if (has_suffix_ci(f->d_name, ".wuhb")) {
                snprintf(out, cap, "%s/%s", sub, f->d_name);
                found = file_exists(out);
            }
        }
        closedir(sd);
    }
    closedir(d);
    if (!found) out[0] = '\0';
    return found;
}

/* Accept "F", "f", "F:", "F:\", "F:/" and turn them into "F:". Anything
 * longer is treated as a folder path (useful for testing or Linux). */
static void normalize_sd_root(char *s)
{
    size_t n = strlen(s);
    int letter = n >= 1 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z'));
    if (letter && (n == 1 || (n == 2 && s[1] == ':') || (n == 3 && s[1] == ':' && s[2] == '/'))) {
        char c = (s[0] >= 'a' && s[0] <= 'z') ? (char)(s[0] - 'a' + 'A') : s[0];
        s[0] = c; s[1] = ':'; s[2] = '\0';
    }
}

static int dir_exists(const char *path)
{
    char probe[1100];
    snprintf(probe, sizeof probe, "%s/", path);
    DIR *d = opendir(probe);
    if (d) { closedir(d); return 1; }
    return 0;
}

/* Windows: list removable drives so the user can just press Enter. Returns
 * the drive letter of the only removable drive, or 0 if none/several. */
static char list_removable_drives(void)
{
#ifdef _WIN32
    DWORD mask = GetLogicalDrives();
    char only = 0;
    int count = 0;
    for (int i = 2; i < 26; i++) {           /* skip A: and B: */
        if (!(mask & (1u << i))) continue;
        char root[4] = { (char)('A' + i), ':', '\\', '\0' };
        if (GetDriveTypeA(root) != DRIVE_REMOVABLE) continue;
        char label[MAX_PATH + 1] = "";
        char fs[MAX_PATH + 1] = "";
        DWORD serial = 0, maxlen = 0, flags = 0;
        if (!GetVolumeInformationA(root, label, sizeof label, &serial, &maxlen, &flags, fs, sizeof fs))
            continue;                        /* empty card reader slot */
        ULARGE_INTEGER total;
        total.QuadPart = 0;
        GetDiskFreeSpaceExA(root, NULL, &total, NULL);
        if (count == 0) printf("\nRemovable drives found:\n");
        printf("  %c:  %-16s %s, %.1f GB\n", 'A' + i, label[0] ? label : "(no label)", fs,
               (double)total.QuadPart / (1024.0 * 1024.0 * 1024.0));
        only = (char)('A' + i);
        count++;
    }
    if (count == 0) printf("\nNo removable drives found. Is the SD card inserted?\n");
    return count == 1 ? only : 0;
#else
    return 0;
#endif
}

static void prompt(const char *question, char *out, size_t cap)
{
    printf("%s", question);
    fflush(stdout);
    if (!fgets(out, (int)cap, stdin)) out[0] = '\0';
    clean_path(out);
}

int main(int argc, char **argv)
{
    char rom_path[1024] = "", sd_root[1024] = "", wuhb_path[1024] = "";
    char path[1200];

    printf("EarthBound Wii U - SD card patcher v%s\n", EB_VERSION_STRING);
    printf("You must supply your own legally obtained EarthBound (USA) ROM.\n\n");

    if (argc >= 2) { snprintf(rom_path, sizeof rom_path, "%s", argv[1]); clean_path(rom_path); }
    if (argc >= 3) { snprintf(sd_root, sizeof sd_root, "%s", argv[2]); clean_path(sd_root); }
    if (argc >= 4) { snprintf(wuhb_path, sizeof wuhb_path, "%s", argv[3]); clean_path(wuhb_path); }
    if (argc < 3) interactive = 1;

    if (!rom_path[0]) prompt("ROM file (drag it here, then press Enter): ", rom_path, sizeof rom_path);
    if (!rom_path[0]) return fail("no ROM given", NULL);

    size_t len = 0;
    uint8_t *data = read_file(rom_path, &len);
    if (!data) return fail("could not read ROM", rom_path);

    eb_rom_info info;
    int ok = eb_rom_identify(data, len, &info);
    printf("ROM:    %s\n", rom_path);
    printf("Title:  %s\n", info.title[0] ? info.title : "(none)");
    printf("Size:   %zu bytes%s\n", info.size, info.had_header ? " (512-byte copier header removed)" : "");
    printf("SHA-1:  %s\n", info.sha1);
    printf("Result: %s\n", eb_rom_kind_name(info.kind));
    if (!ok) {
        free(data);
        return fail("unsupported ROM. Expected SHA-1", EB_US_SHA1);
    }

    while (!sd_root[0]) {
        char suggested = list_removable_drives();
        if (suggested)
            printf("\nSD card drive letter [press Enter for %c]: ", suggested);
        else
            printf("\nSD card drive letter (e.g. F): ");
        fflush(stdout);
        if (!fgets(sd_root, sizeof sd_root, stdin)) { free(data); return fail("no SD card given", NULL); }
        clean_path(sd_root);
        if (!sd_root[0] && suggested) { sd_root[0] = suggested; sd_root[1] = '\0'; }
        normalize_sd_root(sd_root);
        if (sd_root[0] && !dir_exists(sd_root)) {
            printf("Can't open %s - check the letter and that the card is inserted.\n", sd_root);
            sd_root[0] = '\0';
        }
    }
    normalize_sd_root(sd_root);
    if (!dir_exists(sd_root)) { free(data); return fail("SD card not found", sd_root); }
    printf("Using SD card %s\n", sd_root);

    /* Everything lives in one folder: <sd>/wiiu/apps/earthbound-wiiu/ */
    char app_dir[1100];
    snprintf(app_dir, sizeof app_dir, "%s/" EB_APP_DIR, sd_root);

    snprintf(path, sizeof path, "%s/rom", app_dir);
    if (mkdir_p(path) != 0) { free(data); return fail("could not create folder", path); }
    snprintf(path, sizeof path, "%s/logs", app_dir);
    if (mkdir_p(path) != 0) { free(data); return fail("could not create folder", path); }

    snprintf(path, sizeof path, "%s/rom/earthbound.sfc", app_dir);
    if (write_file(path, data + info.offset, info.size) != 0) { free(data); return fail("could not write", path); }
    printf("\nWrote  %s\n", path);
    free(data);

    snprintf(path, sizeof path, "%s/config.ini", app_dir);
    if (!file_exists(path)) {
        static const char cfg[] =
            "; EarthBound Wii U settings. Most options will move into the in-game menu.\n"
            "[debug]\n"
            "log_file = 1\n"
            "log_udp = 1\n"
            "log_input = 1\n";
        if (write_file(path, cfg, sizeof cfg - 1) != 0) return fail("could not write", path);
        printf("Wrote  %s\n", path);
    }

    /* WUHB: explicit argument, otherwise search next to this program, the
     * current folder, and one level of subfolders (unzipped CI artifacts). */
    if (!wuhb_path[0]) {
        char exe_dir[900] = ".";
        if (argv[0]) {
            snprintf(exe_dir, sizeof exe_dir, "%s", argv[0]);
            clean_path(exe_dir);
            char *slash = strrchr(exe_dir, '/');
            if (slash) *slash = '\0'; else snprintf(exe_dir, sizeof exe_dir, ".");
        }
        if (!find_wuhb(exe_dir, wuhb_path, sizeof wuhb_path))
            find_wuhb(".", wuhb_path, sizeof wuhb_path);
    }
    if (!wuhb_path[0]) {
        prompt("\nWUHB file (drag earthbound-wiiu.wuhb here, or just press Enter to skip): ",
               wuhb_path, sizeof wuhb_path);
    }
    if (wuhb_path[0]) {
        size_t wlen = 0;
        uint8_t *w = read_file(wuhb_path, &wlen);
        if (!w) return fail("could not read WUHB", wuhb_path);
        if (wlen < 4 || memcmp(w, "WUHB", 4) != 0)
            printf("Note: %s does not look like a WUHB file; copying anyway.\n", wuhb_path);
        snprintf(path, sizeof path, "%s/" WUHB_NAME, app_dir);
        int rc = write_file(path, w, wlen);
        free(w);
        if (rc != 0) return fail("could not write", path);
        printf("Wrote  %s  (from %s)\n", path, wuhb_path);
    } else {
        printf("Skipped the app. Copy %s into %s yourself.\n", WUHB_NAME, app_dir);
    }

    /* Warn about leftovers that cause duplicate or stale Wii U Menu entries. */
    static const char *stale[] = {
        EB_APP_DIR "/earthbound-wiiu.rpx",
        "wiiu/apps/earthbound-wiiu.wuhb",
        "wiiu/apps/earthbound-wiiu.rpx",
        "wiiu/apps/earthbound/earthbound-wiiu.wuhb",
        "wiiu/apps/earthbound/earthbound-wiiu.rpx",
        "wiiu/earthbound/rom/earthbound.sfc",
    };
    int warned = 0;
    for (size_t i = 0; i < sizeof stale / sizeof stale[0]; i++) {
        snprintf(path, sizeof path, "%s/%s", sd_root, stale[i]);
        if (file_exists(path)) {
            if (!warned) printf("\nOld files from earlier tests (safe to delete, may show twice on the Wii U Menu):\n");
            printf("  %s\n", path);
            warned = 1;
        }
    }

    printf("\nDone. Put the SD card in your Wii U and launch EarthBound from the Wii U Menu.\n");
    pause_if_interactive();
    return 0;
}
