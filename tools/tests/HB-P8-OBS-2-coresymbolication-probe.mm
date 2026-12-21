/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-OBS-2-coresymbolication-probe.mm
 * Host-first & dual-arch (arm64 + amd64) parity probe for
 * PrivateFrameworks/CoreSymbolication.framework.
 *
 * Works identically against:
 *   - macOS host /System/Library/PrivateFrameworks/CoreSymbolication.framework
 *   - EdenOS arm64 & amd64 /System/Library/PrivateFrameworks/CoreSymbolication.framework
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <mach/mach.h>
#include <mach/machine.h>
#include <CoreFoundation/CoreFoundation.h>

#include "CoreSymbolication.h"

/* _Static_assert ABI layout checks */
_Static_assert(sizeof(CSTypeRef) == 16, "CSTypeRef must be 16 bytes");
_Static_assert(sizeof(CSRange) == 16, "CSRange must be 16 bytes");
_Static_assert(sizeof(CSArchitecture) == 8, "CSArchitecture must be 8 bytes");
_Static_assert(kCSNow == 0x80000000ULL, "kCSNow must be 0x80000000");

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char *name) {
    if (cond) {
        printf("PASS: %s\n", name);
        g_pass++;
    } else {
        printf("FAIL: %s\n", name);
        g_fail++;
    }
}

/* Live probe target functions */
extern "C" {
__attribute__((noinline, used))
int probe_c_function(int x) {
    volatile int y = x * 3 + 11;
    return y;
}
}

namespace probe_ns {
__attribute__((noinline, used))
int cpp_target_fn(int a, double b) {
    volatile int r = a + (int)(b * 2.0);
    return r;
}
}

static bool has_nonzero_uuid(const CFUUIDBytes *u) {
    if (!u) return false;
    const uint8_t *p = reinterpret_cast<const uint8_t *>(u);
    for (int i = 0; i < 16; ++i) {
        if (p[i] != 0) return true;
    }
    return false;
}

static bool ends_with(const char *s, const char *suffix) {
    if (!s || !suffix) return false;
    size_t sl = strlen(s), sufl = strlen(suffix);
    if (sl < sufl) return false;
    return strcmp(s + sl - sufl, suffix) == 0;
}

struct ThreadTestCtx {
    CSSymbolicatorRef live_sym;
    uint64_t live_c_addr;
    uint64_t live_cpp_addr;
    CSSymbolicatorRef dsym_sym;
    uint64_t dsym_c_addr;
    uint32_t expected_c_line;
    int failures;
};

static void *mt_worker(void *arg) {
    auto *ctx = static_cast<ThreadTestCtx *>(arg);
    int fails = 0;
    for (int i = 0; i < 200; ++i) {
        CSRetain(ctx->live_sym);
        CSSymbolRef s1 = CSSymbolicatorGetSymbolWithAddressAtTime(ctx->live_sym, ctx->live_c_addr, kCSNow);
        const char *n1 = CSSymbolGetName(s1);
        if (!n1 || strcmp(n1, "probe_c_function") != 0) fails++;

        CSSymbolRef s2 = CSSymbolicatorGetSymbolWithAddressAtTime(ctx->live_sym, ctx->live_cpp_addr, kCSNow);
        const char *n2 = CSSymbolGetName(s2);
        if (!n2 || strstr(n2, "cpp_target_fn") == nullptr) fails++;
        CSRelease(ctx->live_sym);

        if (!CSIsNull(ctx->dsym_sym)) {
            CSRetain(ctx->dsym_sym);
            CSSymbolRef s3 = CSSymbolicatorGetSymbolWithAddressAtTime(ctx->dsym_sym, ctx->dsym_c_addr, kCSNow);
            const char *n3 = CSSymbolGetName(s3);
            if (!n3 || strcmp(n3, "fixture_c_add") != 0) fails++;

            CSSourceInfoRef si = CSSymbolicatorGetSourceInfoWithAddressAtTime(ctx->dsym_sym, ctx->dsym_c_addr, kCSNow);
            if (CSIsNull(si) || CSSourceInfoGetLineNumber(si) != ctx->expected_c_line) fails++;
            CSRelease(ctx->dsym_sym);
        }
    }
    ctx->failures = fails;
    return nullptr;
}

