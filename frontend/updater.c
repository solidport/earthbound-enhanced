/* In-game updater (see updater.h).
 *
 * 1. Fetch EagleBound-Online-<Platform>.json from the latest GitHub release
 *    (the project's new name); not there, EarthBound-Enhanced-<Platform>.json
 *    from the old one (GitHub sends the old address on to the new).
 * 2. Compare versions; check the new engine fits this game code (interface
 *    hash) and this launcher (min_launcher).
 * 3. Download the platform ZIP, check its SHA-1, take the engine out of it,
 *    check that too, and swap it in:
 *      engine.elf -> engine.old, engine.new -> engine.elf
 *    The launcher falls back to engine.old if the new one ever fails to load.
 * Transfers run on the platform's network thread (common/net.c; on Wii U
 * inside the launcher); the engine only starts them and polls once a frame.
 */
#include "updater.h"
#include "platform.h"
#include "selfupdate.h"
#include "sha1.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void eb_log(const char *fmt, ...);

#define REPO_URL     "https://github.com/solidport/eaglebound-online/releases/latest/download/"
#define OLD_REPO_URL "https://github.com/solidport/earthbound-enhanced/releases/latest/download/"
#ifdef __WIIU__
#define PLATFORM "WiiU"
#else
#define PLATFORM "Windows-x64"
#endif
#define MANIFEST_URL     REPO_URL "EagleBound-Online-" PLATFORM ".json"
#define OLD_MANIFEST_URL OLD_REPO_URL "EarthBound-Enhanced-" PLATFORM ".json"
#define MODULE_DIR   EB_DATA_ROOT "/modules"
#define CA_FILE      EB_DATA_ROOT "/cacert.pem"

#define MAYBE_UNUSED __attribute__((unused))   /* builds without network support */

static upd_status_t st;
MAYBE_UNUSED static int check_old;     /* checking under the old name (the new one wasn't there) */
MAYBE_UNUSED static char cur_version[32];
MAYBE_UNUSED static uint32_t cur_abi;
MAYBE_UNUSED static int cur_launcher;

/* what the manifest says */
MAYBE_UNUSED static char zip_url[300], zip_sha1[48], engine_path[160], engine_sha1[48], new_abi[16];
MAYBE_UNUSED static long zip_size;
MAYBE_UNUSED static int min_launcher, latest_launcher;

int upd_launcher_version(void) { return cur_launcher; }
int upd_latest_launcher(void) { return latest_launcher; }
int upd_newer_launcher(void) { return latest_launcher > cur_launcher && cur_launcher > 0; }

static void set_state(int s, const char *msg)
{
    if (msg) snprintf(st.message, sizeof st.message, "%s", msg);
    st.state = s;
}

const upd_status_t *upd_status(void) { return &st; }

static int version_cmp(const char *a, const char *b);
const char *upd_status_text(void)
{
    static char t[96];
    switch (st.state) {
    case UPD_IDLE:          return "Not checked yet";
    case UPD_UNAVAILABLE:   return "Not available in this build";
    case UPD_CHECKING:      return "Checking...";
    case UPD_UP_TO_DATE:    return "Up to date";
    case UPD_AVAILABLE:
        if (version_cmp(st.latest, cur_version) <= 0) snprintf(t, sizeof t, "A new launcher is available");
        else snprintf(t, sizeof t, "Version %s is available", st.latest);
        return t;
    case UPD_NEEDS_REBUILD: snprintf(t, sizeof t, "%s needs a rebuild on your PC", st.latest); return t;
    case UPD_NEEDS_LAUNCHER:snprintf(t, sizeof t, "%s needs the PC patcher", st.latest); return t;
    case UPD_DOWNLOADING:   snprintf(t, sizeof t, "Downloading... %d%%", st.progress); return t;
    case UPD_INSTALLED:     return "Installed: restart to finish";
    default:                return st.message[0] ? st.message : "Update failed";
    }
}

