/*
 * D7 macho_* / _dyld_shared_cache_contains_path probe.
 * Self-contained: builds its own thin/fat Mach-O inputs so identical bytes
 * are used on host and guest (no dependence on host universal binaries).
 * Prints one deterministic line per check; guest output must equal host.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>

#include <mach-o/loader.h>
#include <mach-o/fat.h>
#include <mach-o/utils.h>
#include <mach-o/dyld.h>

/* Private SPI prototype (Apple mach-o/utils_priv.h; not in the host SDK). */
extern const char* macho_dylib_install_name(const struct mach_header* mh);
extern bool _dyld_shared_cache_contains_path(const char* path);

static void put32(unsigned char* p, uint32_t v) {
    p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; p[2] = (v >> 16) & 0xff; p[3] = (v >> 24) & 0xff;
}
static void put32be(unsigned char* p, uint32_t v) {
    p[0] = (v >> 24) & 0xff; p[1] = (v >> 16) & 0xff; p[2] = (v >> 8) & 0xff; p[3] = v & 0xff;
}

/* Minimal valid 64-bit Mach-O: header + one LC_BUILD_VERSION (platform macOS).
 * 32-byte header + 24-byte load command = 56 bytes. */
static void build_thin(unsigned char* p, cpu_type_t type, cpu_subtype_t subtype, uint32_t filetype) {
    memset(p, 0, 56);
    put32(p, MH_MAGIC_64);
    put32(p + 4, (uint32_t)type);
    put32(p + 8, (uint32_t)subtype);
    put32(p + 12, filetype);
    put32(p + 16, 1);       /* ncmds */
    put32(p + 20, 24);      /* sizeofcmds */
    put32(p + 24, 0);       /* flags */
    put32(p + 32, LC_BUILD_VERSION);
    put32(p + 36, 24);      /* cmdsize */
    put32(p + 40, 1);       /* PLATFORM_MACOS */
    put32(p + 44, 0x000c0000); /* minos 12.0 */
    put32(p + 48, 0x000c0000); /* sdk 12.0 */
    put32(p + 52, 0);       /* ntools */
}

static void write_file(const char* path, const unsigned char* buf, size_t len) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror("open"); exit(2); }
    if (write(fd, buf, len) != (ssize_t)len) { perror("write"); exit(2); }
    close(fd);
}

static const char* aname(const struct mach_header* mh) {
    const char* s = macho_arch_name_for_mach_header(mh);
    return s ? s : "(null)";
}

static void test_slices(const char* label, const char* path) {
    __block int slices = 0;
    int rc = macho_for_each_slice(path, ^(const struct mach_header* slice, uint64_t off, size_t size, bool* stop) {
        printf("%s for_each_slice[%d] arch=%s off=%llu size=%lu\n",
               label, slices, aname(slice), (unsigned long long)off, (unsigned long)size);
        ++slices;
    });
    printf("%s for_each_slice rc=%d slices=%d\n", label, rc, slices);
}

static void test_best(const char* label, const char* path) {
    __block int called = 0;
    int rc = macho_best_slice(path, ^(const struct mach_header* slice, uint64_t off, size_t size) {
        printf("%s best_slice arch=%s off=%llu size=%lu\n",
               label, aname(slice), (unsigned long long)off, (unsigned long)size);
        ++called;
    });
    printf("%s best_slice rc=%d called=%d\n", label, rc, called);
}

int main(void) {
    unsigned char t1[56], t2[56];
    build_thin(t1, CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, MH_EXECUTE);
    build_thin(t2, CPU_TYPE_ARM64, CPU_SUBTYPE_ARM64_ALL, MH_EXECUTE);
    write_file("/tmp/D7-thin-x86_64", t1, sizeof(t1));
    write_file("/tmp/D7-thin-arm64", t2, sizeof(t2));

    /* Fat file: two page-aligned 56-byte slices.  The arm64 slice must be
     * 16K-aligned (Apple's validation uses 16K pages for arm64). */
    unsigned char* fat = (unsigned char*)calloc(0x4000 + 56, 1);
    put32be(fat, FAT_MAGIC);
    put32be(fat + 4, 2);
    put32be(fat + 8, (uint32_t)CPU_TYPE_X86_64);
    put32be(fat + 12, (uint32_t)CPU_SUBTYPE_X86_64_ALL);
    put32be(fat + 16, 0x1000); put32be(fat + 20, 56); put32be(fat + 24, 12);
    put32be(fat + 28, (uint32_t)CPU_TYPE_ARM64);
    put32be(fat + 32, (uint32_t)CPU_SUBTYPE_ARM64_ALL);
    put32be(fat + 36, 0x4000); put32be(fat + 40, 56); put32be(fat + 44, 14);
    memcpy(fat + 0x1000, t1, 56);
    memcpy(fat + 0x4000, t2, 56);
    write_file("/tmp/D7-fat", fat, 0x4000 + 56);
    free(fat);

    test_slices("thin-x86_64", "/tmp/D7-thin-x86_64");
    test_slices("thin-arm64", "/tmp/D7-thin-arm64");
    test_slices("fat", "/tmp/D7-fat");
    test_slices("notmacho", "/etc/hosts");
    /* best_slice is arch-sensitive: only x86_64 and non-Mach-O are stable. */
    test_best("thin-x86_64", "/tmp/D7-thin-x86_64");
    test_best("notmacho", "/etc/hosts");

    cpu_type_t t = 0; cpu_subtype_t s = 0;
    printf("cpu_type x86_64 ret=%d type=%d sub=%d\n",
           macho_cpu_type_for_arch_name("x86_64", &t, &s), t, s);
    t = 0; s = 0;
    printf("cpu_type arm64 ret=%d type=%d sub=%d\n",
           macho_cpu_type_for_arch_name("arm64", &t, &s), t, s);
    t = 0; s = 0;
    printf("cpu_type bogus ret=%d type=%d sub=%d\n",
           macho_cpu_type_for_arch_name("bogus-arch", &t, &s), t, s);

    printf("arch_name x86_64=%s\n", macho_arch_name_for_cpu_type(CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL) ?: "(null)");
    printf("arch_name bogus=%s\n", macho_arch_name_for_cpu_type((cpu_type_t)0x12345678, 0) ?: "(null)");

    const char* iname = macho_dylib_install_name((const struct mach_header*)(uintptr_t)t1);
    printf("install_name non-dylib=%s\n", iname ? iname : "(null)");

    /* Only paths that are unambiguously absent from any shared cache on both
     * host and guest are used here, so guest output can equal host output. */
    printf("cache_contains /tmp/D7-fat=%d\n", _dyld_shared_cache_contains_path("/tmp/D7-fat"));
    printf("cache_contains /definitely/not/here=%d\n", _dyld_shared_cache_contains_path("/definitely/not/here"));
    return 0;
}