static cpu_type_t current_cpu_type() {
#if defined(__aarch64__) || defined(__arm64__)
    return CPU_TYPE_ARM64;
#elif defined(__x86_64__)
    return CPU_TYPE_X86_64;
#else
    return CPU_TYPE_ANY;
#endif
}

int main(int argc, char **argv) {
    /* Prevent optimizer from dropping target functions */
    volatile int sink = probe_c_function(5) + probe_ns::cpp_target_fn(2, 3.5);
    (void)sink;

    const char *unstripped_path = nullptr;
    const char *stripped_nodsym_path = nullptr;
    const char *stripped_dsym_path = nullptr;
    const char *mismatch_path = nullptr;
    uint64_t c_off = 0;
    uint64_t cpp_off = 0;
    uint32_t c_line = 0;
    uint32_t cpp_line = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--unstripped") == 0 && i + 1 < argc) unstripped_path = argv[++i];
        else if (strcmp(argv[i], "--stripped-nodsym") == 0 && i + 1 < argc) stripped_nodsym_path = argv[++i];
        else if (strcmp(argv[i], "--stripped-dsym") == 0 && i + 1 < argc) stripped_dsym_path = argv[++i];
        else if (strcmp(argv[i], "--mismatch") == 0 && i + 1 < argc) mismatch_path = argv[++i];
        else if (strcmp(argv[i], "--c-off") == 0 && i + 1 < argc) c_off = strtoull(argv[++i], nullptr, 0);
        else if (strcmp(argv[i], "--cpp-off") == 0 && i + 1 < argc) cpp_off = strtoull(argv[++i], nullptr, 0);
        else if (strcmp(argv[i], "--c-line") == 0 && i + 1 < argc) c_line = (uint32_t)strtoul(argv[++i], nullptr, 0);
        else if (strcmp(argv[i], "--cpp-line") == 0 && i + 1 < argc) cpp_line = (uint32_t)strtoul(argv[++i], nullptr, 0);
    }

    /* 1. ABI Layout & Lifecycle */
    check(sizeof(CSTypeRef) == 16 && sizeof(CSRange) == 16 && kCSNow == 0x80000000ULL,
          "abi.layout_and_constants");
    check(CSIsNull(kCSNull), "lifecycle.null_is_null");
    check(CSEqual(kCSNull, kCSNull), "lifecycle.null_equals_null");
    CSRelease(kCSNull); /* must be safe no-op */
    check(CSIsNull(CSRetain(kCSNull)), "lifecycle.retain_null_returns_null");

    /* 2. Live Self-Process Symbolication via Pid & Task */
    CSSymbolicatorRef sym_pid = CSSymbolicatorCreateWithPid(getpid());
    check(!CSIsNull(sym_pid), "live.create_with_pid");

    CSSymbolicatorRef sym_task = CSSymbolicatorCreateWithTask(mach_task_self());
    check(!CSIsNull(sym_task), "live.create_with_task");

    /* Refcount retain/release safety */
    CSSymbolicatorRef sym_ret = CSRetain(sym_task);
    check(CSEqual(sym_ret, sym_task), "lifecycle.retain_preserves_equality");
    CSRelease(sym_ret);
    check(!CSIsNull(sym_task), "lifecycle.release_balanced");

    /* Enumerate symbol owners */
    __block int owner_count = 0;
    CSSymbolicatorForeachSymbolOwnerAtTime(sym_task, kCSNow, ^int(CSSymbolOwnerRef o) {
        if (!CSIsNull(o)) owner_count++;
        return 0;
    });
    check(owner_count > 0, "live.foreach_symbol_owner_nonzero");

    uint64_t c_addr = (uint64_t)(uintptr_t)&probe_c_function;
    uint64_t cpp_addr = (uint64_t)(uintptr_t)&probe_ns::cpp_target_fn;

    CSSymbolOwnerRef self_owner = CSSymbolicatorGetSymbolOwnerWithAddressAtTime(sym_task, c_addr, kCSNow);
    check(!CSIsNull(self_owner), "live.get_owner_with_address");
    check(CSSymbolOwnerGetName(self_owner) != nullptr && strlen(CSSymbolOwnerGetName(self_owner)) > 0,
          "live.owner_name_nonempty");
    check(CSSymbolOwnerGetPath(self_owner) != nullptr && strlen(CSSymbolOwnerGetPath(self_owner)) > 0,
          "live.owner_path_nonempty");
    const CFUUIDBytes *self_uuid = CSSymbolOwnerGetCFUUIDBytes(self_owner);
    check(has_nonzero_uuid(self_uuid), "live.owner_uuid_nonzero");
    uint64_t self_base = CSSymbolOwnerGetBaseAddress(self_owner);
    check(self_base != 0 && (self_base & 0xFFFULL) == 0 && c_addr >= self_base,
          "live.owner_base_address_valid");
    CSArchitecture self_arch = CSSymbolOwnerGetArchitecture(self_owner);
    check(self_arch.cpu_type == current_cpu_type(), "live.owner_architecture_matches");

    /* Resolve C function (via task and via pid) */
    CSSymbolRef c_sym = CSSymbolicatorGetSymbolWithAddressAtTime(sym_task, c_addr, kCSNow);
    CSSymbolRef c_sym_pid = CSSymbolicatorGetSymbolWithAddressAtTime(sym_pid, c_addr, kCSNow);
    check(!CSIsNull(c_sym) && !CSIsNull(c_sym_pid), "live.c_symbol_found");
    const char *c_name = CSSymbolGetName(c_sym);
    const char *c_mangled = CSSymbolGetMangledName(c_sym);
    check(c_name != nullptr && strcmp(c_name, "probe_c_function") == 0, "live.c_symbol_name");
    check(c_mangled != nullptr && strcmp(c_mangled, "_probe_c_function") == 0, "live.c_symbol_mangled_name");
    CSRange c_rng = CSSymbolGetRange(c_sym);
    check(c_rng.location == c_addr && c_rng.length > 0, "live.c_symbol_range");
    check(CSSymbolIsFunction(c_sym), "live.c_symbol_is_function");
    check(CSSymbolIsExternal(c_sym), "live.c_symbol_is_external");
    check(CSEqual(CSSymbolGetSymbolOwner(c_sym), self_owner), "live.c_symbol_owner_backref");

    /* Resolve C++ mangled function (both mangled and demangled) */
    CSSymbolRef cpp_sym = CSSymbolicatorGetSymbolWithAddressAtTime(sym_task, cpp_addr, kCSNow);
    check(!CSIsNull(cpp_sym), "live.cpp_symbol_found");
    const char *cpp_name = CSSymbolGetName(cpp_sym);
    const char *cpp_mangled = CSSymbolGetMangledName(cpp_sym);
    check(cpp_mangled != nullptr && strcmp(cpp_mangled, "__ZN8probe_ns13cpp_target_fnEid") == 0,
          "live.cpp_symbol_mangled_name");
    check(cpp_name != nullptr && strcmp(cpp_name, "probe_ns::cpp_target_fn(int, double)") == 0,
          "live.cpp_symbol_demangled_name");
    CSRange cpp_rng = CSSymbolGetRange(cpp_sym);
    check(cpp_rng.location == cpp_addr && cpp_rng.length > 0, "live.cpp_symbol_range");

    /* CSSymbolOwnerForeachSymbol */
    __block bool saw_probe_c = false;
    CSSymbolOwnerForeachSymbol(self_owner, ^int(CSSymbolRef s) {
        const char *n = CSSymbolGetName(s);
        if (n && strcmp(n, "probe_c_function") == 0) saw_probe_c = true;
        return 0;
    });
    check(saw_probe_c, "live.owner_foreach_symbol_finds_target");

    /* 3. Offline Symbolication: Unstripped Mach-O (LC_SYMTAB fast path) */
    cpu_type_t arch = current_cpu_type();
    if (unstripped_path) {
        CSSymbolicatorRef sym_u = CSSymbolicatorCreateWithPathAndArchitecture(unstripped_path, arch);
        check(!CSIsNull(sym_u), "offline.unstripped_create");
        __block CSSymbolOwnerRef u_owner = kCSNull;
        CSSymbolicatorForeachSymbolOwnerAtTime(sym_u, kCSNow, ^int(CSSymbolOwnerRef o) {
            if (CSIsNull(u_owner)) u_owner = o;
            return 0;
        });
        check(!CSIsNull(u_owner), "offline.unstripped_owner");
        uint64_t u_base = CSSymbolOwnerGetBaseAddress(u_owner);
        check(u_base != 0, "offline.unstripped_base_nonzero");
        check(has_nonzero_uuid(CSSymbolOwnerGetCFUUIDBytes(u_owner)), "offline.unstripped_uuid");

        CSSymbolRef u_csym = CSSymbolOwnerGetSymbolWithAddress(u_owner, u_base + c_off);
        const char *u_cname = CSSymbolGetName(u_csym);
        const char *u_cmang = CSSymbolGetMangledName(u_csym);
        check(!CSIsNull(u_csym) && u_cname && strcmp(u_cname, "fixture_c_add") == 0,
              "offline.unstripped_c_name");
        check(u_cmang && strcmp(u_cmang, "_fixture_c_add") == 0,
              "offline.unstripped_c_mangled");
        CSRange u_crng = CSSymbolGetRange(u_csym);
        check(u_crng.location == u_base + c_off && u_crng.length > 0,
              "offline.unstripped_c_range");

        CSSymbolRef u_cppsym = CSSymbolOwnerGetSymbolWithAddress(u_owner, u_base + cpp_off);
        const char *u_cppname = CSSymbolGetName(u_cppsym);
        const char *u_cppmang = CSSymbolGetMangledName(u_cppsym);
        check(!CSIsNull(u_cppsym) && u_cppname && strcmp(u_cppname, "fixture_ns::fixture_cpp_mul(int, int)") == 0,
              "offline.unstripped_cpp_demangled");
        check(u_cppmang && strcmp(u_cppmang, "__ZN10fixture_ns15fixture_cpp_mulEii") == 0,
              "offline.unstripped_cpp_mangled");

        CSRelease(sym_u);
    }

    /* 4. Offline Symbolication: Stripped Mach-O WITHOUT .dSYM (LC_FUNCTION_STARTS) */
    if (stripped_nodsym_path) {
        CSSymbolicatorRef sym_sn = CSSymbolicatorCreateWithPathAndArchitecture(stripped_nodsym_path, arch);
        check(!CSIsNull(sym_sn), "offline.stripped_nodsym_create");
        __block CSSymbolOwnerRef sn_owner = kCSNull;
        CSSymbolicatorForeachSymbolOwnerAtTime(sym_sn, kCSNow, ^int(CSSymbolOwnerRef o) {
            if (CSIsNull(sn_owner)) sn_owner = o;
            return 0;
        });
        uint64_t sn_base = CSSymbolOwnerGetBaseAddress(sn_owner);
        /* Query at c_off + 4 (inside function body) to test LC_FUNCTION_STARTS range containment */
        CSSymbolRef sn_sym = CSSymbolOwnerGetSymbolWithAddress(sn_owner, sn_base + c_off + 4);
        CSRange sn_rng = CSSymbolGetRange(sn_sym);
        check(!CSIsNull(sn_sym) && sn_rng.location == sn_base + c_off && sn_rng.length > 0,
              "offline.stripped_nodsym_funcstarts_range");
        CSSourceInfoRef sn_si = CSSymbolOwnerGetSourceInfoWithAddress(sn_owner, sn_base + c_off + 4);
        check(CSIsNull(sn_si), "offline.stripped_nodsym_no_source_info");
        CSRelease(sym_sn);
    }

    /* 5. Offline Symbolication: Stripped Mach-O WITH companion .dSYM (LLVM DWARF) */
    CSSymbolicatorRef sym_sd = kCSNull;
    uint64_t sd_c_addr = 0;
    if (stripped_dsym_path) {
        sym_sd = CSSymbolicatorCreateWithPathAndArchitecture(stripped_dsym_path, arch);
        check(!CSIsNull(sym_sd), "offline.stripped_dsym_create");
        __block CSSymbolOwnerRef sd_owner = kCSNull;
        CSSymbolicatorForeachSymbolOwnerAtTime(sym_sd, kCSNow, ^int(CSSymbolOwnerRef o) {
            if (CSIsNull(sd_owner)) sd_owner = o;
            return 0;
        });
        uint64_t sd_base = CSSymbolOwnerGetBaseAddress(sd_owner);
        sd_c_addr = sd_base + c_off;

        CSSymbolRef sd_csym = CSSymbolOwnerGetSymbolWithAddress(sd_owner, sd_c_addr);
        const char *sd_cname = CSSymbolGetName(sd_csym);
        check(!CSIsNull(sd_csym) && sd_cname && strcmp(sd_cname, "fixture_c_add") == 0,
              "offline.stripped_dsym_c_name");

        CSSourceInfoRef sd_csi = CSSymbolOwnerGetSourceInfoWithAddress(sd_owner, sd_c_addr);
        check(!CSIsNull(sd_csi), "offline.stripped_dsym_c_source_info_found");
        const char *sd_cfile = CSSourceInfoGetFilename(sd_csi);
        const char *sd_cpath = CSSourceInfoGetPath(sd_csi);
        uint32_t sd_cline = CSSourceInfoGetLineNumber(sd_csi);
        check(sd_cfile && strcmp(sd_cfile, "fixture_target.cpp") == 0,
              "offline.stripped_dsym_c_filename");
        check(sd_cpath && ends_with(sd_cpath, "fixture_target.cpp"),
              "offline.stripped_dsym_c_path");
        check(sd_cline == c_line, "offline.stripped_dsym_c_line_exact");
        CSRange sd_crng = CSSourceInfoGetRange(sd_csi);
        check(sd_crng.length > 0, "offline.stripped_dsym_c_source_range");
        check(!CSIsNull(CSSourceInfoGetSymbol(sd_csi)), "offline.stripped_dsym_c_source_symbol");

        /* Also verify C++ symbol + line in .dSYM */
        CSSymbolRef sd_cppsym = CSSymbolOwnerGetSymbolWithAddress(sd_owner, sd_base + cpp_off);
        const char *sd_cppname = CSSymbolGetName(sd_cppsym);
        check(!CSIsNull(sd_cppsym) && sd_cppname &&
              strcmp(sd_cppname, "fixture_ns::fixture_cpp_mul(int, int)") == 0,
              "offline.stripped_dsym_cpp_demangled");
        CSSourceInfoRef sd_cppsi = CSSymbolOwnerGetSourceInfoWithAddress(sd_owner, sd_base + cpp_off);
        check(!CSIsNull(sd_cppsi) && CSSourceInfoGetLineNumber(sd_cppsi) == cpp_line,
              "offline.stripped_dsym_cpp_line_exact");
    }

    /* 6. UUID Mismatch Negative Test (wrong-UUID .dSYM must be rejected) */
    if (mismatch_path) {
        CSSymbolicatorRef sym_mm = CSSymbolicatorCreateWithPathAndArchitecture(mismatch_path, arch);
        check(!CSIsNull(sym_mm), "negative.uuid_mismatch_create");
        __block CSSymbolOwnerRef mm_owner = kCSNull;
        CSSymbolicatorForeachSymbolOwnerAtTime(sym_mm, kCSNow, ^int(CSSymbolOwnerRef o) {
            if (CSIsNull(mm_owner)) mm_owner = o;
            return 0;
        });
        uint64_t mm_base = CSSymbolOwnerGetBaseAddress(mm_owner);
        CSSourceInfoRef mm_si = CSSymbolOwnerGetSourceInfoWithAddress(mm_owner, mm_base + c_off);
        check(CSIsNull(mm_si), "negative.uuid_mismatch_dsym_rejected_sourceinfo");
        CSSymbolRef mm_sym = CSSymbolOwnerGetSymbolWithAddress(mm_owner, mm_base + c_off);
        const char *mm_name = CSIsNull(mm_sym) ? nullptr : CSSymbolGetName(mm_sym);
        check(mm_name == nullptr || strstr(mm_name, "decoy_wrong_uuid") == nullptr,
              "negative.uuid_mismatch_dsym_rejected_symbol");
        CSRelease(sym_mm);
    }

    /* 7. Multi-threaded Concurrent Lookup Sanity Test */
    {
        pthread_t threads[4];
        ThreadTestCtx ctx[4];
        for (int t = 0; t < 4; ++t) {
            ctx[t].live_sym = sym_task;
            ctx[t].live_c_addr = c_addr;
            ctx[t].live_cpp_addr = cpp_addr;
            ctx[t].dsym_sym = sym_sd;
            ctx[t].dsym_c_addr = sd_c_addr;
            ctx[t].expected_c_line = c_line;
            ctx[t].failures = 0;
            pthread_create(&threads[t], nullptr, mt_worker, &ctx[t]);
        }
        int total_mt_fails = 0;
        for (int t = 0; t < 4; ++t) {
            pthread_join(threads[t], nullptr);
            total_mt_fails += ctx[t].failures;
        }
        check(total_mt_fails == 0, "concurrency.multithreaded_800_lookups");
    }

    if (!CSIsNull(sym_sd)) CSRelease(sym_sd);
    CSRelease(sym_pid);
    CSRelease(sym_task);

    printf("PROBE_SUMMARY PASS=%d FAIL=%d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
