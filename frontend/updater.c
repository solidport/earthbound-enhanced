/* In-game updater (see updater.h).
 *
 * 1. Fetch EarthBound-Enhanced-<Platform>.json from the latest GitHub release.
 * 2. Compare versions; check the new engine fits this game code (interface
 *    hash) and this launcher (min_launcher).
 * 3. Download the platform ZIP, check its SHA-1, take the engine out of it,
 *    check that too, and swap it in:
 *      engine.elf -> engine.old, engine.new -> engine.elf
 *    The launcher falls back to engine.old if the new one ever fails to load.
 * Network work runs on a background thread so the game and menu keep going.
 */
#include "updater.h"
#include "platform.h"
#include "sha1.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void eb_log(const char *fmt, ...);

#define REPO_URL "https://github.com/solidport/earthbound-enhanced/releases/latest/download/"
#ifdef __WIIU__
#define PLATFORM "WiiU"
#else
#define PLATFORM "Windows-x64"
#endif
#define MANIFEST_URL REPO_URL "EarthBound-Enhanced-" PLATFORM ".json"
#define MODULE_DIR   EB_DATA_ROOT "/modules"
#define CA_FILE      EB_DATA_ROOT "/cacert.pem"

#define MAYBE_UNUSED __attribute__((unused))   /* builds without network support */

static upd_status_t st;
MAYBE_UNUSED static char cur_version[32];
MAYBE_UNUSED static uint32_t cur_abi;
MAYBE_UNUSED static int cur_launcher;

/* what the manifest says */
MAYBE_UNUSED static char zip_url[300], zip_sha1[48], engine_path[160], engine_sha1[48], new_abi[16];
MAYBE_UNUSED static long zip_size;
MAYBE_UNUSED static int min_launcher;

static void set_state(int s, const char *msg)
{
    if (msg) snprintf(st.message, sizeof st.message, "%s", msg);
    st.state = s;
}

const upd_status_t *upd_status(void) { return &st; }

const char *upd_status_text(void)
{
    static char t[96];
    switch (st.state) {
    case UPD_IDLE:          return "Not checked yet";
    case UPD_UNAVAILABLE:   return "Not available in this build";
    case UPD_CHECKING:      return "Checking...";
    case UPD_UP_TO_DATE:    return "Up to date";
    case UPD_AVAILABLE:     snprintf(t, sizeof t, "Version %s is available", st.latest); return t;
    case UPD_NEEDS_REBUILD: snprintf(t, sizeof t, "%s needs a rebuild on your PC", st.latest); return t;
    case UPD_NEEDS_LAUNCHER:snprintf(t, sizeof t, "%s needs the PC patcher", st.latest); return t;
    case UPD_DOWNLOADING:   snprintf(t, sizeof t, "Downloading... %d%%", st.progress); return t;
    case UPD_INSTALLED:     return "Installed: restart the game to finish";
    default:                return st.message[0] ? st.message : "Update failed";
    }
}

/* ------------------------------------------------------------ helpers */
MAYBE_UNUSED static int version_cmp(const char *a, const char *b)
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
MAYBE_UNUSED static int zip_extract(const char *zip, const char *name, const char *dest)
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
#ifdef EB_HAVE_CURL
#include <curl/curl.h>
#include <SDL.h>

static size_t to_file(void *p, size_t s, size_t n, void *f) { return fwrite(p, s, n, (FILE *)f) * s; }

typedef struct { char *buf; size_t len, cap; } membuf_t;
static size_t to_mem(void *p, size_t s, size_t n, void *u)
{
    membuf_t *m = (membuf_t *)u;
    size_t k = s * n;
    if (m->len + k + 1 > m->cap) return 0;
    memcpy(m->buf + m->len, p, k);
    m->len += k;
    m->buf[m->len] = 0;
    return k;
}

static int on_progress(void *u, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un)
{
    (void)u; (void)ut; (void)un;
    if (total > 0) st.progress = (int)(now * 100 / total);
    return 0;
}

static CURL *easy(const char *url)
{
    CURL *c = curl_easy_init();
    if (!c) return NULL;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "EarthBound-Enhanced/" EB_VERSION_STRING);
    curl_easy_setopt(c, CURLOPT_CAINFO, CA_FILE);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    return c;
}

