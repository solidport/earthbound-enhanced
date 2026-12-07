/* Problem reports: sends a log to the developer, who gets it as a GitHub
 * issue. The game never holds a GitHub key: it posts to a small relay
 * (tools/report-relay) whose address comes from the release's version file.
 * Off unless the player turns on Enhanced Options > Advanced > Send reports. */
#ifndef EB_REPORT_H
#define EB_REPORT_H

void report_init(void);                    /* after the log file started */
void report_set_url(const char *url);      /* from the update manifest */
void report_tick(int frame);               /* once a frame */
int  report_send_now(void);                /* "Send a report now"; 0 if started */
const char *report_status_text(void);
int  report_supported(void);               /* this build/launcher can send */

#endif
