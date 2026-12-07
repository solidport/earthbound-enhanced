/* Loader for relocatable PowerPC ELF modules (ld -r output) into the Wii U
 * codegen area: the memory an app may run code from that it did not ship
 * with. Used by the launcher to load the engine and the game code. */
#ifndef EB_MODLOAD_H
#define EB_MODLOAD_H
#include <stddef.h>
#include <stdint.h>

typedef struct { const char *name; void *addr; } modsym_t;   /* host symbols */

typedef struct module {
    const void *syms; int nsyms; const char *strtab; uint32_t *symval;
    uint8_t *code; uint32_t code_size;
    uint8_t *data; uint32_t data_size;
    int nrel, nveneer;
} module_t;

/* Undefined symbols are looked up in host[] first, then in the global
 * symbols of the modules in deps[]. elf must stay in memory while the module
 * is used (symbol names point into it). Returns 0 on success. */
int  modload(const uint8_t *elf, size_t len, const modsym_t *host, int nhost,
             const module_t *const *deps, int ndeps, module_t *out);
void *modload_find(const module_t *m, const char *name);
const char *modload_error(void);
/* copy ready machine code into the codegen area (engines that build the game code) */
void *eb_codegen_place(const void *src, uint32_t size);
#endif
