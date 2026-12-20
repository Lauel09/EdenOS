/*
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 * Darwin / EdenOS runtime OS availability check builtins for libcompiler_rt:
 *   - __isPlatformVersionAtLeast
 *   - __isOSVersionAtLeast
 *   - __isPlatformOrVariantPlatformVersionAtLeast
 */

#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define EDEN_PLATFORM_MACOS       1U
#define EDEN_PLATFORM_MACCATALYST 6U

/* Packed as (1 << 31) | (major << 16) | (minor << 8) | subminor once initialized */
static uint32_t g_cached_os_version = 0;

static int parse_version_triplet(const char *s, uint32_t *maj, uint32_t *min, uint32_t *sub) {
    uint32_t parts[3] = {0, 0, 0};
    int idx = 0;
    int saw_digit = 0;

    if (!s)
        return 0;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
        s++;

    while (*s && idx < 3) {
        if (*s >= '0' && *s <= '9') {
            saw_digit = 1;
            parts[idx] = parts[idx] * 10U + (uint32_t)(*s - '0');
            if (parts[idx] > 0xFFFFU)
                parts[idx] = 0xFFFFU;
        } else if (*s == '.') {
            idx++;
        } else {
            break;
        }
        s++;
    }

    if (!saw_digit)
        return 0;

    *maj = parts[0];
    *min = parts[1] > 0xFFU ? 0xFFU : parts[1];
    *sub = parts[2] > 0xFFU ? 0xFFU : parts[2];
    return 1;
}

static int read_plist_product_version(uint32_t *maj, uint32_t *min, uint32_t *sub) {
    int fd = open("/System/Library/CoreServices/SystemVersion.plist", O_RDONLY);
    if (fd < 0)
        return 0;

    char buf[4096];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';

    const char *key = strstr(buf, "<key>ProductVersion</key>");
    if (!key)
        return 0;
    const char *val = strstr(key, "<string>");
    if (!val)
        return 0;
    val += 8; /* strlen("<string>") */

    return parse_version_triplet(val, maj, min, sub);
}

static uint32_t get_current_os_version_packed(void) {
    uint32_t cached = __atomic_load_n(&g_cached_os_version, __ATOMIC_ACQUIRE);
    if (cached != 0)
        return cached & 0x7FFFFFFFU;

    uint32_t maj = 0, min = 0, sub = 0;
    int ok = 0;

    char ver_str[64];
    size_t len = sizeof(ver_str) - 1;
    if (sysctlbyname("kern.osproductversion", ver_str, &len, NULL, 0) == 0 && len > 0) {
        ver_str[len < sizeof(ver_str) ? len : sizeof(ver_str) - 1] = '\0';
        ok = parse_version_triplet(ver_str, &maj, &min, &sub);
    }

    if (!ok) {
        ok = read_plist_product_version(&maj, &min, &sub);
    }

    if (!ok) {
        /* Fallback to macOS 15.0.0 if neither sysctl nor plist is populated */
        maj = 15;
        min = 0;
        sub = 0;
    }

    uint32_t packed = ((maj & 0x7FFFU) << 16) | ((min & 0xFFU) << 8) | (sub & 0xFFU);
    __atomic_store_n(&g_cached_os_version, packed | 0x80000000U, __ATOMIC_RELEASE);
    return packed;
}

int32_t __isPlatformVersionAtLeast(uint32_t Platform, uint32_t Major,
                                   uint32_t Minor, uint32_t Subminor) {
    if (Platform != EDEN_PLATFORM_MACOS && Platform != EDEN_PLATFORM_MACCATALYST)
        return 0;

    uint32_t cur = get_current_os_version_packed();
    uint32_t cur_maj = (cur >> 16) & 0x7FFFU;
    uint32_t cur_min = (cur >> 8) & 0xFFU;
    uint32_t cur_sub = cur & 0xFFU;

    if (cur_maj != Major)
        return cur_maj > Major ? 1 : 0;
    if (cur_min != Minor)
        return cur_min > Minor ? 1 : 0;
    return cur_sub >= Subminor ? 1 : 0;
}

int32_t __isOSVersionAtLeast(int32_t Major, int32_t Minor, int32_t Subminor) {
    if (Major < 0 || Minor < 0 || Subminor < 0)
        return 1;
    return __isPlatformVersionAtLeast(EDEN_PLATFORM_MACOS,
                                      (uint32_t)Major,
                                      (uint32_t)Minor,
                                      (uint32_t)Subminor);
}

int32_t __isPlatformOrVariantPlatformVersionAtLeast(
    uint32_t Platform, uint32_t Major, uint32_t Minor, uint32_t Subminor,
    uint32_t Platform2, uint32_t Major2, uint32_t Minor2, uint32_t Subminor2) {
    if (__isPlatformVersionAtLeast(Platform, Major, Minor, Subminor))
        return 1;
    return __isPlatformVersionAtLeast(Platform2, Major2, Minor2, Subminor2);
}
