/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Mach-O architecture validator for DiskImageMounter.app.
 * Checks thin (MH_MAGIC_64 / MH_CIGAM_64 / MH_MAGIC) and universal
 * (FAT_MAGIC / FAT_CIGAM / FAT_MAGIC_64 / FAT_CIGAM_64) Mach-O headers
 * against the running CPU architecture.
 */

#include "macho_arch.h"

#include <fcntl.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <mach/machine.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static uint32_t swap32(uint32_t v) {
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

static const char *cputype_to_name(cpu_type_t ct) {
    switch (ct) {
        case CPU_TYPE_ARM64:  return "arm64";
        case CPU_TYPE_X86_64: return "x86_64";
        case CPU_TYPE_X86:    return "i386";
        case CPU_TYPE_ARM:    return "arm";
        case CPU_TYPE_POWERPC:   return "ppc";
        case CPU_TYPE_POWERPC64: return "ppc64";
        default:              return "unknown";
    }
}

static cpu_type_t host_cpu_type(void) {
#if defined(__aarch64__) || defined(__arm64__)
    return CPU_TYPE_ARM64;
#elif defined(__x86_64__)
    return CPU_TYPE_X86_64;
#else
    return CPU_TYPE_ANY;
#endif
}

const char *macho_current_arch_name(void) {
    return cputype_to_name(host_cpu_type());
}

static void append_arch(char *dst, size_t dst_size, const char *name) {
    if (!name || !name[0]) return;
    if (strstr(dst, name) != NULL) return;
    size_t len = strlen(dst);
    if (len > 0 && len + 2 < dst_size) {
        strncat(dst, ", ", dst_size - len - 1);
        len = strlen(dst);
    }
    if (len + strlen(name) + 1 < dst_size) {
        strncat(dst, name, dst_size - len - 1);
    }
}

int macho_validate_executable(const char *exec_path, macho_arch_result_t *res) {
    memset(res, 0, sizeof(*res));
    cpu_type_t want = host_cpu_type();
    snprintf(res->expected_arch, sizeof(res->expected_arch), "%s", cputype_to_name(want));

    int fd = open(exec_path, O_RDONLY);
    if (fd < 0) {
        snprintf(res->warning, sizeof(res->warning), "Cannot open executable: %s", exec_path);
        return -1;
    }

    uint32_t hdr[2];
    ssize_t n = pread(fd, hdr, sizeof(hdr), 0);
    if (n < (ssize_t)sizeof(hdr)) {
        close(fd);
        snprintf(res->warning, sizeof(res->warning), "Executable too small to be a Mach-O binary");
        return 0;
    }

    uint32_t magic = hdr[0];

    if (magic == MH_MAGIC_64 || magic == MH_MAGIC) {
        res->is_macho = true;
        cpu_type_t ct = (cpu_type_t)hdr[1];
        append_arch(res->found_archs, sizeof(res->found_archs), cputype_to_name(ct));
        res->matches_host = (ct == want);
    } else if (magic == MH_CIGAM_64 || magic == MH_CIGAM) {
        res->is_macho = true;
        cpu_type_t ct = (cpu_type_t)swap32(hdr[1]);
        append_arch(res->found_archs, sizeof(res->found_archs), cputype_to_name(ct));
        res->matches_host = (ct == want);
    } else if (magic == FAT_MAGIC || magic == FAT_CIGAM ||
               magic == FAT_MAGIC_64 || magic == FAT_CIGAM_64) {
        res->is_macho = true;
        bool is_64 = (magic == FAT_MAGIC_64 || magic == FAT_CIGAM_64);
        bool swapped = (magic == FAT_CIGAM || magic == FAT_CIGAM_64);
        uint32_t nfat = swapped ? swap32(hdr[1]) : hdr[1];
        if (nfat > 32) nfat = 32;
        size_t entry_sz = is_64 ? sizeof(struct fat_arch_64) : sizeof(struct fat_arch);
        for (uint32_t i = 0; i < nfat; i++) {
            uint8_t entry[32];
            if (pread(fd, entry, entry_sz, (off_t)(8 + (size_t)i * entry_sz)) != (ssize_t)entry_sz) {
                break;
            }
            uint32_t raw_ct = 0;
            memcpy(&raw_ct, entry, sizeof(raw_ct));
            cpu_type_t ct = (cpu_type_t)(swapped ? swap32(raw_ct) : raw_ct);
            append_arch(res->found_archs, sizeof(res->found_archs), cputype_to_name(ct));
            if (ct == want) res->matches_host = true;
        }
    } else {
        res->is_macho = false;
        res->matches_host = false;
        snprintf(res->found_archs, sizeof(res->found_archs), "non-macho");
        snprintf(res->warning, sizeof(res->warning),
                 "Executable is not a Mach-O binary (magic 0x%08x)", magic);
    }

    close(fd);

    if (res->is_macho && !res->matches_host) {
        snprintf(res->warning, sizeof(res->warning),
                 "Architecture mismatch: app is built for %s, but this system is %s",
                 res->found_archs[0] ? res->found_archs : "unknown",
                 res->expected_arch);
    }
    return 0;
}