/* ------------------------------------------------------------ helpers */
static int version_cmp(const char *a, const char *b)
{
    int x[3] = {0}, y[3] = {0};
    sscanf(a, "%d.%d.%d", &x[0], &x[1], &x[2]);
    sscanf(b, "%d.%d.%d", &y[0], &y[1], &y[2]);
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

/* value of "key" in a small, flat-enough JSON text (string or number) */
MAYBE_UNUSED static int json_get(const char *j, const char *key, char *out, size_t cap)
{
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(j, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') return 0;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    size_t n = 0;
    if (*p == '"') {
        for (p++; *p && *p != '"' && n + 1 < cap; p++) {
            if (*p == '\\' && p[1]) p++;
            out[n++] = *p;
        }
    } else {
        while (*p && *p != ',' && *p != '}' && *p != '\n' && n + 1 < cap) out[n++] = *p++;
        while (n && (out[n - 1] == ' ' || out[n - 1] == '\r')) n--;
    }
    out[n] = 0;
    return 1;
}

MAYBE_UNUSED static int sha1_file(const char *path, char hex[41])
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    eb_sha1_ctx c;
    eb_sha1_init(&c);
    static uint8_t buf[32768];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) eb_sha1_update(&c, buf, n);
    fclose(f);
    uint8_t d[20];
    eb_sha1_final(&c, d);
    for (int i = 0; i < 20; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    return 0;
}

/* Copy one file out of a ZIP whose entries are stored (not compressed), as
 * the release ZIPs are. */
int zip_extract_file(const char *zip, const char *name, const char *dest);
MAYBE_UNUSED static int zip_extract(const char *zip, const char *name, const char *dest) { return zip_extract_file(zip, name, dest); }
int zip_extract_file(const char *zip, const char *name, const char *dest)
{
    FILE *z = fopen(zip, "rb");
    if (!z) return -1;
    uint8_t h[30];
    int rc = -1;
    while (fread(h, 1, 30, z) == 30) {
        uint32_t sig = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24;
        if (sig != 0x04034b50u) break;                       /* past the last entry */
        int flags = h[6] | h[7] << 8, method = h[8] | h[9] << 8;
        uint32_t csize = h[18] | h[19] << 8 | h[20] << 16 | (uint32_t)h[21] << 24;
        int nlen = h[26] | h[27] << 8, xlen = h[28] | h[29] << 8;
        char nm[256] = {0};
        if (nlen >= (int)sizeof nm || fread(nm, 1, (size_t)nlen, z) != (size_t)nlen) break;
        fseek(z, xlen, SEEK_CUR);
        if (strcmp(nm, name) == 0) {
            if (method != 0 || (flags & 8)) break;          /* only stored entries */
            FILE *o = fopen(dest, "wb");
            if (!o) break;
            static uint8_t buf[32768];
            uint32_t left = csize;
            while (left) {
                size_t k = left > sizeof buf ? sizeof buf : left;
                if (fread(buf, 1, k, z) != k || fwrite(buf, 1, k, o) != k) break;
                left -= (uint32_t)k;
            }
            rc = (fclose(o) == 0 && left == 0) ? 0 : -1;
            break;
        }
        fseek(z, (long)csize, SEEK_CUR);
    }
    fclose(z);
    return rc;
}

/* ------------------------------------------------------------ network */
#ifdef EB_HAVE_NET
#include "net.h"

#define UA "EarthBound-Enhanced/" EB_VERSION_STRING
#define ZIP_FILE MODULE_DIR "/update.zip"

static int install_pending;   /* download finished: install on the next tick */

static void finish_check(const char *json)
{
    char v[32] = "", ml[16] = "0", zs[24] = "0";
    if (!json_get(json, "version", v, sizeof v) || !json_get(json, "url", zip_url, sizeof zip_url) ||
        !json_get(json, "sha1", zip_sha1, sizeof zip_sha1) || !json_get(json, "engine_path", engine_path, sizeof engine_path) ||
        !json_get(json, "engine_sha1", engine_sha1, sizeof engine_sha1) || !json_get(json, "abi", new_abi, sizeof new_abi)) {
        set_state(UPD_ERROR, "Update information not understood");
        return;
    }
    json_get(json, "min_launcher", ml, sizeof ml);
    json_get(json, "size", zs, sizeof zs);
    {
        char lv[16] = "0";
        json_get(json, "launcher_version", lv, sizeof lv);
        latest_launcher = atoi(lv);
    }
    min_launcher = atoi(ml);
    zip_size = atol(zs);
    snprintf(st.latest, sizeof st.latest, "%s", v);
    unsigned long abi = strtoul(new_abi, NULL, 16);
    eb_log("updater: latest %s (interface %s, launcher %d+); this is %s", v, new_abi, min_launcher, cur_version);
    if (version_cmp(v, cur_version) <= 0 && !(upd_newer_launcher() && lu_available())) set_state(UPD_UP_TO_DATE, NULL);
    else if (cur_abi && abi != cur_abi) set_state(UPD_NEEDS_REBUILD, NULL);   /* 0: game code is built here */
    else if (min_launcher > cur_launcher) set_state(UPD_NEEDS_LAUNCHER, NULL);
    else set_state(UPD_AVAILABLE, NULL);
}

static void finish_install(void)
{
    char h[41];
    if (sha1_file(ZIP_FILE, h) != 0 || strcmp(h, zip_sha1) != 0) {
        eb_log("updater: download damaged (sha1 %s, expected %s)", h, zip_sha1);
        set_state(UPD_ERROR, "Download damaged: try again");
        remove(ZIP_FILE);
        return;
    }
    const char *neu = MODULE_DIR "/engine.new";
    if (zip_extract(ZIP_FILE, engine_path, neu) != 0 || sha1_file(neu, h) != 0 || strcmp(h, engine_sha1) != 0) {
        eb_log("updater: engine missing or damaged in the download");
        set_state(UPD_ERROR, "Update package damaged");
        remove(neu);
        remove(ZIP_FILE);
        return;
    }
    /* newer certificates travel with each release */
    char ca_in_zip[200];
    snprintf(ca_in_zip, sizeof ca_in_zip, "%s", engine_path);
    char *slash = strstr(ca_in_zip, "/modules/");
    if (slash) {
        strcpy(slash, "/cacert.pem");
        if (zip_extract(ZIP_FILE, ca_in_zip, CA_FILE ".new") == 0) { remove(CA_FILE); rename(CA_FILE ".new", CA_FILE); }
    }
    /* a newer launcher comes along: kept in update/, put in place when the game closes */
    if (upd_newer_launcher() && lu_available()) {
        char wuhb_in_zip[200];
        snprintf(wuhb_in_zip, sizeof wuhb_in_zip, "%s", engine_path);
        char *mod = strstr(wuhb_in_zip, "/modules/");
        if (mod) { strcpy(mod, "/earthbound-enhanced.wuhb"); lu_stage_from_zip(ZIP_FILE, wuhb_in_zip); }
    }
    remove(ZIP_FILE);
    /* swap: the running engine is already in memory, so its file is free */
    remove(MODULE_DIR "/engine.old");
    if (rename(MODULE_DIR "/engine.elf", MODULE_DIR "/engine.old") != 0 ||
        rename(neu, MODULE_DIR "/engine.elf") != 0) {
        rename(MODULE_DIR "/engine.old", MODULE_DIR "/engine.elf");
        set_state(UPD_ERROR, "Couldn't install: SD card busy?");
        return;
    }
    eb_log("updater: installed engine %s (restart to use it)", st.latest);
    set_state(UPD_INSTALLED, NULL);
}

void upd_tick(void)
{
    if (install_pending) { install_pending = 0; finish_install(); return; }
    if (st.state != UPD_CHECKING && st.state != UPD_DOWNLOADING) return;
    eb_net_info_t n;
    eb_net_poll(&n);
    if (st.state == UPD_DOWNLOADING) st.progress = n.progress;
    if (n.state == EB_NET_BUSY) return;
    if (n.state == EB_NET_FAILED && st.state == UPD_CHECKING && !check_old) {   /* not under the new name yet: the old one */
        eb_log("updater: %s not there (HTTP %ld): checking %s", MANIFEST_URL, n.http_code, OLD_MANIFEST_URL);
        check_old = 1;
        if (eb_net_begin(OLD_MANIFEST_URL, NULL, CA_FILE, UA) != 0) set_state(UPD_ERROR, "Couldn't start the check");
        return;
    }
    if (n.state == EB_NET_FAILED) {
        char e[96];
        eb_log("updater: %s failed: %s (HTTP %ld)", st.state == UPD_CHECKING ? "check" : "download", n.error, n.http_code);
        snprintf(e, sizeof e, "%s", st.state == UPD_CHECKING ? "Can't reach GitHub: check the connection" : "Download failed");
        if (st.state == UPD_DOWNLOADING) remove(ZIP_FILE);
        set_state(UPD_ERROR, e);
        return;
    }
    if (n.state != EB_NET_DONE) return;
    if (st.state == UPD_CHECKING) finish_check(n.data);
    else { set_state(UPD_DOWNLOADING, "Installing..."); st.progress = 100; install_pending = 1; }
}

void upd_check(void)
{
    if (st.state == UPD_CHECKING || st.state == UPD_DOWNLOADING || st.state == UPD_INSTALLED) return;
    eb_log("updater: checking %s", MANIFEST_URL);
    set_state(UPD_CHECKING, "");
    check_old = 0;
    if (eb_net_begin(MANIFEST_URL, NULL, CA_FILE, UA) != 0) set_state(UPD_ERROR, "Couldn't start the check");
}

void upd_install(void)
{
    if (st.state != UPD_AVAILABLE) return;
    eb_log("updater: downloading %s", zip_url);
    set_state(UPD_DOWNLOADING, "");
    st.progress = 0;
    if (eb_net_begin(zip_url, ZIP_FILE, CA_FILE, UA) != 0) set_state(UPD_ERROR, "Couldn't start the download");
}

void upd_init(const char *current_version, uint32_t game_abi, int launcher_version)
{
    snprintf(cur_version, sizeof cur_version, "%s", current_version);
    cur_abi = game_abi;
    cur_launcher = launcher_version;
    set_state(UPD_IDLE, "");
}

#else  /* no network support in this build */
void upd_init(const char *v, uint32_t a, int l) { (void)v; (void)a; (void)l; set_state(UPD_UNAVAILABLE, ""); }
void upd_check(void) {}
void upd_install(void) {}
void upd_tick(void) {}
#endif
