#ifndef EB_PPCSIM_H
#define EB_PPCSIM_H
#include <stddef.h>
#include <stdint.h>
void ppcsim_init(const uint8_t *code, size_t len, const void *cpu_p_host);
uint32_t ppcsim_addr32(const void *p);
uint32_t ppcsim_code_addr(uint32_t off);
void ppcsim_call(uint32_t addr);
extern uint64_t ppcsim_insns;
#endif
