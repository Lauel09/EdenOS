/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Differential parity test for KERNEL-VM-MAP-JIT (found by ticket APP-VSCODIUM-7):
 * macOS desktop MAP_JIT virtual memory reservation semantics required by
 * V8 CodeRange initialization in VSCodium / Electron on arm64.
 *
 * Verifies:
 *   1. Initial 1-page PROT_NONE MAP_JIT probe + munmap succeeds.
 *   2. Subsequent 512 MiB PROT_NONE MAP_JIT reservation after munmap succeeds
 *      (must not be blocked by single-JIT-entry embedded policy).
 *   3. Concurrent 128 MiB PROT_NONE MAP_JIT reservation succeeds while the
 *      512 MiB MAP_JIT region is still mapped.
 *   4. mprotect on a page inside the 512 MiB MAP_JIT region to RWX succeeds.
 *   5. Partial munmap head/tail trim of the 512 MiB MAP_JIT region succeeds
 *      and the remaining interior page still permits mprotect to RWX.
 *   6. Direct RWX MAP_JIT reservation with VM_MAKE_TAG(VM_MEMORY_APPLICATION_SPECIFIC_1)
 *      succeeds.
 *   7. MAP_JIT combined with MAP_FIXED is rejected with EINVAL.
 */

#include <errno.h>
#include <mach/vm_statistics.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, int actual, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", name, actual);
    if (actual != expected) {
        g_fails++;
        printf("FAIL: %s actual=%d expected=%d\n", name, actual, expected);
    }
}

