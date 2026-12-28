/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #311: CFBundleIsExecutableLoadable reads thin and universal Mach-O. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static void put32(uint8_t *p, uint32_t v, int le) {
    if (le) {
        p[0] = (uint8_t)v;
        p[1] = (uint8_t)(v >> 8);
        p[2] = (uint8_t)(v >> 16);
        p[3] = (uint8_t)(v >> 24);
    } else {
        p[0] = (uint8_t)(v >> 24);
        p[1] = (uint8_t)(v >> 16);
        p[2] = (uint8_t)(v >> 8);
        p[3] = (uint8_t)v;
    }
}
static size_t mh64(uint8_t *p, uint32_t cpu, int le) {
    put32(p, 0xfeedfacf, le);
    put32(p + 4, cpu, le);
    put32(p + 8, 0, le);
    put32(p + 12, 2, le);
    put32(p + 16, 0, le);
    put32(p + 20, 0, le);
    put32(p + 24, 0, le);
    put32(p + 28, 0, le);
    return 32;
}
static size_t mh32(uint8_t *p, uint32_t cpu, int le) {
    put32(p, 0xfeedface, le);
    put32(p + 4, cpu, le);
    put32(p + 8, 0, le);
    put32(p + 12, 2, le);
    put32(p + 16, 0, le);
    put32(p + 20, 0, le);
    put32(p + 24, 0, le);
    return 28;
}
static size_t make_fat32(uint8_t *p, int hdr_le, const uint32_t *cpus, int ncpus, int truncate) {
    put32(p, 0xcafebabe, hdr_le);
    put32(p + 4, (uint32_t)ncpus, hdr_le);
    size_t off = 8 + 20 * (size_t)ncpus;
    for (int i = 0; i < ncpus; i++) {
        uint8_t *e = p + 8 + 20 * i;
        put32(e, cpus[i], hdr_le);
        put32(e + 4, 0, hdr_le);
        put32(e + 8, (uint32_t)off, hdr_le);
        put32(e + 12, 32, hdr_le);
        put32(e + 16, 0, hdr_le);
        mh64(p + off, cpus[i], 1);
        off += 32;
    }
    return truncate ? 20 : off;
}

static int expect_arm64(void) {
#if defined(__arm64__) || defined(__aarch64__)
    return 1;
#else
    return 0;
#endif
}

static int expect_x86_64(void) {
#if defined(__x86_64__)
    return 1;
#elif defined(__arm64__) || defined(__aarch64__)
    return access("/Library/Apple/usr/libexec/oah/runtime", F_OK) == 0;
#else
    return 0;
#endif
}

static CFBundleRef make_bundle(const char *root, const char *name, const uint8_t *data,
                               size_t len) {
    char basedir[512], dir[512], path[640], plist[640], bundle[512];
    mkdir(root, 0755);
    snprintf(bundle, sizeof(bundle), "%s/%s.bundle", root, name);
    mkdir(bundle, 0755);
    snprintf(basedir, sizeof(basedir), "%s/Contents", bundle);
    mkdir(basedir, 0755);
    snprintf(dir, sizeof(dir), "%s/MacOS", basedir);
    mkdir(dir, 0755);
    snprintf(plist, sizeof(plist), "%s/Info.plist", basedir);
    FILE *f = fopen(plist, "wb");
    if (f) {
        fprintf(f,
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<plist version=\"1.0\"><dict><key>CFBundleExecutable</key>"
                "<string>%s</string></dict></plist>\n",
                name);
        fclose(f);
    }
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (f) {
        if (len && data)
            fwrite(data, 1, len, f);
        fclose(f);
    }
    chmod(path, 0755);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)bundle, (CFIndex)strlen(bundle), true);
    CFBundleRef b = url ? CFBundleCreate(kCFAllocatorDefault, url) : NULL;
    if (url)
        CFRelease(url);
    return b;
}

static int loadable(const char *root, const char *name, const uint8_t *data, size_t len) {
    CFBundleRef b = make_bundle(root, name, data, len);
    int v = b ? (CFBundleIsExecutableLoadable(b) ? 1 : 0) : -1;
    if (b)
        CFRelease(b);
    return v;
}

int main(void) {
    char root[256];
    snprintf(root, sizeof(root), "/tmp/eden-cfbundle-%d", (int)getpid());
    uint8_t buf[1024];
    memset(buf, 0, sizeof(buf));
    size_t n;

    n = mh64(buf, 0x0100000c, 1);
    check("thin_arm64", loadable(root, "arm64", buf, n) == expect_arm64());
    n = mh64(buf, 0x01000007, 1);
    check("thin_x86_64", loadable(root, "x86_64", buf, n) == expect_x86_64());
    memset(buf, 0, sizeof(buf));
    n = mh64(buf, 0x0100000c, 0);
    check("thin_arm64_big_endian", loadable(root, "arm64be", buf, n) == expect_arm64());
    memset(buf, 0, sizeof(buf));
    n = mh32(buf, 7, 1);
    check("thin_i386", loadable(root, "i386", buf, n) == 0);
    memset(buf, 0, sizeof(buf));
    n = mh32(buf, 18, 0);
    check("thin_ppc", loadable(root, "ppc", buf, n) == 0);
    check("thin_truncated", loadable(root, "trunc", buf, 12) == 0);
    check("empty_file", loadable(root, "empty", buf, 0) == 0);
    memset(buf, 0, sizeof(buf));
    uint32_t armx86[2] = {0x0100000c, 0x01000007};
    n = make_fat32(buf, 0, armx86, 2, 0);
    check("fat32_big_endian", loadable(root, "fat32", buf, n) == 1);
    memset(buf, 0, sizeof(buf));
    n = make_fat32(buf, 1, armx86, 2, 0);
    check("fat32_little_endian", loadable(root, "fat32le", buf, n) == 1);
    memset(buf, 0, sizeof(buf));
    uint32_t ppcx86[2] = {18, 7};
    n = make_fat32(buf, 0, ppcx86, 2, 0);
    check("fat32_other_cpus", loadable(root, "fatother", buf, n) == 0);
    memset(buf, 0, sizeof(buf));
    n = make_fat32(buf, 0, armx86, 2, 1);
    check("fat32_truncated", loadable(root, "fattrunct", buf, n) == 0);
    check("arch_arm64", CFBundleIsArchitectureLoadable(0x0100000c) == expect_arm64());
    check("arch_x86_64", CFBundleIsArchitectureLoadable(0x01000007) == expect_x86_64());
    check("arch_i386", CFBundleIsArchitectureLoadable(7) == 0);
    check("arch_ppc", CFBundleIsArchitectureLoadable(18) == 0);
    printf("CHECKS=%d\nFAILS=%d\nCF-CFBUNDLE-LOADABLE-PROBE-DONE\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
