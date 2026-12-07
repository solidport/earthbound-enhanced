#ifndef EB_CRASH_H
#define EB_CRASH_H
#include "modload.h"
/* Show a crash screen with the module and offset instead of freezing. */
void crash_install(const module_t *engine, const module_t *game);
void crash_uninstall(void);    /* before the app exits */
#endif