int main(void) {
    long ps_raw = sysconf(_SC_PAGESIZE);
    size_t ps = (ps_raw > 0) ? (size_t)ps_raw : 16384u;

    check_eq_int("pagesize_valid", (ps >= 4096u && (ps & (ps - 1u)) == 0u) ? 1 : 0, 1);

    /* 1. Initial 1-page PROT_NONE MAP_JIT probe + munmap (V8 capability probe). */
    errno = 0;
    void *p1 = mmap(NULL, ps, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    int p1_ok = (p1 != MAP_FAILED) ? 1 : 0;
    int p1_err = p1_ok ? 0 : errno;
    check_eq_int("probe1_1page_jit_ok", p1_ok, 1);
    check_eq_int("probe1_1page_jit_errno", p1_err, 0);
    if (p1_ok) {
        int u1 = munmap(p1, ps);
        check_eq_int("probe1_munmap_ok", (u1 == 0) ? 1 : 0, 1);
    } else {
        check_eq_int("probe1_munmap_ok", 0, 1);
    }

    /* 2. 512 MiB PROT_NONE MAP_JIT reservation after unmap (V8 CodeRange). */
    const size_t sz_512m = (size_t)512u * 1024u * 1024u;
    errno = 0;
    void *p2 = mmap(NULL, sz_512m, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    int p2_ok = (p2 != MAP_FAILED) ? 1 : 0;
    int p2_err = p2_ok ? 0 : errno;
    check_eq_int("coderange_512m_jit_ok", p2_ok, 1);
    check_eq_int("coderange_512m_jit_errno", p2_err, 0);

    /* 3. Concurrent 128 MiB PROT_NONE MAP_JIT reservation while 512 MiB is live. */
    const size_t sz_128m = (size_t)128u * 1024u * 1024u;
    errno = 0;
    void *p3 = mmap(NULL, sz_128m, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    int p3_ok = (p3 != MAP_FAILED) ? 1 : 0;
    int p3_err = p3_ok ? 0 : errno;
    check_eq_int("concurrent_128m_jit_ok", p3_ok, 1);
    check_eq_int("concurrent_128m_jit_errno", p3_err, 0);

    /* 4. mprotect a page inside the 512 MiB MAP_JIT region to RWX. */
    if (p2_ok) {
        uint8_t *mid = (uint8_t *)p2 + (2u * ps);
        errno = 0;
        int mp_rwx = mprotect(mid, ps, PROT_READ | PROT_WRITE | PROT_EXEC);
        check_eq_int("mprotect_rwx_in_512m_ok", (mp_rwx == 0) ? 1 : 0, 1);
        check_eq_int("mprotect_rwx_in_512m_errno", (mp_rwx == 0) ? 0 : errno, 0);
    } else {
        check_eq_int("mprotect_rwx_in_512m_ok", 0, 1);
        check_eq_int("mprotect_rwx_in_512m_errno", EINVAL, 0);
    }

    /* 5. Partial munmap head/tail trim of the 512 MiB MAP_JIT region (V8 alignment trim). */
    if (p2_ok) {
        uint8_t *base = (uint8_t *)p2;
        int trim_head = munmap(base, ps);
        int trim_tail = munmap(base + sz_512m - ps, ps);
        check_eq_int("trim_head_ok", (trim_head == 0) ? 1 : 0, 1);
        check_eq_int("trim_tail_ok", (trim_tail == 0) ? 1 : 0, 1);

        errno = 0;
        int mp_post = mprotect(base + (4u * ps), ps, PROT_READ | PROT_WRITE | PROT_EXEC);
        check_eq_int("post_trim_mprotect_rwx_ok", (mp_post == 0) ? 1 : 0, 1);

        int u2 = munmap(base + ps, sz_512m - (2u * ps));
        check_eq_int("coderange_512m_munmap_ok", (u2 == 0) ? 1 : 0, 1);
    } else {
        check_eq_int("trim_head_ok", 0, 1);
        check_eq_int("trim_tail_ok", 0, 1);
        check_eq_int("post_trim_mprotect_rwx_ok", 0, 1);
        check_eq_int("coderange_512m_munmap_ok", 0, 1);
    }

    if (p3_ok) {
        int u3 = munmap(p3, sz_128m);
        check_eq_int("concurrent_128m_munmap_ok", (u3 == 0) ? 1 : 0, 1);
    } else {
        check_eq_int("concurrent_128m_munmap_ok", 0, 1);
    }

    /* 6. Direct RWX MAP_JIT reservation with VM_MAKE_TAG(VM_MEMORY_APPLICATION_SPECIFIC_1). */
    errno = 0;
    void *p4 =
        mmap(NULL, 4u * ps, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT,
             VM_MAKE_TAG(VM_MEMORY_APPLICATION_SPECIFIC_1), 0);
    int p4_ok = (p4 != MAP_FAILED) ? 1 : 0;
    int p4_err = p4_ok ? 0 : errno;
    check_eq_int("tagged_rwx_jit_ok", p4_ok, 1);
    check_eq_int("tagged_rwx_jit_errno", p4_err, 0);
    if (p4_ok) {
        int u4 = munmap(p4, 4u * ps);
        check_eq_int("tagged_rwx_jit_munmap_ok", (u4 == 0) ? 1 : 0, 1);
    } else {
        check_eq_int("tagged_rwx_jit_munmap_ok", 0, 1);
    }

    /* 7. MAP_JIT | MAP_FIXED must be rejected with EINVAL on macOS. */
    void *anchor = mmap(NULL, ps, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (anchor != MAP_FAILED) {
        errno = 0;
        void *pf = mmap(anchor, ps, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_JIT | MAP_FIXED, -1, 0);
        int pf_rejected = (pf == MAP_FAILED) ? 1 : 0;
        int pf_err = pf_rejected ? errno : 0;
        check_eq_int("map_jit_fixed_rejected", pf_rejected, 1);
        check_eq_int("map_jit_fixed_errno_einval", (pf_err == EINVAL) ? 1 : 0, 1);
        munmap(anchor, ps);
    } else {
        check_eq_int("map_jit_fixed_rejected", 0, 1);
        check_eq_int("map_jit_fixed_errno_einval", 0, 1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("KERNEL-VM-MAP-JIT-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
