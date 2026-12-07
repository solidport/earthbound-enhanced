/* Host test for log retention: archives the last session, flags one that did
 * not end cleanly, and keeps the logs folder under 4 MB. Runs in a scratch
 * directory (the PC data root is the current folder). */
#include "../frontend/log.c"
#include <assert.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAILED: %s (line %d)\n", #c, __LINE__); return 1; } } while (0)

static long folder_size(int *count)
{
    long total = 0;
    *count = 0;
    DIR *d = opendir(EB_LOG_DIR);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char p[300];
        struct stat st;
        snprintf(p, sizeof p, EB_LOG_DIR "/%s", e->d_name);
        if (e->d_name[0] != '.' && stat(p, &st) == 0) { total += st.st_size; (*count)++; }
    }
    if (d) closedir(d);
    return total;
}

int main(void)
{
    MKDIR(EB_LOG_DIR);
    /* twelve old sessions of 500 KB each (6 MB) and an unclean latest.log */
    static char big[500 * 1024];
    memset(big, 'x', sizeof big);
    for (int i = 0; i < 12; i++) {
        char p[64];
        snprintf(p, sizeof p, EB_LOG_DIR "/session-old-%02d.log", i);
        FILE *f = fopen(p, "wb"); fwrite(big, 1, sizeof big, f); fclose(f);
    }
    FILE *f = fopen(EB_LOG_DIR "/latest.log", "w");
    fputs("[0.001] hello\n[5.000] something went wrong\n", f);
    fclose(f);

    eb_log_init();
    eb_log("before the file");
    eb_log_start_file(1);
    CHECK(eb_log_unclean_previous() != NULL);
    int n;
    long total = folder_size(&n);
    printf("after start: %d files, %ld bytes\n", n, total);
    CHECK(total + EB_LOG_SESSION_MAX <= EB_LOG_FOLDER_MAX + 4096);
    eb_log("after the file");
    size_t ml;
    const char *m = eb_log_memory(&ml);
    CHECK(strstr(m, "before the file") && strstr(m, "after the file"));
    /* session cap: write > 1 MB */
    for (int i = 0; i < 20000; i++) eb_log("filler line %d with some text to take up room", i);
    struct stat st;
    CHECK(stat(EB_LOG_DIR "/latest.log", &st) == 0 && st.st_size <= EB_LOG_SESSION_MAX + 200);
    eb_log_shutdown();
    /* next start: the last session ended cleanly */
    eb_log_init();
    eb_log_start_file(0);
    CHECK(eb_log_unclean_previous() == NULL);
    eb_log_shutdown();
    puts("log: all passed");
    return 0;
}
