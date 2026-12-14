// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <crt_externs.h>

typedef uint32_t dyld_platform_t;
typedef struct { dyld_platform_t platform; uint32_t version; } dyld_build_version_t;
typedef struct { uintptr_t kind; const void* value; } conf_result_t;
typedef struct { void* buffer; size_t bufferSize; } sec_result_t;

static void* libdyld;
static int failures;
static void check(int cond) { if (!cond) failures++; }
static void* S(const char* n) { return dlsym(libdyld, n); }

static const char* present_names[] = {
    "_dyld_call_with_writable_tpro_memory", "_dyld_dlopen_atfork_child",
    "_dyld_dlopen_atfork_parent", "_dyld_dlopen_atfork_prepare",
    "_dyld_dlsym_blocked", "_dyld_find_foreign_type_protocol_conformance",
    "_dyld_find_foreign_type_protocol_conformance_on_disk",
    "_dyld_find_pointer_hash_table_entry", "_dyld_find_protocol_conformance",
    "_dyld_find_protocol_conformance_on_disk", "_dyld_for_each_prewarming_range",
    "_dyld_for_objc_header_opt_ro", "_dyld_for_objc_header_opt_rw",
    "_dyld_get_dlopen_image_header", "_dyld_get_prog_image_header",
    "_dyld_get_swift_prespecialized_data", "_dyld_has_fix_for_radar",
    "_dyld_has_preoptimized_swift_protocol_conformances",
    "_dyld_is_objc_constant", "_dyld_is_preoptimized_objc_image_loaded",
    "_dyld_is_pseudodylib", "_dyld_launch_mode", "_dyld_lookup_section_info",
    "_dyld_objc_class_count", "_dyld_objc_register_callbacks",
    "_dyld_objc_uses_large_shared_cache", "_dyld_process_info_for_each_aot_image",
    "_dyld_process_info_get_aot_cache", "_dyld_pseudodylib_deregister",
    "_dyld_pseudodylib_deregister_callbacks", "_dyld_pseudodylib_register",
    "_dyld_pseudodylib_register_callbacks", "_dyld_register_dlsym_notifier",
    "_dyld_shared_cache_real_path", "_dyld_stack_bottom", "_dyld_stack_range",
    "_dyld_stack_top", "_dyld_swift_optimizations_version",
    "_dyld_visit_objc_classes", "dlopen_audited", "dlopen_from",
    "dyld_get_program_minos_version_token", "dyld_get_program_sdk_version_token",
    "dyld_process_has_objc_patches", "dyld_shared_cache_for_each_subcache4Rosetta",
    "dyld_shared_subcache_get_info4Rosetta", "dyld_version_token_at_least",
    "dyld_version_token_get_platform", "macho_for_each_exported_symbol",
    "macho_for_each_imported_symbol", "macho_for_each_runnable_arch_name",
};

static int notifier_hits;
static char notifier_last[128];
static bool (*g_blocked_fn)(void);
static int notifier_blocked;
static void notifier_cb(const char* name) {
    notifier_hits++;
    if (g_blocked_fn) notifier_blocked = g_blocked_fn();
    snprintf(notifier_last, sizeof(notifier_last), "%s", name ? name : "(null)");
}

static size_t prewarm_ranges_g;
static void prewarm_cb(const void* base, size_t size) { prewarm_ranges_g++; (void)base; (void)size; }
static void dummy_cb(void* ctx) { (void)ctx; }
static char* dummy_init(void* ctx, const void* mh) { (void)ctx; (void)mh; return NULL; }
static char* dummy_lookup(void* ctx, const void* mh, const char* names[], size_t n,
                          void* addrs[], uint64_t flags[]) {
    (void)ctx; (void)mh; (void)names; (void)n; (void)addrs; (void)flags; return NULL;
}

void c81_probe_export(void) {}

static int cap_run(const char* name, int (*fn)(void)) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) { int r = fn(); fflush(stdout); _exit(r); }
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st)) { printf("CAP %s CRASH:%d\n", name, WTERMSIG(st)); return 1; }
    int r = WEXITSTATUS(st);
    printf("CAP %s %s\n", name, r == 0 ? "OK" : "FAIL");
    return r ? 1 : 0;
}
static int cap_image_count(void) { return _dyld_image_count() > 0 ? 0 : 1; }
static int cap_image_header0(void) { return _dyld_get_image_header(0) == (const struct mach_header*)_NSGetMachExecuteHeader() ? 0 : 1; }
static int cap_active_platform(void) { dyld_platform_t (*f)(void) = S("dyld_get_active_platform"); return (f && f() != 0) ? 0 : 1; }
static int cap_objc_count(void) { uint32_t (*f)(void) = S("_dyld_objc_class_count"); return (f && f() > 0) ? 0 : 1; }

