/* Minimal SHA-1 used to verify user-supplied ROMs. Not for security use. */
#ifndef EB_SHA1_H
#define EB_SHA1_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[5];
    uint64_t length;      /* total bytes processed */
    uint8_t  buffer[64];
    size_t   buffered;
} eb_sha1_ctx;

void eb_sha1_init(eb_sha1_ctx *ctx);
void eb_sha1_update(eb_sha1_ctx *ctx, const void *data, size_t len);
void eb_sha1_final(eb_sha1_ctx *ctx, uint8_t digest[20]);

/* Convenience: hash a buffer and write 40 lowercase hex chars + NUL. */
void eb_sha1_hex(const void *data, size_t len, char out[41]);

#endif
