/* ebpatch - prepares a Wii U SD card from the user's own EarthBound ROM.
 *
 * Usage:
 *   ebpatch <rom.sfc> <sd-card-root> [path/to/earthbound-wiiu.wuhb]
 *   ebpatch                (interactive prompts; you can drag files in)
 *
 * What it does:
 *   1. Verifies the ROM is EarthBound (USA) by SHA-1 (strips copier header).
 *   2. Writes it to <sd>/wiiu/earthbound/rom/earthbound.sfc
 *   3. Creates <sd>/wiiu/earthbound/logs and a default config.ini
 *   4. Copies the WUHB to <sd>/wiiu/apps/ if one is given or sits next to ebpatch.
 * The repository and release builds never contain game data.
 */
#include "rominfo.h"
#include "version.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir((p), 0777)
#endif

#define WUHB_NAME "earthbound-wiiu.wuhb"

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

    if (!sd_root[0]) prompt("\nSD card root (e.g. F:\\): ", sd_root, sizeof sd_root);
    if (!sd_root[0]) { free(data); return fail("no SD card path given", NULL); }

    snprintf(path, sizeof path, "%s/wiiu/earthbound/rom", sd_root);
    if (mkdir_p(path) != 0) { free(data); return fail("could not create folder", path); }
    snprintf(path, sizeof path, "%s/wiiu/earthbound/logs", sd_root);
    if (mkdir_p(path) != 0) { free(data); return fail("could not create folder", path); }

    snprintf(path, sizeof path, "%s/wiiu/earthbound/rom/earthbound.sfc", sd_root);
    if (write_file(path, data + info.offset, info.size) != 0) { free(data); return fail("could not write", path); }
    printf("\nWrote  %s\n", path);
    free(data);

    snprintf(path, sizeof path, "%s/wiiu/earthbound/config.ini", sd_root);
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

    /* WUHB: explicit argument, otherwise look next to this program. */
    if (!wuhb_path[0] && argv[0]) {
        char dir[900];
        snprintf(dir, sizeof dir, "%s", argv[0]);
        clean_path(dir);
        char *slash = strrchr(dir, '/');
        if (slash) { *slash = '\0'; snprintf(wuhb_path, sizeof wuhb_path, "%s/%s", dir, WUHB_NAME); }
        else snprintf(wuhb_path, sizeof wuhb_path, "%s", WUHB_NAME);
        if (!file_exists(wuhb_path)) wuhb_path[0] = '\0';
    }
    if (wuhb_path[0]) {
        size_t wlen = 0;
        uint8_t *w = read_file(wuhb_path, &wlen);
        if (!w) return fail("could not read WUHB", wuhb_path);
        snprintf(path, sizeof path, "%s/wiiu/apps", sd_root);
        mkdir_p(path);
        snprintf(path, sizeof path, "%s/wiiu/apps/%s", sd_root, WUHB_NAME);
        int rc = write_file(path, w, wlen);
        free(w);
        if (rc != 0) return fail("could not write", path);
        printf("Wrote  %s\n", path);
    } else {
        printf("(No %s found next to ebpatch; copy it to SD:/wiiu/apps/ yourself.)\n", WUHB_NAME);
    }

    printf("\nDone. Put the SD card in your Wii U and launch EarthBound from the Wii U Menu.\n");
    pause_if_interactive();
    return 0;
}
