/* See report.h. */
#include "report.h"
#include "enhanced.h"
#include "platform.h"
#include "updater.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef EB_HAVE_NET
#include "net.h"
/* newer launchers only: an older one leaves this NULL */
extern int eb_net_post(const char *url, const char *body, size_t len, const char *content_type,
                       const char *ca_file, const char *user_agent) __attribute__((weak));
#endif

extern int eb_launcher_version;

#define CA_FILE EB_DATA_ROOT "/cacert.pem"
#define LOG_SEND_MAX (48 * 1024)                 /* the end of the log is what matters */
#ifdef __WIIU__
#define PLATFORM "WiiU"
#else
#define PLATFORM "PC"
#endif

static char url[256];
static int pending;                 /* automatic report of the last session's crash */
static char pending_log[256];
static int sending;
static char status[96] = "";
static char body[LOG_SEND_MAX * 2 + 2048];

int report_supported(void)
{
#ifdef EB_HAVE_NET
    return eb_net_post != NULL;
#else
    return 0;
#endif
}

const char *report_status_text(void)
{
    if (status[0]) return status;
    if (!report_supported()) return "Sending needs the newest launcher";
    return g_settings.send_reports ? "On: crash logs are sent" : "Off: nothing is sent";
}

void report_set_url(const char *u)
{
    if (u && u[0]) snprintf(url, sizeof url, "%s", u);
}

void report_init(void)
{
    const char *prev = eb_log_unclean_previous();
    if (prev && g_settings.send_reports && g_settings.save_logs) {
        snprintf(pending_log, sizeof pending_log, "%s", prev);
        pending = 1;
        eb_log("report: the last session ended unexpectedly; will send its log");
    }
}

/* JSON string escape, at most cap bytes of output */
static size_t esc(char *o, size_t cap, const char *s, size_t n)
{
    size_t k = 0;
    for (size_t i = 0; i < n && k + 7 < cap; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { o[k++] = '\\'; o[k++] = (char)c; }
        else if (c == '\n') { o[k++] = '\\'; o[k++] = 'n'; }
        else if (c == '\r' || c == '\t') { o[k++] = ' '; }
        else if (c < 0x20 || c >= 0x7F) { k += (size_t)snprintf(o + k, cap - k, "\\u%04x", c < 0x20 ? c : '?'); }
        else o[k++] = (char)c;
    }
    o[k] = 0;
    return k;
}

/* the last log line, without its time, as a short signature for grouping */
static void last_line(const char *log, size_t n, char *out, size_t cap)
{
    size_t end = n;
    while (end > 0 && (log[end - 1] == '\n' || log[end - 1] == ' ')) end--;
    size_t st = end;
    while (st > 0 && log[st - 1] != '\n') st--;
    const char *p = log + st;
    for (const char *q = p; q < log + end - 1; q++)       /* skip "[  12.345] " */
        if (*q == ']') { p = q + 2; break; }
    size_t l = (size_t)(log + end - p);
    if (l >= cap) l = cap - 1;
    memcpy(out, p, l);
    out[l] = 0;
}

static int send(const char *kind, const char *log, size_t n)
{
#ifdef EB_HAVE_NET
    if (!report_supported()) { snprintf(status, sizeof status, "Sending needs the newest launcher"); return -1; }
    if (!url[0]) { snprintf(status, sizeof status, "Reports are not set up yet"); return -1; }
    int us = upd_status()->state;
    if (us == UPD_CHECKING || us == UPD_DOWNLOADING) { snprintf(status, sizeof status, "Busy with an update: try again soon"); return -1; }
    if (n > LOG_SEND_MAX) { log += n - LOG_SEND_MAX; n = LOG_SEND_MAX; }
    char sig[120], esig[300];
    last_line(log, n, sig, sizeof sig);
    esc(esig, sizeof esig, sig, strlen(sig));
    size_t k = (size_t)snprintf(body, sizeof body,
        "{\"app\":\"EarthBound Enhanced\",\"version\":\"%s\",\"platform\":\"%s\",\"launcher\":%d,"
        "\"kind\":\"%s\",\"signature\":\"%s\",\"log\":\"",
        EB_VERSION_STRING, PLATFORM, eb_launcher_version, kind, esig);
    k += esc(body + k, sizeof body - k - 4, log, n);
    k += (size_t)snprintf(body + k, sizeof body - k, "\"}");
    if (eb_net_post(url, body, k, "application/json", CA_FILE, "EarthBound-Enhanced/" EB_VERSION_STRING) != 0) {
        snprintf(status, sizeof status, "Couldn't start sending: try again soon");
        return -1;
    }
    sending = 1;
    snprintf(status, sizeof status, "Sending...");
    eb_log("report: sending %s report (%u bytes of log)", kind, (unsigned)n);
    return 0;
#else
    (void)kind; (void)log; (void)n;
    snprintf(status, sizeof status, "Not available in this build");
    return -1;
#endif
}

int report_send_now(void)
{
    size_t n;
    const char *log = eb_log_memory(&n);
    return send("player", log, n);
}

void report_tick(int frame)
{
#ifdef EB_HAVE_NET
    if (sending) {
        eb_net_info_t r;
        eb_net_poll(&r);
        if (r.state == EB_NET_BUSY) return;
        sending = 0;
        if (r.state == EB_NET_DONE) {
            snprintf(status, sizeof status, "Sent. Thank you!");
            eb_log("report: sent (%s)", r.data ? r.data : "");
        } else {
            snprintf(status, sizeof status, "Couldn't send: check the internet connection");
            eb_log("report: failed: %s (HTTP %ld)", r.error, r.http_code);
        }
        return;
    }
    if (!pending || !report_supported() || frame < 300) return;
    if (!g_settings.send_reports) { pending = 0; return; }
    int us = upd_status()->state;
    if (!url[0]) {
        /* the relay address comes with the update information */
        if (us == UPD_IDLE) upd_check();
        else if (us != UPD_CHECKING) { pending = 0; eb_log("report: no report address published; not sent"); }
        return;
    }
    if (us == UPD_CHECKING || us == UPD_DOWNLOADING) return;
    pending = 0;
    FILE *f = fopen(pending_log, "rb");
    if (!f) return;
    static char buf[LOG_SEND_MAX];
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long from = size > LOG_SEND_MAX ? size - LOG_SEND_MAX : 0;
    fseek(f, from, SEEK_SET);
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    send("crash", buf, n);
#else
    (void)frame;
#endif
}
