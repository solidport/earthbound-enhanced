#ifndef EB_SELFBUILD_H
#define EB_SELFBUILD_H
#include <stddef.h>
#include <stdint.h>
int eb_selfbuild_possible(void);                      /* this launcher/platform can run code built here */
int eb_selfbuild(const uint8_t *rom, size_t rom_len); /* sets g_game; 0 on success */
#endif
