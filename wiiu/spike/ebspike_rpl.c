/* Tiny module for the loading test: one function and one value. */
#include <coreinit/dynload.h>

int spike_add(int a, int b) { return a + b + 1000; }
int spike_value = 4242;

int rpl_entry(OSDynLoad_Module module, OSDynLoad_EntryReason reason)
{
    (void)module; (void)reason;
    return 0;
}
