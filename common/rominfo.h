/* Identify and validate a user-supplied EarthBound ROM.
 * No game data lives in this repository; we only know the expected hash. */
#ifndef EB_ROMINFO_H
#define EB_ROMINFO_H

#include <stddef.h>
#include <stdint.h>

#define EB_ROM_SIZE         (3u * 1024u * 1024u)   /* 3 MiB, HiROM */
#define EB_COPIER_HEADER    512u
#define EB_US_SHA1          "d67a8ef36ef616bc39306aa1b486e1bd3047815a"

typedef enum {
    EB_ROM_UNKNOWN = 0,
    EB_ROM_US_RETAIL,      /* EarthBound (USA) - the supported base */
    EB_ROM_MODIFIED        /* right size + title, wrong hash (hack, bad dump) */
} eb_rom_kind;

typedef struct {
    eb_rom_kind kind;
    int         had_header;   /* 512-byte copier header was present */
    size_t      size;         /* size after header removal */
    size_t      offset;       /* where real ROM data starts in the input */
    char        sha1[41];
    char        title[22];    /* internal SNES header title, trimmed */
} eb_rom_info;

/* Returns 1 if the data is the supported US ROM, 0 otherwise.
 * `out` is always filled so callers can report what was found. */
int eb_rom_identify(const uint8_t *data, size_t len, eb_rom_info *out);

const char *eb_rom_kind_name(eb_rom_kind kind);

#endif
