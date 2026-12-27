// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Booter-kext helpers shared by EdenBoot (uefi_stub.c) and the xnu-loader port
// (xnu-loader/edenos/edenos.c). Pure functions: the includer provides UINTN, UINT8,
// UINT32, UINT64 and CHAR16. Host test: test/booter_kext_test.c.
#ifndef EDENOS_BOOTER_KEXT_H
#define EDENOS_BOOTER_KEXT_H

/* A booter kext blob: the 24-byte _BooterKextFileInfo header, the Info.plist with its
 * NUL, the bundle path with its NUL, then the executable on a 16-byte boundary, the
 * whole padded to a 4 KiB page (Kernel/xnu/libkern/c++/OSKext.cpp:1759-1915). */
typedef struct {
    UINT32 plist_off, plist_len, path_off, path_len, exec_off, exec_len, blob_size;
} booter_kext_layout_t;

static inline booter_kext_layout_t booter_kext_layout(UINT32 plist_size, UINT32 path_chars,
                                                      UINT32 exec_size)
{
    booter_kext_layout_t l;
    UINT32 raw_end;

    l.plist_off = 24u;
    l.plist_len = plist_size + 1u;
    l.path_off  = l.plist_off + l.plist_len;
    l.path_len  = path_chars + 1u;
    l.exec_off  = (l.path_off + l.path_len + 15u) & ~15u;
    l.exec_len  = exec_size;
    raw_end     = exec_size ? l.exec_off + exec_size : l.path_off + l.path_len;
    l.blob_size = (raw_end + 4095u) & ~4095u;
    return l;
}

/* boot_args.ksize for a kernel at kaddr: up to the end of the boot-info block or of the
 * booter data, whichever is higher, rounded up to 2 MiB. */
static inline UINT64 booter_ksize(UINT64 kaddr, UINT64 bootinfo_end, UINT64 booter_end)
{
    UINT64 end = booter_end > bootinfo_end ? booter_end : bootinfo_end;
    return ((end + 0x1FFFFFULL) & ~0x1FFFFFULL) - kaddr;
}

static inline int booter_ranges_overlap(UINT64 a0, UINT64 alen, UINT64 b0, UINT64 blen)
{
    return alen && blen && a0 < b0 + blen && b0 < a0 + alen;
}

/* Field offsets of an EFI_MEMORY_DESCRIPTOR (UEFI 2.x, 7.2): Type u32, PhysicalStart
 * u64 at 8, NumberOfPages u64 at 24, Attribute u64 at 32. */
static inline UINT64 booter_le(const UINT8 *p, unsigned n)
{
    UINT64 v = 0;
    while (n--)
        v = (v << 8) | p[n];
    return v;
}

/* Whether every byte of [start, end) may be overwritten after ExitBootServices: covered
 * by descriptors of loader, boot-services or conventional memory without the runtime
 * attribute. On failure *bad is the first offending address and *bad_type its memory
 * type, or ~0 if the map does not describe it. */
static inline int booter_range_usable(const UINT8 *map, UINTN map_size, UINTN desc_size,
                                      UINT64 start, UINT64 end, UINT64 *bad, UINT32 *bad_type)
{
    UINT64 at = start;

    while (at < end) {
        UINT64 next = 0;
        UINT32 type = ~0u;
        UINTN off;

        for (off = 0; desc_size >= 40 && off + desc_size <= map_size; off += desc_size) {
            const UINT8 *d = map + off;
            UINT64 base = booter_le(d + 8, 8), pages = booter_le(d + 24, 8);
            UINT64 attr = booter_le(d + 32, 8);

            if (at < base || (at - base) >> 12 >= pages)
                continue;
            type = (UINT32)booter_le(d, 4);
            /* 1-4 loader and boot services, 7 conventional */
            if (!(attr >> 63) && ((type >= 1 && type <= 4) || type == 7))
                next = base + (pages << 12);
            break;
        }
        if (next <= at) {
            *bad = at;
            *bad_type = type;
            return 0;
        }
        at = next;
    }
    return 1;
}

/* "<defaults> <file>" with the file's newlines turned into spaces; returns the length. */
static inline UINTN booter_cmdline(char *out, UINTN cap, const char *defaults,
                                   const char *file, UINTN file_len)
{
    UINTN n = 0, i;

    if (!cap)
        return 0;
    for (i = 0; defaults[i] && n + 1 < cap; i++)
        out[n++] = defaults[i];
    if (file_len && n && n + 1 < cap)
        out[n++] = ' ';
    for (i = 0; i < file_len && file[i] && n + 1 < cap; i++)
        out[n++] = (file[i] == '\n' || file[i] == '\r' || file[i] == '\t') ? ' ' : file[i];
    while (n && out[n - 1] == ' ')
        n--;
    out[n] = 0;
    return n;
}

