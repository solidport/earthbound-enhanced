/* Helpers for game code built on the device; see jit_rt.c. Every helper has
 * the C signature  void|int helper(uint32_t a, uint32_t b). */
#ifndef EB_JIT_RT_H
#define EB_JIT_RT_H
const void *jit_helper(const char *name);   /* NULL if unknown */
const void *jit_cpu_p(void);                /* address of the 65816 P register */
void jit_spc_set_code(unsigned pc, void *code);   /* sound driver address -> machine code */
#endif
