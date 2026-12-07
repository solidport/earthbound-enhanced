/* See net.h. Built with libcurl (mbedTLS on Wii U). */
#include "net.h"

#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __WIIU__
#include <coreinit/thread.h>
#include <nn/ac/ac_c.h>
#else
#include <SDL.h>
#endif

static struct {
    char url[384], path[256], ca[256], ua[64];
    volatile int state, progress;
    volatile long http_code;
    volatile size_t bytes;
    char error[96];
    FILE *file;
    char *post;                  /* request body, or NULL for GET */
    size_t post_len;
    char content_type[64];
    volatile int abort;          /* set when the app closes mid-transfer */
} job;

static char mem[EB_NET_MEM_MAX + 1];
static int curl_ready;
#ifdef __WIIU__
static int ac_ready;
#endif

static size_t on_data(void *p, size_t s, size_t n, void *u)
{
    (void)u;
    size_t k = s * n;
    if (job.abort) return 0;
    if (job.file) {
        if (fwrite(p, 1, k, job.file) != k) return 0;
    } else {
        if (job.bytes + k > EB_NET_MEM_MAX) return 0;
        memcpy(mem + job.bytes, p, k);
        mem[job.bytes + k] = 0;
    }
    job.bytes += k;
    return k;
}

static int on_progress(void *u, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un)
{
    (void)u; (void)ut; (void)un;
    if (total > 0) job.progress = (int)(now * 100 / total);
    return job.abort;
}

static void fail(const char *msg)
{
    snprintf(job.error, sizeof job.error, "%s", msg);
    job.state = EB_NET_FAILED;
}

static void run(void)
{
#ifdef __WIIU__
    /* usually connected already; this waits for it if the console is still
     * bringing the network up, and fails cleanly if there is none */
    if (!ac_ready) { ACInitialize(); ac_ready = 1; }
    if (NNResult_IsFailure(ACConnect())) { fail("No internet connection"); return; }
#endif
    if (!curl_ready) {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != 0) { fail("Network library failed to start"); return; }
        curl_ready = 1;
    }
    if (job.path[0]) {
        job.file = fopen(job.path, "wb");
        if (!job.file) { fail("Can't write to the SD card"); return; }
    }
    CURL *c = curl_easy_init();
    if (!c) { if (job.file) { fclose(job.file); job.file = NULL; } fail("Network library failed to start"); return; }
    char err[CURL_ERROR_SIZE] = "";
    curl_easy_setopt(c, CURLOPT_URL, job.url);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, job.ua);
    if (job.ca[0]) curl_easy_setopt(c, CURLOPT_CAINFO, job.ca);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, job.path[0] ? 600L : 30L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    struct curl_slist *hdr = NULL;
    if (job.post) {
        char h[96];
        snprintf(h, sizeof h, "Content-Type: %s", job.content_type);
        hdr = curl_slist_append(hdr, h);
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdr);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, job.post);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)job.post_len);
    }
    CURLcode r = curl_easy_perform(c);
    if (hdr) curl_slist_free_all(hdr);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    job.http_code = code;
    curl_easy_cleanup(c);
    if (job.file) {
        if (fclose(job.file) != 0 && r == CURLE_OK) r = CURLE_WRITE_ERROR;
        job.file = NULL;
    }
    if (r != CURLE_OK) { fail(err[0] ? err : curl_easy_strerror(r)); return; }
    job.progress = 100;
    job.state = EB_NET_DONE;
}

#ifdef __WIIU__
static OSThread thread;
static int thread_live;
static uint8_t stack[256 * 1024] __attribute__((aligned(16)));   /* TLS handshakes are stack hungry */

static int thread_main(int argc, void *argv) { (void)argc; (void)argv; run(); return 0; }

static int start_thread(void)
{
    if (thread_live) { int rc; OSJoinThread(&thread, &rc); thread_live = 0; }
    /* core 2: keeps TLS work off the game's core; low priority */
    if (!OSCreateThread(&thread, thread_main, 0, NULL, stack + sizeof stack, sizeof stack, 20,
                        OS_THREAD_ATTRIB_AFFINITY_CPU2))
        return -1;
    OSSetThreadName(&thread, "eb-net");
    thread_live = 1;
    OSResumeThread(&thread);
    return 0;
}
#else
static SDL_Thread *thread;
static int thread_main(void *u) { (void)u; run(); return 0; }
static int start_thread(void)
{
    if (thread) { SDL_WaitThread(thread, NULL); thread = NULL; }
    thread = SDL_CreateThreadWithStackSize(thread_main, "eb-net", 256 * 1024, NULL);
    return thread ? 0 : -1;
}
#endif

static int start(const char *url, const char *path, const char *ca_file, const char *user_agent,
                 const char *body, size_t len, const char *content_type)
{
    if (job.state == EB_NET_BUSY) return -1;
    free(job.post);
    job.post = NULL;
    job.post_len = 0;
    if (body) {
        job.post = malloc(len + 1);
        if (!job.post) return -1;
        memcpy(job.post, body, len);
        job.post[len] = 0;
        job.post_len = len;
        snprintf(job.content_type, sizeof job.content_type, "%s", content_type ? content_type : "application/json");
    }
    snprintf(job.url, sizeof job.url, "%s", url);
    snprintf(job.path, sizeof job.path, "%s", path ? path : "");
    snprintf(job.ca, sizeof job.ca, "%s", ca_file ? ca_file : "");
    snprintf(job.ua, sizeof job.ua, "%s", user_agent ? user_agent : "EarthBound-Enhanced");
    job.progress = 0;
    job.bytes = 0;
    job.http_code = 0;
    job.error[0] = 0;
    mem[0] = 0;
    job.state = EB_NET_BUSY;
    if (start_thread() != 0) { fail("Couldn't start the network thread"); return -1; }
    return 0;
}

/* When the app closes: stop a transfer in progress, wait for the network
 * thread, and release curl and the console's connection library, so nothing
 * of ours is left running while the system shuts down. */
void eb_net_shutdown(void)
{
    job.abort = 1;
#ifdef __WIIU__
    if (thread_live) { int rc; OSJoinThread(&thread, &rc); thread_live = 0; }
#else
    if (thread) { SDL_WaitThread(thread, NULL); thread = NULL; }
#endif
    if (curl_ready) { curl_global_cleanup(); curl_ready = 0; }
#ifdef __WIIU__
    if (ac_ready) { ACFinalize(); ac_ready = 0; }
#endif
}

int eb_net_begin(const char *url, const char *path, const char *ca_file, const char *user_agent)
{
    return start(url, path, ca_file, user_agent, NULL, 0, NULL);
}

int eb_net_post(const char *url, const char *body, size_t len, const char *content_type,
                const char *ca_file, const char *user_agent)
{
    return start(url, NULL, ca_file, user_agent, body, len, content_type);
}

void eb_net_poll(eb_net_info_t *out)
{
    out->state = job.state;
    out->progress = job.progress;
    out->http_code = job.http_code;
    out->bytes = job.bytes;
    out->data = mem;
    snprintf(out->error, sizeof out->error, "%s", job.state == EB_NET_FAILED ? job.error : "");
}
