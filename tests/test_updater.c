/* Host test for the updater's pieces that do not need a network:
 * version compare, manifest parsing, stored-ZIP extraction, SHA-1 of files. */
#include "../frontend/updater.c"
#include <stdarg.h>

#define assert(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)

void eb_log(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n"); }

static void put_u16(FILE *f, unsigned v) { fputc(v & 255, f); fputc(v >> 8, f); }
static void put_u32(FILE *f, unsigned v) { put_u16(f, v & 0xFFFF); put_u16(f, v >> 16); }

static void zip_entry(FILE *f, const char *name, const char *data, unsigned len)
{
    put_u32(f, 0x04034b50); put_u16(f, 10); put_u16(f, 0); put_u16(f, 0); put_u16(f, 0); put_u16(f, 0);
    put_u32(f, 0); put_u32(f, len); put_u32(f, len); put_u16(f, (unsigned)strlen(name)); put_u16(f, 0);
    fwrite(name, 1, strlen(name), f);
    fwrite(data, 1, len, f);
}

int main(void)
{
    assert(version_cmp("0.4.13", "0.4.12") > 0);
    assert(version_cmp("0.4.9", "0.4.10") < 0);
    assert(version_cmp("0.5.0", "0.5.0") == 0);
    assert(version_cmp("1.0.0", "0.9.99") > 0);

    const char *j = "{\n \"platform\": \"WiiU\",\n \"version\": \"0.4.13\",\n \"zip\": {\"url\": \"https://x/a.zip\", \"size\": 1234,"
                    " \"sha1\": \"abc\"},\n \"engine_path\": \"wiiu/apps/earthbound-enhanced/modules/engine.elf\",\n"
                    " \"engine_sha1\": \"def\", \"abi\": \"9762300c\", \"min_launcher\": 2, \"notes\": \"a \\\"q\\\" b\"}";
    char v[64];
    assert(json_get(j, "version", v, sizeof v) && strcmp(v, "0.4.13") == 0);
    assert(json_get(j, "sha1", v, sizeof v) && strcmp(v, "abc") == 0);
    assert(json_get(j, "engine_sha1", v, sizeof v) && strcmp(v, "def") == 0);
    assert(json_get(j, "size", v, sizeof v) && strcmp(v, "1234") == 0);
    assert(json_get(j, "min_launcher", v, sizeof v) && strcmp(v, "2") == 0);
    assert(json_get(j, "notes", v, sizeof v) && strcmp(v, "a \"q\" b") == 0);
    assert(!json_get(j, "missing", v, sizeof v));

    FILE *z = fopen("test_update.zip", "wb");
    zip_entry(z, "wiiu/apps/earthbound-enhanced/earthbound-enhanced.wuhb", "WUHB....", 8);
    zip_entry(z, "wiiu/apps/earthbound-enhanced/modules/engine.elf", "\177ELF-engine", 11);
    zip_entry(z, "wiiu/apps/earthbound-enhanced/cacert.pem", "CERTS", 5);
    put_u32(z, 0x02014b50);                       /* start of a central directory */
    fclose(z);
    assert(zip_extract("test_update.zip", "wiiu/apps/earthbound-enhanced/modules/engine.elf", "test_engine.out") == 0);
    char buf[32] = {0};
    FILE *o = fopen("test_engine.out", "rb");
    assert(o != NULL);
    size_t n = fread(buf, 1, sizeof buf, o);
    fclose(o);
    assert(n == 11 && memcmp(buf, "\177ELF-engine", 11) == 0);
    assert(zip_extract("test_update.zip", "nope", "x.out") != 0);
    char h[41];
    assert(sha1_file("test_engine.out", h) == 0 && strlen(h) == 40);
    remove("test_update.zip"); remove("test_engine.out");
    printf("updater: all passed\n");
    return 0;
}
