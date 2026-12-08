/* Log: kept in memory from the start, written to logs/latest.log when
 * saving is on, plus UDP (port 4405) and the Cafe OS log on Wii U, stdout on
 * PC. See platform.h for the retention rules. */
#include "platform.h"
#include "version.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef __WIIU__
#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_cafe.h>
#include <whb/log_udp.h>
static OSTime start_ticks;
#else
static clock_t start_clock;
#endif

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir((p), 0777)
#endif

#define LATEST EB_LOG_DIR "/latest.log"
#define CLEAN_END "shutting down"

static FILE *log_file;
static size_t file_bytes;
static int file_full;
static char mem[EB_LOG_MEMORY];
static size_t mem_len;
static char unclean_path[256];

/* queued file lines (async mode) */
static void (*a_lock)(int), (*a_unlock)(int);
static char pend[64 * 1024], pend_out[64 * 1024];
static size_t pend_len;
static int pend_dropped;
#define LOCK(w)   do { if (a_lock) a_lock(w); } while (0)
#define UNLOCK(w) do { if (a_unlock) a_unlock(w); } while (0)

void eb_log_set_async(void (*lock)(int), void (*unlock)(int))
{
    a_lock = lock;
    a_unlock = unlock;
}

static void remember(const char *line)
{
    size_t n = strlen(line) + 1;
    if (n >= sizeof mem / 2) return;
    if (mem_len + n > sizeof mem) {                 /* drop the oldest half */
        size_t cut = mem_len / 2;
        while (cut < mem_len && mem[cut - 1] != '\n') cut++;
        memmove(mem, mem + cut, mem_len - cut);
        mem_len -= cut;
    }
    memcpy(mem + mem_len, line, n - 1);
    mem[mem_len + n - 1] = '\n';
    mem_len += n;
}

const char *eb_log_memory(size_t *len)
{
    *len = mem_len;
    return mem;
}

static int batch;                       /* in eb_log_write_pending: flush once at the end */
static void write_line(const char *line);
static void to_file(const char *line)
{
    if (a_lock) {                       /* queue it for the writer thread */
        size_t n = strlen(line);
        LOCK(0);
        if (pend_len + n + 1 <= sizeof pend) { memcpy(pend + pend_len, line, n); pend[pend_len + n] = '\n'; pend_len += n + 1; }
        else pend_dropped++;
        UNLOCK(0);
        return;
    }
    LOCK(1);
    write_line(line);
    UNLOCK(1);
}

void eb_log_write_pending(void)
{
    LOCK(0);
    size_t n = pend_len;
    int dropped = pend_dropped;
    memcpy(pend_out, pend, n);
    pend_len = 0;
    pend_dropped = 0;
    UNLOCK(0);
    if (!n && !dropped) return;
    LOCK(1);
    batch = 1;
    size_t at = 0;
    while (at < n) {                     /* line by line, for the size limit */
        size_t len = 0;                  /* to the end of the line (no memchr: older launchers lack it) */
        while (at + len < n && pend_out[at + len] != '\n') len++;
        size_t step = len + 1;
        char line[600];
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, pend_out + at, len);
        line[len] = 0;
        write_line(line);
        at += step;
    }
    if (dropped) { char m[80]; snprintf(m, sizeof m, "[log] %d lines not saved (logging too fast)", dropped); write_line(m); }
    batch = 0;
    if (log_file) fflush(log_file);
    UNLOCK(1);
}

static void write_line(const char *line)
{
    if (!log_file) return;
    size_t n = strlen(line) + 1;
    if (file_bytes + n > EB_LOG_SESSION_MAX) {
        fputs("[log] this session's log reached 1 MB; further lines are not saved\n", log_file);
        fclose(log_file);
        log_file = NULL;
        file_full = 1;
        return;
    }
    fputs(line, log_file);
    fputc('\n', log_file);
    if (!batch) fflush(log_file);
    file_bytes += n;
}

void eb_log_init(void)
{
#ifdef __WIIU__
    WHBLogCafeInit();
    WHBLogUdpInit();
    start_ticks = OSGetTime();
#else
    start_clock = clock();
#endif
    eb_log("EarthBound Enhanced %s (built " __DATE__ " " __TIME__ ")", EB_VERSION_STRING);
}

/* does this log end with a clean shutdown? */
static int ended_cleanly(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 1;
    char tail[256];
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    long from = n > (long)sizeof tail - 1 ? n - (long)sizeof tail + 1 : 0;
    fseek(f, from, SEEK_SET);
    size_t got = fread(tail, 1, sizeof tail - 1, f);
    fclose(f);
    tail[got] = 0;
    return n == 0 || strstr(tail, CLEAN_END) != NULL;
}

