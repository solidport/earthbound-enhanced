#include "rominfo.h"
#include "sha1.h"
#include <string.h>

const char *eb_rom_kind_name(eb_rom_kind kind)
{
    switch (kind) {
    case EB_ROM_US_RETAIL: return "EarthBound (USA) - verified";
    case EB_ROM_MODIFIED:  return "EarthBound, but modified or bad dump";
    default:               return "Not an EarthBound (USA) ROM";
    }
}

int eb_rom_identify(const uint8_t *data, size_t len, eb_rom_info *out)
{
    memset(out, 0, sizeof(*out));
    out->kind = EB_ROM_UNKNOWN;

    /* Copier headers make the file 512 bytes longer than a 1 KiB multiple. */
    if (len % 1024 == EB_COPIER_HEADER) {
        out->had_header = 1;
        out->offset = EB_COPIER_HEADER;
    }
    if (len < out->offset) return 0;
    const uint8_t *rom = data + out->offset;
    out->size = len - out->offset;

    eb_sha1_hex(rom, out->size, out->sha1);

    /* HiROM internal header title at 0xFFC0, 21 bytes, space padded. */
    if (out->size >= 0xFFC0 + 21) {
        memcpy(out->title, rom + 0xFFC0, 21);
        out->title[21] = '\0';
        for (int i = 20; i >= 0 && (out->title[i] == ' ' || out->title[i] == '\0'); i--)
            out->title[i] = '\0';
        for (int i = 0; out->title[i]; i++)
            if ((unsigned char)out->title[i] < 0x20 || (unsigned char)out->title[i] > 0x7E)
                out->title[i] = '?';
    }

    if (strcmp(out->sha1, EB_US_SHA1) == 0) {
        out->kind = EB_ROM_US_RETAIL;
        return 1;
    }
    if (out->size == EB_ROM_SIZE && strcmp(out->title, "EARTH BOUND") == 0)
        out->kind = EB_ROM_MODIFIED;
    return 0;
}
