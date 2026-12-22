/* D7 macho SPI parity probe: dependent dylibs, rpaths, source version.
 * Builds one thin Mach-O in memory so host and guest see identical bytes. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <mach-o/loader.h>

extern int macho_for_each_dependent_dylib(const struct mach_header* mh, size_t mappedSize,
        void (^callback)(const char* loadPath, const char* attributes, bool* stop));
extern int macho_for_each_defined_rpath(const struct mach_header* mh, size_t mappedSize,
        void (^callback)(const char* rpath, bool* stop));
extern bool macho_source_version(const struct mach_header* mh, uint64_t* version);

static unsigned char buf[4096];
static size_t used = 0;
#define P32(p, v) do { unsigned char* q=(p); uint32_t x=(uint32_t)(v); \
    q[0]=x&0xff; q[1]=(x>>8)&0xff; q[2]=(x>>16)&0xff; q[3]=(x>>24)&0xff; } while(0)
#define P64(p, v) do { unsigned char* q=(p); uint64_t x=(uint64_t)(v); \
    for (int i=0;i<8;i++) q[i]=(x>>(8*i))&0xff; } while(0)

static unsigned char* add_cmd(uint32_t cmd, size_t size) {
    unsigned char* p = buf + used;
    memset(p, 0, size);
    P32(p, cmd); P32(p + 4, (uint32_t)size);
    used += size;
    return p;
}

int main(void) {
    used = sizeof(struct mach_header_64);
    memset(buf, 0, used);
    P32(buf, MH_MAGIC_64);
    P32(buf + 4, CPU_TYPE_X86_64);
    P32(buf + 8, CPU_SUBTYPE_X86_64_ALL);
    P32(buf + 12, MH_DYLIB);

    const uint32_t deps[] = { LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB,
                              LC_REEXPORT_DYLIB, LC_LOAD_UPWARD_DYLIB };
    const char* paths[] = { "/usr/lib/libA.dylib", "/usr/lib/libB.dylib",
                            "/usr/lib/libC.dylib", "/usr/lib/libD.dylib" };
    for (int i = 0; i < 4; ++i) {
        size_t need = strlen(paths[i]) + 1;
        size_t cmdsize = 24 + ((need + 7) & ~7UL);
        unsigned char* p = add_cmd(deps[i], cmdsize);
        P32(p + 8, 24);                 /* name offset */
        P32(p + 12, 0);                 /* timestamp */
        P32(p + 16, 0x10000);           /* current version */
        P32(p + 20, 0x10000);           /* compatibility version */
        memcpy(p + 24, paths[i], need);
    }
    const char* rpaths[] = { "/tmp/rpath-one", "/tmp/rpath-two" };
    for (int i = 0; i < 2; ++i) {
        size_t need = strlen(rpaths[i]) + 1;
        size_t cmdsize = 12 + ((need + 7) & ~7UL);
        unsigned char* p = add_cmd(LC_RPATH, cmdsize);
        P32(p + 8, 12);
        memcpy(p + 12, rpaths[i], need);
    }
    {
        unsigned char* p = add_cmd(LC_SOURCE_VERSION, 16);
        P64(p + 8, 0x0001000200030004ULL);
    }

    struct mach_header_64* mh = (struct mach_header_64*)buf;
    mh->ncmds = 7;
    mh->sizeofcmds = (uint32_t)(used - sizeof(struct mach_header_64));

    __block int n = 0;
    int rc = macho_for_each_dependent_dylib((struct mach_header*)mh, 0,
        ^(const char* path, const char* attrs, bool* stop) {
            printf("dep[%d] path=%s attrs=%s\n", n, path, attrs ? attrs : "");
            ++n;
        });
    printf("dependent rc=%d n=%d\n", rc, n);

    n = 0;
    rc = macho_for_each_defined_rpath((struct mach_header*)mh, 0,
        ^(const char* rpath, bool* stop) {
            printf("rpath[%d]=%s\n", n, rpath);
            ++n;
        });
    printf("rpath rc=%d n=%d\n", rc, n);

    uint64_t v = 0;
    bool ok = macho_source_version((struct mach_header*)mh, &v);
    printf("source_version ret=%d value=0x%016llx\n", ok, (unsigned long long)v);
    return 0;
}