/* keep latest.log's content as session-<when it was last written>.log */
static void archive(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) return;
    char stamp[32] = "earlier", name[256];
    struct tm *tm = localtime(&st.st_mtime);
    if (tm) strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", tm);
    snprintf(name, sizeof name, EB_LOG_DIR "/session-%s.log", stamp);
    for (int i = 2; i < 100 && stat(name, &st) == 0; i++)
        snprintf(name, sizeof name, EB_LOG_DIR "/session-%s-%d.log", stamp, i);
    if (!ended_cleanly(path)) snprintf(unclean_path, sizeof unclean_path, "%s", name);
    rename(path, name);
}

typedef struct { char name[96]; long size; long long when; } logfile_t;

static int by_age(const void *a, const void *b)
{
    const logfile_t *p = a, *q = b;
    if (p->when != q->when) return p->when < q->when ? -1 : 1;
    return strcmp(p->name, q->name);
}

/* delete the oldest logs until a full new session still fits under 4 MB */
static void prune(void)
{
    static logfile_t files[256];
    int n = 0;
    long long total = 0;
    DIR *d = opendir(EB_LOG_DIR);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && n < 256) {
        size_t l = strlen(e->d_name);
        if (l < 5 || l >= sizeof files[0].name || strcmp(e->d_name + l - 4, ".log") || !strcmp(e->d_name, "latest.log"))
            continue;
        char p[256];
        struct stat st;
        memcpy(files[n].name, e->d_name, l + 1);
        snprintf(p, sizeof p, EB_LOG_DIR "/%s", files[n].name);
        if (stat(p, &st) != 0) continue;
        files[n].size = (long)st.st_size;
        files[n].when = (long long)st.st_mtime;
        total += st.st_size;
        n++;
    }
    closedir(d);
    qsort(files, n, sizeof files[0], by_age);
    int removed = 0;
    for (int i = 0; i < n && total + EB_LOG_SESSION_MAX > EB_LOG_FOLDER_MAX; i++) {
        char p[256];
        snprintf(p, sizeof p, EB_LOG_DIR "/%s", files[i].name);
        if (remove(p) == 0) { total -= files[i].size; removed++; }
    }
    if (removed) eb_log("log: removed %d old log file(s) to stay under 4 MB", removed);
}

static void open_file(const char *mode)
{
    log_file = fopen(LATEST, mode);
    if (!log_file) { eb_log("WARNING: could not open %s; is the SD card write-locked?", LATEST); return; }
    file_full = 0;
}

void eb_log_start_file(int save)
{
#ifdef __WIIU__
    MKDIR("fs:/vol/external01/wiiu");
    MKDIR("fs:/vol/external01/wiiu/apps");
#endif
    MKDIR(EB_DATA_ROOT);
    MKDIR(EB_LOG_DIR);
    MKDIR(EB_SAVE_DIR);
    /* the previous session (also the old previous.log name, once) */
    archive(EB_LOG_DIR "/previous.log");
    unclean_path[0] = 0;                 /* only the very last session counts */
    archive(LATEST);
    prune();
    if (!save) { eb_log("log: saving to the SD card is off (Enhanced Options > Advanced)"); return; }
    open_file("w");
    if (log_file) {                      /* what was logged before the file opened */
        fwrite(mem, 1, mem_len, log_file);
        fflush(log_file);
        file_bytes = mem_len;
    }
    if (unclean_path[0]) eb_log("log: the previous session did not end normally (%s)", unclean_path);
}

void eb_log_set_saving(int save)
{
    if (save && !log_file && !file_full) {
        LOCK(1);
        open_file("a");
        UNLOCK(1);
        if (log_file) eb_log("log: saving turned on");
    } else if (!save && log_file) {
        eb_log("log: saving turned off");
        eb_log_write_pending();
        LOCK(1);
        fclose(log_file);
        log_file = NULL;
        UNLOCK(1);
    }
}

const char *eb_log_unclean_previous(void)
{
    return unclean_path[0] ? unclean_path : NULL;
}

void eb_log(const char *fmt, ...)
{
    char msg[512], line[560];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

#ifdef __WIIU__
    unsigned long long ms = (unsigned long long)OSTicksToMilliseconds(OSGetTime() - start_ticks);
#else
    unsigned long long ms = (unsigned long long)((clock() - start_clock) * 1000 / CLOCKS_PER_SEC);
#endif
    snprintf(line, sizeof line, "[%7llu.%03llu] %s", ms / 1000, ms % 1000, msg);

#ifdef __WIIU__
    WHBLogPrint(line);
#else
    puts(line);
#endif
    remember(line);
    to_file(line);
}

void eb_log_shutdown(void)
{
    eb_log(CLEAN_END);
    eb_log_write_pending();
    LOCK(1);
    FILE *closing = log_file;
    log_file = NULL;
    UNLOCK(1);
    if (closing) fclose(closing);
    else if (file_full) {                /* mark the full log as ended normally */
        FILE *f = fopen(LATEST, "a");
        if (f) { fputs("[log] " CLEAN_END "\n", f); fclose(f); }
    }
#ifdef __WIIU__
    WHBLogUdpDeinit();
    WHBLogCafeDeinit();
#endif
}