static UINTN ascii_strlen(const char *s)
{
    UINTN n = 0;
    while (s[n]) {
        n++;
    }
    return n;
}

static int ascii_match_at(const char *buf, UINTN len, UINTN pos,
                          const char *lit)
{
    UINTN i = 0;
    while (lit[i]) {
        if (pos + i >= len || buf[pos + i] != lit[i]) {
            return 0;
        }
        i++;
    }
    return 1;
}

static int is_xml_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* Extract <key>CFBundleExecutable</key><string>...</string> from Info.plist,
 * ignoring XML comments.  Returns 1 if CFBundleExecutable is declared (storing
 * the trimmed name in `out`), or 0 for codeless kexts that omit it. */
static int plist_find_executable(const char *plist, UINTN len,
                                 char *out, UINTN out_cap)
{
    UINTN i = 0;
    const char *key_tag = "<key>CFBundleExecutable</key>";
    UINTN key_tag_len = ascii_strlen(key_tag);

    out[0] = 0;
    while (i < len) {
        if (ascii_match_at(plist, len, i, "<!--")) {
            i += 4;
            while (i < len && !ascii_match_at(plist, len, i, "-->")) {
                i++;
            }
            if (i < len) {
                i += 3;
            }
            continue;
        }
        if (ascii_match_at(plist, len, i, key_tag)) {
            UINTN s_start, s_end, n;
            i += key_tag_len;
            while (i < len) {
                if (is_xml_space(plist[i])) {
                    i++;
                } else if (ascii_match_at(plist, len, i, "<!--")) {
                    i += 4;
                    while (i < len && !ascii_match_at(plist, len, i, "-->")) {
                        i++;
                    }
                    if (i < len) {
                        i += 3;
                    }
                } else {
                    break;
                }
            }
            if (!ascii_match_at(plist, len, i, "<string>")) {
                return 0;
            }
            i += 8;
            s_start = i;
            while (i < len && !ascii_match_at(plist, len, i, "</string>")) {
                i++;
            }
            if (i >= len) {
                return 0;
            }
            s_end = i;
            while (s_start < s_end && is_xml_space(plist[s_start])) {
                s_start++;
            }
            while (s_end > s_start && is_xml_space(plist[s_end - 1])) {
                s_end--;
            }
            n = s_end - s_start;
            if (n == 0 || n + 1 > out_cap) {
                return 0;
            }
            for (i = 0; i < n; i++) {
                char c = plist[s_start + i];
                if (c == '/' || c == '\\' || c == '$') {
                    return 0;
                }
                out[i] = c;
            }
            out[n] = 0;
            return 1;
        }
        i++;
    }
    return 0;
}

static CHAR16 u16_tolower(CHAR16 c)
{
    if (c >= 'A' && c <= 'Z') {
        return (CHAR16)(c + ('a' - 'A'));
    }
    return c;
}

static int ends_with_kext_u16(const CHAR16 *name)
{
    UINTN n = 0;
    while (name[n]) {
        n++;
    }
    if (n < 6) {
        return 0;
    }
    return name[n - 5] == '.' &&
           u16_tolower(name[n - 4]) == 'k' &&
           u16_tolower(name[n - 3]) == 'e' &&
           u16_tolower(name[n - 2]) == 'x' &&
           u16_tolower(name[n - 1]) == 't';
}

static int build_u16_exec_path(CHAR16 *out, UINTN cap, const char *prefix,
                               const char *exec_name)
{
    UINTN i = 0, j = 0;
    while (prefix[j]) {
        if (i + 1 >= cap) {
            return 0;
        }
        out[i++] = (CHAR16)(UINT8)prefix[j++];
    }
    j = 0;
    while (exec_name[j]) {
        if (i + 1 >= cap) {
            return 0;
        }
        out[i++] = (CHAR16)(UINT8)exec_name[j++];
    }
    out[i] = 0;
    return 1;
}

static int join_posix_u16(char *out, UINTN cap, const char *dir,
                          const CHAR16 *leaf)
{
    UINTN i = 0, j = 0;
    while (dir[j]) {
        if (i + 1 >= cap) {
            return 0;
        }
        out[i++] = dir[j++];
    }
    if (i == 0 || out[i - 1] != '/') {
        if (i + 1 >= cap) {
            return 0;
        }
        out[i++] = '/';
    }
    j = 0;
    while (leaf[j]) {
        if (i + 1 >= cap || leaf[j] > 0x7Fu) {
            return 0;
        }
        out[i++] = (char)leaf[j++];
    }
    out[i] = 0;
    return 1;
}

#endif