int main(void) {
    setbuf(stdout, NULL);
    libdyld = dlopen("/usr/lib/system/libdyld.dylib", RTLD_NOW);
    check(libdyld != NULL);
    if (!libdyld) { printf("C81:DONE failures=%d\n", failures); return 1; }

    int present = 0;
    for (size_t i = 0; i < sizeof(present_names)/sizeof(present_names[0]); i++)
        if (S(present_names[i]) != NULL) present++;
    printf("PRESENT count=%d of %zu\n", present, sizeof(present_names)/sizeof(present_names[0]));
    check(present == (int)(sizeof(present_names)/sizeof(present_names[0])));

    failures += cap_run("image_count", cap_image_count);
    failures += cap_run("image_header0", cap_image_header0);
    failures += cap_run("active_platform", cap_active_platform);
    failures += cap_run("objc_count", cap_objc_count);

    uint64_t (*sdk_token)(void) = S("dyld_get_program_sdk_version_token");
    uint64_t (*minos_token)(void) = S("dyld_get_program_minos_version_token");
    dyld_platform_t (*token_platform)(uint64_t) = S("dyld_version_token_get_platform");
    bool (*token_atleast)(uint64_t, dyld_build_version_t) = S("dyld_version_token_at_least");
    dyld_platform_t (*active_platform)(void) = S("dyld_get_active_platform");
    uint32_t (*prog_sdk)(void) = S("dyld_get_program_sdk_version");
    uint32_t (*prog_minos)(void) = S("dyld_get_program_min_os_version");
    uint64_t st = sdk_token(), mt = minos_token();
    dyld_platform_t ap = active_platform();
    int tok_ok = token_platform(st) == ap
        && (uint32_t)(st >> 32) == prog_sdk()
        && token_platform(mt) == ap
        && (uint32_t)(mt >> 32) == prog_minos()
        && token_atleast(st, (dyld_build_version_t){ap, prog_sdk()})
        && !token_atleast(st, (dyld_build_version_t){ap, prog_sdk() + 1})
        && token_atleast(st, (dyld_build_version_t){ap, 0})
        && !token_atleast(st, (dyld_build_version_t){ap + 1, 0})
        && !token_atleast(0, (dyld_build_version_t){ap, 0})
        && token_platform(0x123456789ull) == 0x23456789u;
    printf("TOKENS ok=%d\n", tok_ok);
    check(tok_ok);

    const void** stack_top = (const void**)S("_dyld_stack_top");
    const void** stack_bottom = (const void**)S("_dyld_stack_bottom");
    void (*stack_range)(const void**, const void**) = S("_dyld_stack_range");
    const void* rb = (const void*)1; const void* rt = (const void*)1;
    stack_range(&rb, &rt);
    int stack_ok = stack_top && stack_bottom && *stack_top == NULL && *stack_bottom == NULL
        && rb == *stack_bottom && rt == *stack_top;
    printf("STACK ok=%d\n", stack_ok);
    check(stack_ok);

    uint32_t (*launch_mode)(void) = S("_dyld_launch_mode");
    printf("LAUNCH_MODE 0x%x\n", launch_mode());
    check(launch_mode() == 0);

    bool (*has_fix)(const char*) = S("_dyld_has_fix_for_radar");
    const char* radars[] = {"rdar://12345678", "rdar://problem/12345678", "", NULL};
    int fix_true = 0;
    for (size_t i = 0; i < sizeof(radars)/sizeof(radars[0]); i++) fix_true += has_fix(radars[i]) ? 1 : 0;
    printf("HAS_FIX true_count=%d\n", fix_true);
    check(fix_true == 0);

    uint32_t (*swift_ver)(void) = S("_dyld_swift_optimizations_version");
    printf("SWIFT_OPT_VERSION 0x%x\n", swift_ver());
    check(swift_ver() == 1);

    const struct mach_header* (*prog_hdr)(void) = S("_dyld_get_prog_image_header");
    int prog_ok = prog_hdr() == _dyld_get_image_header(0);
    printf("PROG_HDR eq_image0=%d\n", prog_ok);
    check(prog_ok);

    void* (*dlopen_from)(const char*, int, void*) = S("dlopen_from");
    void* (*dlopen_audited)(const char*, int) = S("dlopen_audited");
    void* plain = dlopen("/usr/lib/system/libdyld.dylib", RTLD_NOW);
    void* from_h = dlopen_from("/usr/lib/system/libdyld.dylib", RTLD_NOW, (void*)&main);
    void* aud_h = dlopen_audited("/usr/lib/system/libdyld.dylib", RTLD_NOW);
    int from_ok = from_h == plain && aud_h == plain
        && dlopen_from(NULL, RTLD_NOW, (void*)&main) == RTLD_DEFAULT
        && dlopen_from(NULL, RTLD_NOW | RTLD_FIRST, (void*)&main) == RTLD_MAIN_ONLY
        && dlopen_audited(NULL, RTLD_NOW) == RTLD_DEFAULT;
    void* bad = dlopen_from("/no/such/c81-lib.dylib", RTLD_NOW, (void*)&main);
    int bad_seen_errno = errno;
    char* bad_err = dlerror();
    int bad_ok = bad == NULL && bad_err != NULL && bad_seen_errno == ENOENT;
    printf("DLOPEN_FROM same=%d bad=%d\n", from_ok, bad_ok);
    check(from_ok && bad_ok);

    const struct mach_header* (*dlopen_hdr)(void*) = S("_dyld_get_dlopen_image_header");
    void* lc_handle = dlopen("/usr/lib/system/libsystem_c.dylib", RTLD_NOW);
    const struct mach_header* expect_lc = NULL;
    for (uint32_t i = 0; i < _dyld_image_count(); i++)
        if (strstr(_dyld_get_image_name(i), "libsystem_c.dylib")) expect_lc = _dyld_get_image_header(i);
    int dlh_real = dlopen_hdr(lc_handle) == expect_lc && expect_lc != NULL;
    int dlh_magic = dlopen_hdr(NULL) == NULL
        && dlopen_hdr(RTLD_DEFAULT) == NULL
        && dlopen_hdr(RTLD_NEXT) == NULL
        && dlopen_hdr(RTLD_MAIN_ONLY) == _dyld_get_image_header(0)
        && dlopen_hdr(RTLD_SELF) == _dyld_get_image_header(0);
    printf("DLOPEN_HDR real=%d magic=%d\n", dlh_real, dlh_magic);
    check(dlh_magic);

    bool (*dlsym_blocked)(void) = S("_dyld_dlsym_blocked");
    void (*reg_notifier)(void (*)(const char*)) = S("_dyld_register_dlsym_notifier");
    g_blocked_fn = dlsym_blocked;
    reg_notifier(notifier_cb);
    dlsym(libdyld, "printf");
    dlsym(RTLD_DEFAULT, "c81_missing_symbol_xyz");
    int notif_ok = notifier_hits == 2
        && strcmp(notifier_last, "c81_missing_symbol_xyz") == 0
        && !dlsym_blocked() && notifier_blocked == 0;
    printf("NOTIFIER ok=%d hits=%d\n", notif_ok, notifier_hits);
    check(notif_ok);

    void (*atfork_prepare)(void) = S("_dyld_dlopen_atfork_prepare");
    void (*atfork_parent)(void) = S("_dyld_dlopen_atfork_parent");
    void (*atfork_child)(void) = S("_dyld_dlopen_atfork_child");
    atfork_prepare();
    int prep_blocked = dlsym_blocked();
    pid_t pid = fork();
    if (pid == 0) {
        atfork_child();
        void* h = dlopen("/usr/lib/system/libsystem_c.dylib", RTLD_NOW);
        _exit(h ? 0 : 1);
    }
    atfork_parent();
    int status = 0;
    waitpid(pid, &status, 0);
    int child_ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    int parent_ok = dlopen("/usr/lib/system/libsystem_c.dylib", RTLD_NOW) != NULL;
    printf("ATFORK prep_blocked=%d child=%d parent=%d\n", prep_blocked, child_ok, parent_ok);
    check(!prep_blocked && child_ok && parent_ok);

    void (*prewarm)(void (*)(const void*, size_t)) = S("_dyld_for_each_prewarming_range");
    prewarm_ranges_g = 0;
    prewarm(prewarm_cb);
    printf("PREWARM ranges=%zu\n", prewarm_ranges_g);
    check(prewarm_ranges_g == 0);

    const char* (*cache_real_path)(const char*) = S("_dyld_shared_cache_real_path");
    const char* rp1 = cache_real_path("/usr/lib/system/libdyld.dylib");
    const char* rp2 = cache_real_path("/usr/lib/system/libsystem_c.dylib");
    int rp_ok = rp1 && strcmp(rp1, "/usr/lib/system/libdyld.dylib") == 0
        && rp2 && strcmp(rp2, "/usr/lib/system/libsystem_c.dylib") == 0
        && cache_real_path("/tmp/c81-no-such") == NULL
        && cache_real_path("") == NULL;
    printf("CACHE_REAL_PATH ok=%d\n", rp_ok);
    check(rp_ok);

    void* objc_handle = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
    check(objc_handle != NULL);
    uint32_t (*objc_count)(void) = S("_dyld_objc_class_count");
    bool (*objc_large)(void) = S("_dyld_objc_uses_large_shared_cache");
    void (*objc_visit)(void (^)(const void*)) = S("_dyld_visit_objc_classes");
    __block size_t visit_n = 0;
    objc_visit(^(const void* c) { visit_n++; (void)c; });
    printf("OBJC_CLASS_COUNT_GT0 %d\n", objc_count() > 0);
    printf("OBJC_VISIT_GT0 %d\n", visit_n > 0);
    check(objc_count() > 0 && visit_n > 0);
    printf("OBJC_LARGE_CACHE %d\n", objc_large());
    void* (*opt_rw)(void) = S("_dyld_for_objc_header_opt_rw");
    const void* (*opt_ro)(void) = S("_dyld_for_objc_header_opt_ro");
    printf("OBJC_OPT_RW_NONNULL %d\n", opt_rw() != NULL);
    printf("OBJC_OPT_RO_NONNULL %d\n", opt_ro() != NULL);
    bool (*preopt_loaded)(uint16_t) = S("_dyld_is_preoptimized_objc_image_loaded");
    printf("PREOPT_OBJC_LOADED_0 %d\n", preopt_loaded(0));
    bool (*preopt_swift)(const struct mach_header*) = S("_dyld_has_preoptimized_swift_protocol_conformances");
    printf("PREOPT_SWIFT_MAIN %d\n", preopt_swift(_dyld_get_image_header(0)));
    check(!preopt_swift(_dyld_get_image_header(0)));
    const void* (*swift_prespec)(void) = S("_dyld_get_swift_prespecialized_data");
    printf("SWIFT_PRESPEC_NONNULL %d\n", swift_prespec() != NULL);
    uint8_t* patches = (uint8_t*)S("dyld_process_has_objc_patches");
    printf("OBJC_PATCHES_DATA %d\n", patches ? *patches : -1);
    check(patches && *patches == 0);

    bool (*isconst)(int, const void*) = S("_dyld_is_objc_constant");
    const char* lit = "c81-literal";
    int const_local = 0;
    int const_ok = !isconst(0, (const void*)&const_local)
        && !isconst(0, NULL)
        && !isconst(0, lit)
        && !isconst(99, lit);
    printf("IS_OBJC_CONSTANT ok=%d\n", const_ok);
    check(const_ok);

    const struct mach_header* objc_mh = NULL;
    for (uint32_t i = 0; i < _dyld_image_count(); i++)
        if (strstr(_dyld_get_image_name(i), "libobjc.A.dylib")) objc_mh = _dyld_get_image_header(i);
    sec_result_t (*lookup)(const struct mach_header*, void*, int) = S("_dyld_lookup_section_info");
    sec_result_t r6 = lookup(objc_mh, NULL, 6);
    sec_result_t r7 = lookup(objc_mh, NULL, 7);
    sec_result_t r12 = lookup(objc_mh, NULL, 12);
    sec_result_t r13 = lookup(objc_mh, NULL, 13);
    sec_result_t r18 = lookup(objc_mh, NULL, 18);
    sec_result_t r0 = lookup(objc_mh, NULL, 0);
    sec_result_t r21 = lookup(objc_mh, NULL, 21);
    sec_result_t rmain = lookup(_dyld_get_image_header(0), NULL, 12);
    int sec_edge = r0.buffer == NULL && r0.bufferSize == 0
        && r21.buffer == NULL && r21.bufferSize == (size_t)-1
        && rmain.buffer == NULL && rmain.bufferSize == 0;
    printf("SECINFO edge=%d k=%d%d%d%d%d\n", sec_edge,
        r6.buffer != NULL, r7.buffer != NULL, r12.buffer != NULL, r13.buffer != NULL, r18.buffer != NULL);
    check(sec_edge);

    conf_result_t (*find_conf)(const void*, const void*, const void*) = S("_dyld_find_protocol_conformance");
    conf_result_t (*find_foreign)(const void*, const char*, size_t) = S("_dyld_find_foreign_type_protocol_conformance");
    conf_result_t (*find_conf_disk)(const void*, const void*, const void*, uint32_t) = S("_dyld_find_protocol_conformance_on_disk");
    conf_result_t (*find_foreign_disk)(const void*, const char*, size_t, uint32_t) = S("_dyld_find_foreign_type_protocol_conformance_on_disk");
    conf_result_t c1 = find_conf(NULL, NULL, NULL);
    conf_result_t c2 = find_foreign(NULL, "x", 1);
    conf_result_t c3 = find_conf_disk(NULL, NULL, NULL, 0);
    conf_result_t c4 = find_foreign_disk(NULL, "x", 1, 0);
    int conf_ok = c1.kind == 2 && c1.value == NULL && c2.kind == 2 && c2.value == NULL
        && c3.kind == 2 && c3.value == NULL && c4.kind == 2 && c4.value == NULL;
    printf("CONFORMANCE ok=%d\n", conf_ok);
    check(conf_ok);

    int (*macho_exports)(const struct mach_header*, size_t, void (^)(const char*, const char*, bool*)) = S("macho_for_each_exported_symbol");
    int (*macho_imports)(const struct mach_header*, size_t, void (^)(const char*, const char*, bool, bool*)) = S("macho_for_each_imported_symbol");
    __block int exp_n = 0, exp_c81 = 0, exp_weak = 0, exp_tlv = 0, exp_resolver = 0, exp_absolute = 0;
    int erc = macho_exports(_dyld_get_image_header(0), 0,
        ^(const char* name, const char* attrs, bool* stop) {
            exp_n++;
            if (strstr(name, "c81_probe_export")) exp_c81 = 1;
            if (strcmp(attrs, "weak-def") == 0) exp_weak = 1;
            if (strcmp(attrs, "thread-local") == 0) exp_tlv = 1;
            if (strcmp(attrs, "dynamic-resolver") == 0) exp_resolver = 1;
            if (strcmp(attrs, "absolute") == 0) exp_absolute = 1;
        });
    int exp_ok = erc == 0 && exp_n > 0 && exp_c81 && !exp_weak && !exp_tlv && !exp_resolver && !exp_absolute;
    printf("MACHO_EXPORTS ok=%d rc=%d\n", exp_ok, erc);
    check(exp_ok);

    __block int imp_printf = 0;
    int irc = macho_imports(_dyld_get_image_header(0), 0,
        ^(const char* name, const char* libpath, bool weak, bool* stop) {
            (void)libpath; (void)weak;
            if (strcmp(name, "_printf") == 0) imp_printf = 1;
        });
    int imp_ok = irc == 0 && imp_printf;
    printf("MACHO_IMPORTS ok=%d rc=%d\n", imp_ok, irc);
    check(imp_ok);

    void (*macho_archs)(void (^)(const char*, bool*)) = S("macho_for_each_runnable_arch_name");
    static char archs[256];
    archs[0] = 0;
    macho_archs(^(const char* name, bool* stop) { strcat(archs, name); strcat(archs, ","); });
    __block int arch_count = 0;
    macho_archs(^(const char* name, bool* stop) { (void)name; arch_count++; *stop = true; });
    int arch_ok = strstr(archs, "arm64") != NULL && arch_count == 1;
    printf("RUNNABLE_ARCHS ok=%d\n", arch_ok);
    check(arch_ok);

    struct pseudo_cbs {
        uintptr_t version;
        void* dispose_string;
        void* initialize;
        void* deinitialize;
        void* lookup_symbols;
        void* lookup_address;
        void* find_unwind_sections;
    };
    void* (*reg_cb)(const void*) = S("_dyld_pseudodylib_register_callbacks");
    struct pseudo_cbs cbs = { 2, (void*)dummy_init, (void*)dummy_init, (void*)dummy_init,
                              (void*)dummy_lookup, (void*)dummy_init, (void*)dummy_init };
    void* cb_handle = reg_cb(&cbs);
    struct pseudo_cbs bad_cbs = { 99, NULL, NULL, NULL, NULL, NULL, NULL };
    void* bad_handle = reg_cb(&bad_cbs);
    char pseudo_buf[1024];
    memset(pseudo_buf, 0, sizeof(pseudo_buf));
    struct mach_header_64* pmh = (struct mach_header_64*)pseudo_buf;
    pmh->magic = MH_MAGIC_64;
    pmh->cputype = CPU_TYPE_ARM64;
    pmh->cpusubtype = CPU_SUBTYPE_ARM64_ALL;
    pmh->filetype = MH_DYLIB;
    pmh->ncmds = 1;
    struct dylib_command* dc = (struct dylib_command*)(pseudo_buf + sizeof(*pmh));
    dc->cmd = LC_ID_DYLIB;
    dc->cmdsize = (uint32_t)(sizeof(*dc) + 32);
    dc->dylib.name.offset = (uint32_t)sizeof(*dc);
    strcpy(pseudo_buf + sizeof(*pmh) + sizeof(*dc), "/tmp/c81pseudo.dylib");
    pmh->sizeofcmds = dc->cmdsize;
    void* (*reg_pseudo)(void*, size_t, void*, void*) = S("_dyld_pseudodylib_register");
    void (*dereg_pseudo)(void*) = S("_dyld_pseudodylib_deregister");
    void* pd_handle = reg_pseudo(pseudo_buf, sizeof(pseudo_buf), cb_handle, NULL);
    bool (*is_pseudo)(void*) = S("_dyld_is_pseudodylib");
    int pseudo_dl_ok = 0;
    pid_t pseudo_pid = fork();
    if (pseudo_pid == 0) {
        int devnull = open("/dev/null", 1);
        if (devnull >= 0) { dup2(devnull, 2); close(devnull); }
        void* pseudo_dl = dlopen("/tmp/c81pseudo.dylib", RTLD_NOW);
        _exit(pseudo_dl != NULL && is_pseudo(pseudo_dl) ? 0 : 1);
    }
    int pseudo_status = 0;
    waitpid(pseudo_pid, &pseudo_status, 0);
    pseudo_dl_ok = WIFEXITED(pseudo_status) && WEXITSTATUS(pseudo_status) == 0;
    int pseudo_core = cb_handle != NULL && bad_handle == NULL && pd_handle != NULL
        && !is_pseudo(NULL) && !is_pseudo(RTLD_DEFAULT);
    printf("PSEUDO_CORE ok=%d\n", pseudo_core);
    printf("PSEUDO_DLOPEN ok=%d\n", pseudo_dl_ok);
    check(pseudo_core);
    if (pd_handle) dereg_pseudo(pd_handle);

    void* (*pi_create)(task_t, uint64_t, kern_return_t*) = S("_dyld_process_info_create");
    void (*pi_get_aot)(void*, void*) = S("_dyld_process_info_get_aot_cache");
    void (*pi_each_aot)(void*, bool (^)(uint64_t, uint64_t, uint64_t, uint8_t*, size_t)) = S("_dyld_process_info_for_each_aot_image");
    void (*pi_release)(void*) = S("_dyld_process_info_release");
    kern_return_t kr = 0;
    void* pi = pi_create(mach_task_self(), 0, &kr);
    struct { unsigned char uuid[16]; uint64_t base; } aot_info;
    memset(&aot_info, 0, sizeof(aot_info));
    if (pi) pi_get_aot(pi, &aot_info);
    int aot_zero = pi != NULL && aot_info.base == 0;
    for (int i = 0; i < 16; i++) aot_zero = aot_zero && aot_info.uuid[i] == 0;
    __block int aot_n = 0;
    if (pi) pi_each_aot(pi, ^bool(uint64_t x, uint64_t a, uint64_t s, uint8_t* k, size_t ks) {
        (void)x; (void)a; (void)s; (void)k; (void)ks; aot_n++; return true;
    });
    printf("AOT ok=%d images=%d\n", aot_zero, aot_n);
    check(aot_zero && aot_n == 0);
    if (pi) pi_release(pi);

    bool (*rosetta_each)(void*, void (^)(void*)) = S("dyld_shared_cache_for_each_subcache4Rosetta");
    __block int rosetta_calls = 0;
    bool rosetta_ret = rosetta_each(NULL, ^(void* sc) { rosetta_calls++; (void)sc; });
    int rosetta_ok = rosetta_ret == false && rosetta_calls == 0;
    printf("ROSETTA_EACH_NULL ok=%d\n", rosetta_ok);
    check(rosetta_ok);

    printf("C81:DONE failures=%d\n", failures);
    return failures ? 1 : 0;
}
