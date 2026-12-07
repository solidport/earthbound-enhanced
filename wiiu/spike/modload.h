/* Loader for relocatable PowerPC ELF modules into the codegen area. */
#ifndef EB_MODLOAD_H
#define EB_MODLOAD_H
#include <stddef.h>
#include <stdint.h>

typedef struct { const char *name; void *addr; } modsym_t;   /* host symbols */

typedef struct {
    const void *syms; int nsyms; const char *strtab; uint32_t *symval;
    uint8_t *code; uint32_t code_size;
    uint8_t *data; uint32_t data_size;
    int nrel;
} module_t;

/* elf must stay in memory while the module is used (symbol names). */
int  modload(const uint8_t *elf, size_t len, const modsym_t *host, int nhost, module_t *out);
void *modload_find(const module_t *m, const char *name);
const char *modload_error(void);
#endif
