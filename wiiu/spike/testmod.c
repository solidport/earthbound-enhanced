/* Test module: uses host functions and data, has its own data, bss,
 * read-only tables, and calls between its own functions. */
extern void host_say(const char *msg, int value);
extern int host_value;

static const int table[8] = { 1, 1, 2, 3, 5, 8, 13, 21 };
int counter = 7;
int scratch[64];

static int __attribute__((noinline)) fib_sum(int n)
{
    int s = 0;
    for (int i = 0; i < n && i < 8; i++) s += table[i];
    return s;
}

int testmod_run(int x)
{
    counter += x;
    scratch[3] = fib_sum(8);               /* 54 */
    host_say("module says hello; host_value is", host_value);
    host_value += 1;
    return counter * 1000 + scratch[3];    /* with x=5: 12054 */
}
