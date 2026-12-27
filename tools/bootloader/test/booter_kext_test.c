// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Host test of the pure loader helpers: ../booter_kext.h and ../xnu-loader/edenos/dt_flatten.h.
//   sh tools/fleet/verify-code.sh --asan tools/bootloader/test/booter_kext_test.c
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef size_t UINTN;
typedef uint8_t UINT8;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef uint16_t CHAR16;

#include "../booter_kext.h"

#define DT_MAX_NAME 32
typedef struct DeviceTreeNode {
    UINT32 nProperties, nChildren;
    struct DeviceTreeNodeProperty **properties;
    struct DeviceTreeNode **children;
} DeviceTreeNode;
typedef struct DeviceTreeNodeProperty {
    char name[DT_MAX_NAME];
    UINT32 length;
    void *value;
} DeviceTreeNodeProperty;

#include "../xnu-loader/edenos/dt_flatten.h"

static void test_layout(void)
{
    booter_kext_layout_t l = booter_kext_layout(100, 10, 5000);
    assert(l.plist_off == 24 && l.plist_len == 101);
    assert(l.path_off == 125 && l.path_len == 11);
    assert(l.exec_off == 144 && l.exec_len == 5000);
    assert(l.blob_size == 8192);
    /* codeless: nothing after the path */
    l = booter_kext_layout(4096 - 24 - 1 - 2, 1, 0);
    assert(l.exec_len == 0 && l.blob_size == 4096);
    l = booter_kext_layout(4096 - 24 - 1 - 1, 1, 0);
    assert(l.blob_size == 8192);
}

static void test_ksize(void)
{
    assert(booter_ksize(0x100000, 0x4020000, 0) == 0x4200000 - 0x100000);
    assert(booter_ksize(0x100000, 0x4020000, 0x5000001) == 0x5200000 - 0x100000);
    assert(booter_ksize(0x100000, 0x4020000, 0x4200000) == 0x4200000 - 0x100000);
}

static void test_cmdline(void)
{
    char out[32];
    assert(booter_cmdline(out, sizeof(out), "-v", "a=1\r\nb\t\n\n", 9) == 9);
    assert(!strcmp(out, "-v a=1  b"));
    assert(booter_cmdline(out, sizeof(out), "-v", NULL, 0) == 2 && !strcmp(out, "-v"));
    assert(booter_cmdline(out, sizeof(out), "", "x", 1) == 1 && !strcmp(out, "x"));
    /* file stops at a NUL */
    assert(booter_cmdline(out, sizeof(out), "-v", "a\0b", 3) == 4 && !strcmp(out, "-v a"));
    for (UINTN cap = 0; cap <= 8; cap++) {
        char *p = malloc(cap ? cap : 1);
        assert(p);
        UINTN n = booter_cmdline(p, cap, "-v debug", "serial=3", 8);
        assert(!cap || (n < cap && p[n] == 0));
        free(p);
    }
}

/* every prefix runs in a buffer of exactly its length, so ASan sees an over-read */
static int find(const char *plist, char *name, UINTN cap)
{
    for (UINTN len = 0; len < strlen(plist); len++) {
        char *p = malloc(len ? len : 1);
        assert(p);
        memcpy(p, plist, len);
        plist_find_executable(p, len, name, cap);
        free(p);
    }
    return plist_find_executable(plist, strlen(plist), name, cap);
}

static void test_plist(void)
{
    char name[8];
    assert(find("<key>CFBundleExecutable</key>\n <string> Foo </string>", name, 8) && !strcmp(name, "Foo"));
    assert(find("<!-- <key>CFBundleExecutable</key><string>No</string> -->"
                "<key>CFBundleExecutable</key><!--c--><string>Yes</string>", name, 8) && !strcmp(name, "Yes"));
    assert(!find("<key>CFBundleName</key><string>Foo</string>", name, 8) && !name[0]);
    assert(!find("<key>CFBundleExecutable</key><integer>1</integer>", name, 8));
    assert(!find("<key>CFBundleExecutable</key><string></string>", name, 8));
    assert(!find("<key>CFBundleExecutable</key><string>../x</string>", name, 8));
    assert(find("<key>CFBundleExecutable</key><string>1234567</string>", name, 8));
    assert(!find("<key>CFBundleExecutable</key><string>12345678</string>", name, 8));
}

static void desc(UINT8 *d, UINT32 type, UINT64 base, UINT64 pages, UINT64 attr)
{
    memset(d, 0, 48);
    memcpy(d, &type, 4);
    memcpy(d + 8, &base, 8);
    memcpy(d + 24, &pages, 8);
    memcpy(d + 32, &attr, 8);
}

static void test_range(void)
{
    UINT8 *map = malloc(4 * 48);
    assert(map);
    UINT64 bad = 0;
    UINT32 type = 0;
    /* out of order, as firmware maps may be */
    desc(map, 4, 0x200000, 0x100, 0);              /* boot services data */
    desc(map + 48, 7, 0x100000, 0x100, 0);         /* conventional */
    desc(map + 96, 10, 0x300000, 1, 0);            /* ACPI NVS */
    desc(map + 144, 7, 0x302000, 1, 1ULL << 63);   /* runtime */
#define USABLE(a, b) booter_range_usable(map, 4 * 48, 48, a, b, &bad, &type)
    assert(USABLE(0x100000, 0x300000));
    assert(!USABLE(0x100000, 0x301000) && bad == 0x300000 && type == 10);
    assert(!USABLE(0x302000, 0x303000) && bad == 0x302000 && type == 7);
    assert(!USABLE(0xff000, 0x101000) && bad == 0xff000 && type == ~0u);
    assert(!USABLE(0x301000, 0x302000) && type == ~0u);
    assert(!booter_range_usable(map, 4 * 48, 0, 0x100000, 0x101000, &bad, &type));
    free(map);

    assert(booter_ranges_overlap(0, 2, 1, 1));
    assert(!booter_ranges_overlap(0, 1, 1, 1));
    assert(!booter_ranges_overlap(0, 0, 0, 1));
}

static void test_devtree(void)
{
    char value[5] = "abcd";
    DeviceTreeNodeProperty prop = { "name", 5, value };
    DeviceTreeNodeProperty *props[] = { &prop };
    DeviceTreeNode child = { 1, 0, props, NULL };
    DeviceTreeNode *kids[] = { &child, &child };
    DeviceTreeNode root = { 1, 2, props, kids };
    UINTN need = dt_flat_need(&root);

    assert(need == 3 * (8 + 36 + 8));
    for (UINTN cap = 0; cap <= need; cap++) {
        UINT8 *buf = malloc(cap ? cap : 1);
        assert(buf);
        UINTN off = 0;
        assert(dt_flatten_bounded(&root, buf, cap, &off) == (cap == need));
        assert(off <= cap);
        if (cap == need) {
            UINT32 v;
            assert(off == need);
            memcpy(&v, buf + 4, 4);
            assert(v == 2);
            assert(!memcmp(buf + 8 + 36, "abcd\0\0\0\0", 8));
        }
        free(buf);
    }
    /* a length that would wrap 32-bit padding */
    prop.length = 0xfffffffd;
    {
        UINT8 buf[64];
        UINTN off = 0;
        assert(!dt_flatten_bounded(&child, buf, sizeof(buf), &off));
    }
}

int main(void)
{
    test_layout();
    test_ksize();
    test_cmdline();
    test_plist();
    test_range();
    test_devtree();
    puts("booter_kext_test: PASS");
    return 0;
}
