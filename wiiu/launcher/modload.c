/* Minimal loader for relocatable PowerPC ELF modules (ld -r output).
 *
 * Code and read-only data go into the Wii U's codegen area (memory that can
 * be switched between writable and executable); writable data and bss go
 * into ordinary memory. Undefined symbols are looked up in a table the host
 * app provides. Modules are compiled with -mlongcall and without small-data
 * sections, so only these relocations appear: ADDR32, ADDR16_LO/HI/HA,
 * REL24 (calls inside the module), REL32.
 */
#include "modload.h"

#include <coreinit/cache.h>
#include <coreinit/codegen.h>
#include <coreinit/memdefaultheap.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t ident[16]; uint16_t type, machine; uint32_t version, entry, phoff, shoff, flags;
                 uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx; } Ehdr;
typedef struct { uint32_t name, type, flags, addr, offset, size, link, info, addralign, entsize; } Shdr;
typedef struct { uint32_t name, value, size; uint8_t info, other; uint16_t shndx; } Sym;
typedef struct { uint32_t offset, info; int32_t addend; } Rela;

#define SHT_PROGBITS 1
#define SHT_SYMTAB   2
#define SHT_RELA     4
#define SHT_NOBITS   8
#define SHF_WRITE    1
#define SHF_ALLOC    2
#define SHF_EXEC     4

static char err[160];
const char *modload_error(void) { return err; }

static uint8_t *cg_base, *cg_next, *cg_end;

static int codegen_init(void)
{
    if (cg_base) return 0;
    void *a = NULL; uint32_t n = 0;
    OSGetCodegenVirtAddrRange(&a, &n);
    if (!a || !n) { snprintf(err, sizeof err, "no codegen area"); return -1; }
    cg_base = cg_next = (uint8_t *)a;
    cg_end = cg_base + n;
    return 0;
}

/* allocate in codegen space (actual bytes are copied in at the end) */
static uint8_t *cg_alloc(uint32_t size, uint32_t align)
{
    if (align < 32) align = 32;
    uintptr_t p = ((uintptr_t)cg_next + align - 1) & ~(uintptr_t)(align - 1);
    if (p + size > (uintptr_t)cg_end) return NULL;
    cg_next = (uint8_t *)(p + size);
    return (uint8_t *)p;
}

/* For engines that build the game code themselves (self-building engine):
 * copies finished, position-independent code into the codegen area and
 * returns where it now runs, or NULL if there is no room. */
void *eb_codegen_place(const void *src, uint32_t size)
{
    if (codegen_init()) return NULL;
    uint8_t *run = cg_alloc(size, 64);
    if (!run) return NULL;
    DCFlushRange((void *)src, size);
    if (!OSCodegenCopy(run, (void *)src, size) && memcmp(run, src, size) != 0) {   /* (copied after all: Cemu answers 0) */
        OSSwitchSecCodeGenMode(CODEGEN_RW_);
        memcpy(run, src, size);
        DCFlushRange(run, size);
        OSSwitchSecCodeGenMode(CODEGEN_R_X);
    }
    ICInvalidateRange(run, size);
    return run;
}

static int find_global(const module_t *m, const char *name, uint32_t *val)
{
    const Sym *syms = (const Sym *)m->syms;
    for (int s = 1; s < m->nsyms; s++) {
        int bind = syms[s].info >> 4;
        if (syms[s].shndx != 0 && (bind == 1 || bind == 2) && strcmp(m->strtab + syms[s].name, name) == 0) {
            *val = m->symval[s];
            return 1;
        }
    }
    return 0;
}