static int check_thread(void *arg)
{
    (void)arg;
    static char json[16384];
    membuf_t m = { json, 0, sizeof json };
    json[0] = 0;
    CURL *c = easy(MANIFEST_URL);
    if (!c) { set_state(UPD_ERROR, "Network not ready"); return 0; }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, to_mem);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    CURLcode r = curl_easy_perform(c);
    curl_easy_cleanup(c);
    if (r != CURLE_OK) {
        char e[96];
        snprintf(e, sizeof e, "Can't reach GitHub (%s)", curl_easy_strerror(r));
        eb_log("updater: check failed: %s", curl_easy_strerror(r));
        set_state(UPD_ERROR, e);
        return 0;
    }
    char v[32] = "", ml[16] = "0", zs[24] = "0";
    if (!json_get(json, "version", v, sizeof v) || !json_get(json, "url", zip_url, sizeof zip_url) ||
        !json_get(json, "sha1", zip_sha1, sizeof zip_sha1) || !json_get(json, "engine_path", engine_path, sizeof engine_path) ||
        !json_get(json, "engine_sha1", engine_sha1, sizeof engine_sha1) || !json_get(json, "abi", new_abi, sizeof new_abi)) {
        set_state(UPD_ERROR, "Update information not understood");
        return 0;
    }
    json_get(json, "min_launcher", ml, sizeof ml);
    json_get(json, "size", zs, sizeof zs);
    min_launcher = atoi(ml);
    zip_size = atol(zs);
    snprintf(st.latest, sizeof st.latest, "%s", v);
    unsigned long abi = strtoul(new_abi, NULL, 16);
    eb_log("updater: latest %s (interface %s, launcher %d+); this is %s", v, new_abi, min_launcher, cur_version);
    if (version_cmp(v, cur_version) <= 0) set_state(UPD_UP_TO_DATE, NULL);
    else if (abi != cur_abi) set_state(UPD_NEEDS_REBUILD, NULL);
    else if (min_launcher > cur_launcher) set_state(UPD_NEEDS_LAUNCHER, NULL);
    else set_state(UPD_AVAILABLE, NULL);
    return 0;
}

static int install_thread(void *arg)
{
    (void)arg;
    const char *zip = MODULE_DIR "/update.zip";
    FILE *f = fopen(zip, "wb");
    if (!f) { set_state(UPD_ERROR, "Can't write to the SD card"); return 0; }
    st.progress = 0;
    CURL *c = easy(zip_url);
    CURLcode r = CURLE_FAILED_INIT;
    if (c) {
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, to_file);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 600L);
        r = curl_easy_perform(c);
        curl_easy_cleanup(c);
    }
    fclose(f);
    if (r != CURLE_OK) {
        eb_log("updater: download failed: %s", curl_easy_strerror(r));
        set_state(UPD_ERROR, "Download failed");
        remove(zip);
        return 0;
    }
    char h[41];
    if (sha1_file(zip, h) != 0 || strcmp(h, zip_sha1) != 0) {
        eb_log("updater: download damaged (sha1 %s, expected %s)", h, zip_sha1);
        set_state(UPD_ERROR, "Download damaged: try again");
        remove(zip);
        return 0;
    }
    const char *neu = MODULE_DIR "/engine.new";
    if (zip_extract(zip, engine_path, neu) != 0 || sha1_file(neu, h) != 0 || strcmp(h, engine_sha1) != 0) {
        eb_log("updater: engine missing or damaged in the download");
        set_state(UPD_ERROR, "Update package damaged");
        remove(neu);
        remove(zip);
        return 0;
    }
    /* newer certificates travel with each release */
    char ca_in_zip[200];
    snprintf(ca_in_zip, sizeof ca_in_zip, "%s", engine_path);
    char *slash = strstr(ca_in_zip, "/modules/");
    if (slash) {
        strcpy(slash, "/cacert.pem");
        if (zip_extract(zip, ca_in_zip, CA_FILE ".new") == 0) { remove(CA_FILE); rename(CA_FILE ".new", CA_FILE); }
    }
    remove(zip);
    /* swap: the running engine is already in memory, so its file is free */
    remove(MODULE_DIR "/engine.old");
    if (rename(MODULE_DIR "/engine.elf", MODULE_DIR "/engine.old") != 0 ||
        rename(neu, MODULE_DIR "/engine.elf") != 0) {
        rename(MODULE_DIR "/engine.old", MODULE_DIR "/engine.elf");
        set_state(UPD_ERROR, "Couldn't install: SD card busy?");
        return 0;
    }
    eb_log("updater: installed engine %s (restart to use it)", st.latest);
    set_state(UPD_INSTALLED, NULL);
    return 0;
}

void upd_check(void)
{
    if (st.state == UPD_CHECKING || st.state == UPD_DOWNLOADING || st.state == UPD_INSTALLED) return;
    set_state(UPD_CHECKING, "");
    SDL_Thread *t = SDL_CreateThread(check_thread, "eb-update-check", NULL);
    if (t) SDL_DetachThread(t); else set_state(UPD_ERROR, "Couldn't start the check");
}

void upd_install(void)
{
    if (st.state != UPD_AVAILABLE) return;
    set_state(UPD_DOWNLOADING, "");
    SDL_Thread *t = SDL_CreateThread(install_thread, "eb-update-install", NULL);
    if (t) SDL_DetachThread(t); else set_state(UPD_ERROR, "Couldn't start the download");
}

void upd_init(const char *current_version, uint32_t game_abi, int launcher_version)
{
    snprintf(cur_version, sizeof cur_version, "%s", current_version);
    cur_abi = game_abi;
    cur_launcher = launcher_version;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    set_state(UPD_IDLE, "");
}

#else  /* no network support in this build */
void upd_init(const char *v, uint32_t a, int l) { (void)v; (void)a; (void)l; set_state(UPD_UNAVAILABLE, ""); }
void upd_check(void) {}
void upd_install(void) {}
#endif