int modload(const uint8_t *elf, size_t len, const modsym_t *host, int nhost,
            const module_t *const *deps, int ndeps, module_t *out)
{
    memset(out, 0, sizeof *out);
    if (codegen_init()) return -1;
    const Ehdr *eh = (const Ehdr *)elf;
    if (len < sizeof *eh || memcmp(eh->ident, "\177ELF", 4) || eh->ident[4] != 1 || eh->ident[5] != 2 || eh->type != 1) {
        snprintf(err, sizeof err, "not a big-endian 32-bit relocatable ELF");
        return -1;
    }
    const Shdr *sh = (const Shdr *)(elf + eh->shoff);
    int n = eh->shnum;

    /* where each section ends up: final (run) address, and a staging copy
     * for codegen sections (filled and patched in RAM, then copied over) */
    uint32_t *run = calloc(n, sizeof *run);
    uint8_t **stage = calloc(n, sizeof *stage);
    if (!run || !stage) { snprintf(err, sizeof err, "out of memory"); return -1; }
    uint32_t data_size = 0, code_size = 0;
    for (int i = 0; i < n; i++) {
        if (!(sh[i].flags & SHF_ALLOC) || !sh[i].size) continue;
        uint32_t al = sh[i].addralign > 32 ? sh[i].addralign : 32;
        if (sh[i].flags & SHF_WRITE) data_size = (data_size + al - 1) / al * al + sh[i].size;
        else code_size = (code_size + al - 1) / al * al + sh[i].size;
    }
    /* calls to code outside this module (REL24 to undefined symbols) may be
     * out of branch range: reserve a 16-byte trampoline for each */
    const Shdr *symsh0 = NULL;
    for (int i = 0; i < n; i++) if (sh[i].type == SHT_SYMTAB) symsh0 = &sh[i];
    uint32_t nven = 0;
    if (symsh0) {
        const Sym *sy = (const Sym *)(elf + symsh0->offset);
        for (int i = 0; i < n; i++) {
            if (sh[i].type != SHT_RELA || !(sh[sh[i].info].flags & SHF_ALLOC)) continue;
            const Rela *r = (const Rela *)(elf + sh[i].offset);
            for (uint32_t k = 0; k < sh[i].size / sizeof(Rela); k++)
                if ((r[k].info & 0xFF) == 10 && sy[r[k].info >> 8].shndx == 0) nven++;
        }
    }
    uint32_t ven_off = (code_size + 63) & ~63u;
    code_size = ven_off + nven * 16;
    uint8_t *data = data_size ? MEMAllocFromDefaultHeapEx(data_size, 64) : NULL;
    uint8_t *code_stage = code_size ? MEMAllocFromDefaultHeapEx(code_size, 64) : NULL;
    uint8_t *code_run = code_size ? cg_alloc(code_size, 64) : NULL;
    uint32_t *ven_target = nven ? calloc(nven, sizeof *ven_target) : NULL;
    uint32_t ven_used = 0;
    if ((data_size && !data) || (code_size && (!code_stage || !code_run))) {
        snprintf(err, sizeof err, "out of memory (code %u, data %u)", (unsigned)code_size, (unsigned)data_size);
        return -1;
    }
    memset(data, 0, data_size);
    uint32_t doff = 0, coff = 0;
    for (int i = 0; i < n; i++) {
        if (!(sh[i].flags & SHF_ALLOC) || !sh[i].size) continue;
        uint32_t al = sh[i].addralign > 32 ? sh[i].addralign : 32;
        if (sh[i].flags & SHF_WRITE) {
            doff = (doff + al - 1) / al * al;
            stage[i] = data + doff;
            run[i] = (uint32_t)(uintptr_t)(data + doff);
            doff += sh[i].size;
        } else {
            coff = (coff + al - 1) / al * al;
            stage[i] = code_stage + coff;
            run[i] = (uint32_t)(uintptr_t)(code_run + coff);
            coff += sh[i].size;
        }
        if (sh[i].type != SHT_NOBITS) memcpy(stage[i], elf + sh[i].offset, sh[i].size);
        else memset(stage[i], 0, sh[i].size);
    }

    /* symbols */
    const Shdr *symsh = NULL;
    for (int i = 0; i < n; i++) if (sh[i].type == SHT_SYMTAB) symsh = &sh[i];
    if (!symsh) { snprintf(err, sizeof err, "no symbol table"); return -1; }
    const Sym *syms = (const Sym *)(elf + symsh->offset);
    int nsyms = symsh->size / sizeof(Sym);
    const char *strtab = (const char *)elf + sh[symsh->link].offset;
    uint32_t *symval = calloc(nsyms, sizeof *symval);
    for (int s = 1; s < nsyms; s++) {
        const char *name = strtab + syms[s].name;
        uint16_t sx = syms[s].shndx;
        if (sx == 0) {                                   /* undefined: host or another module */
            int found = 0;
            for (int h = 0; h < nhost; h++)
                if (strcmp(host[h].name, name) == 0) { symval[s] = (uint32_t)(uintptr_t)host[h].addr; found = 1; break; }
            for (int d = 0; !found && d < ndeps; d++) found = find_global(deps[d], name, &symval[s]);
            if (!found && (syms[s].info >> 4) != 2 /* weak */) {
                snprintf(err, sizeof err, "unresolved symbol %s", name);
                return -1;
            }
        } else if (sx == 0xFFF1) {                       /* absolute */
            symval[s] = syms[s].value;
        } else if (sx == 0xFFF2) {
            snprintf(err, sizeof err, "common symbol %s (build with -fno-common)", name);
            return -1;
        } else if (sx < n) {
            symval[s] = run[sx] + syms[s].value;
        }
    }

    /* relocations */
    int nrel = 0;
    for (int i = 0; i < n; i++) {
        if (sh[i].type != SHT_RELA) continue;
        int target = sh[i].info;
        if (!stage[target]) continue;
        const Rela *r = (const Rela *)(elf + sh[i].offset);
        int cnt = sh[i].size / sizeof(Rela);
        for (int k = 0; k < cnt; k++, nrel++) {
            uint32_t S = symval[r[k].info >> 8], A = (uint32_t)r[k].addend, type = r[k].info & 0xFF;
            uint8_t *P = stage[target] + r[k].offset;
            uint32_t Prun = run[target] + r[k].offset;
            uint32_t v = S + A;
            switch (type) {
            case 1:  /* ADDR32 */ memcpy(P, &v, 4); break;
            case 4:  /* ADDR16_LO */ { uint16_t h = (uint16_t)v; memcpy(P, &h, 2); } break;
            case 5:  /* ADDR16_HI */ { uint16_t h = (uint16_t)(v >> 16); memcpy(P, &h, 2); } break;
            case 6:  /* ADDR16_HA */ { uint16_t h = (uint16_t)((v + 0x8000) >> 16); memcpy(P, &h, 2); } break;
            case 10: /* REL24 */ {
                int32_t d = (int32_t)(v - Prun);
                if (d < -0x2000000 || d >= 0x2000000) {
                    /* too far: go through a trampoline (lis/ori r12; mtctr; bctr) */
                    uint32_t j = 0;
                    while (j < ven_used && ven_target[j] != v) j++;
                    if (j == ven_used) {
                        if (ven_used >= nven) { snprintf(err, sizeof err, "out of trampolines"); return -1; }
                        ven_target[ven_used++] = v;
                        uint32_t t[4] = { 0x3D800000u | (v >> 16), 0x618C0000u | (v & 0xFFFF), 0x7D8903A6u, 0x4E800420u };
                        memcpy(code_stage + ven_off + j * 16, t, 16);
                    }
                    d = (int32_t)((uint32_t)(uintptr_t)code_run + ven_off + j * 16 - Prun);
                    if (d < -0x2000000 || d >= 0x2000000) { snprintf(err, sizeof err, "branch out of range"); return -1; }
                }
                uint32_t ins; memcpy(&ins, P, 4);
                ins = (ins & 0xFC000003) | ((uint32_t)d & 0x03FFFFFC);
                memcpy(P, &ins, 4);
            } break;
            case 11: /* REL14 */ {
                int32_t d = (int32_t)(v - Prun);
                if (d < -0x8000 || d >= 0x8000) { snprintf(err, sizeof err, "short branch out of range"); return -1; }
                uint32_t ins; memcpy(&ins, P, 4);
                ins = (ins & 0xFFFF0003) | ((uint32_t)d & 0xFFFC);
                memcpy(P, &ins, 4);
            } break;
            case 26: /* REL32 */ { uint32_t d = v - Prun; memcpy(P, &d, 4); } break;
            case 0:  break;
            default:
                snprintf(err, sizeof err, "unsupported relocation %u", (unsigned)type);
                return -1;
            }
        }
    }

    /* copy code into the executable area */
    if (code_size) {
        DCFlushRange(code_stage, code_size);
        if (!OSCodegenCopy(code_run, code_stage, code_size) && memcmp(code_run, code_stage, code_size) != 0) {
            OSSwitchSecCodeGenMode(CODEGEN_RW_);
            memcpy(code_run, code_stage, code_size);
            DCFlushRange(code_run, code_size);
            OSSwitchSecCodeGenMode(CODEGEN_R_X);
        }
        ICInvalidateRange(code_run, code_size);
        MEMFreeToDefaultHeap(code_stage);
    }
    DCFlushRange(data, data_size);

    out->syms = syms; out->nsyms = nsyms; out->strtab = strtab; out->symval = symval;
    out->code = code_run; out->code_size = code_size; out->data = data; out->data_size = data_size;
    out->nrel = nrel;
    out->nveneer = (int)ven_used;
    free(run); free(stage); free(ven_target);
    return 0;
}

void *modload_find(const module_t *m, const char *name)
{
    const Sym *syms = (const Sym *)m->syms;
    for (int s = 1; s < m->nsyms; s++)
        if (syms[s].shndx != 0 && strcmp(m->strtab + syms[s].name, name) == 0)
            return (void *)(uintptr_t)m->symval[s];
    return NULL;
}
