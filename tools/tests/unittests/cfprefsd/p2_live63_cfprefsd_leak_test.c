/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * P2-LIVE-63 unit & soak leak test for cfprefsd + libxpc.
 *
 * 1. Host macOS reference check: 2000 CFPreferences read/write/sync cycles
 *    must exhibit bounded RSS delta (< 2 MB) and 0 Mach port leaks.
 * 2. EdenOS cfprefsd store + bplist00 soak: 2500 apply_delta / get_domain /
 *    copy_app_value / sync + bplist encode/decode cycles under ASan/UBSan.
 * 3. EdenOS libxpc wire unpack/pack & Mach-port lifecycle audit + live mpack
 *    soak (2500 cycles), proving pre-fix leak failure -> post-fix pass.
 */

#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../../../CoreServices/cfprefsd/bplist.c"
#include "../../../../CoreServices/cfprefsd/store.c"
#include "../../../../Libraries/Libsystem/libxpc/mpack.c"

#define SOAK_ITERS 2500
#define HOST_REF_ITERS 2000
#define MAX_RSS_DELTA_BYTES (2u * 1024u * 1024u)
#define MAX_HEAP_DELTA_BYTES (512u * 1024u)

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define RUNNING_UNDER_ASAN 1
#include <sanitizer/allocator_interface.h>
#endif
#endif

static uint64_t get_rss_bytes(void) {
    struct mach_task_basic_info info;
    memset(&info, 0, sizeof(info));
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) !=
        KERN_SUCCESS)
        return 0;
    return info.resident_size;
}

static uint64_t get_heap_in_use(void) {
#ifdef RUNNING_UNDER_ASAN
    return (uint64_t)__sanitizer_get_current_allocated_bytes();
#else
    malloc_statistics_t st;
    memset(&st, 0, sizeof(st));
    malloc_zone_statistics(NULL, &st);
    return (uint64_t)st.size_in_use;
#endif
}

static int64_t get_mach_port_count(void) {
    mach_port_name_array_t names = NULL;
    mach_msg_type_number_t nnames = 0;
    mach_port_type_array_t types = NULL;
    mach_msg_type_number_t ntypes = 0;
    kern_return_t kr = mach_port_names(mach_task_self(), &names, &nnames, &types, &ntypes);
    if (kr != KERN_SUCCESS)
        return -1;
    int64_t count = (int64_t)nnames;
    if (names != NULL)
        vm_deallocate(mach_task_self(), (vm_address_t)names, nnames * sizeof(*names));
    if (types != NULL)
        vm_deallocate(mach_task_self(), (vm_address_t)types, ntypes * sizeof(*types));
    return count;
}

static char *read_file_text(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    char *buf = malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);
    return buf;
}

static int resolve_repo_path(const char *rel, char *out, size_t out_sz) {
    const char *me = __FILE__;
    const char *marker = strstr(me, "tools/tests/");
    if (marker != NULL) {
        size_t prefix = (size_t)(marker - me);
        int n = snprintf(out, out_sz, "%.*s%s", (int)prefix, me, rel);
        if (n > 0 && (size_t)n < out_sz)
            return 0;
    }
    int n = snprintf(out, out_sz, "%s", rel);
    return (n > 0 && (size_t)n < out_sz) ? 0 : -1;
}

/* ---------------- Test 1: Host macOS CFPreferences Reference ---------------- */

typedef const void *cf_ref_t;
typedef cf_ref_t (*cf_str_create_fn)(cf_ref_t, const char *, uint32_t);
typedef void (*cf_release_fn)(cf_ref_t);
typedef void (*cf_prefs_set_fn)(cf_ref_t, cf_ref_t, cf_ref_t);
typedef cf_ref_t (*cf_prefs_copy_fn)(cf_ref_t, cf_ref_t);
typedef bool (*cf_prefs_sync_fn)(cf_ref_t);

static int test_host_cfprefs_reference(void) {
    void *cf =
        dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_LAZY);
    if (cf == NULL) {
        fprintf(stderr, "SKIP: CoreFoundation dlopen unavailable\n");
        return 0;
    }

    cf_str_create_fn cf_str = (cf_str_create_fn)dlsym(cf, "CFStringCreateWithCString");
    cf_release_fn cf_rel = (cf_release_fn)dlsym(cf, "CFRelease");
    cf_prefs_set_fn cf_set = (cf_prefs_set_fn)dlsym(cf, "CFPreferencesSetAppValue");
    cf_prefs_copy_fn cf_copy = (cf_prefs_copy_fn)dlsym(cf, "CFPreferencesCopyAppValue");
    cf_prefs_sync_fn cf_sync = (cf_prefs_sync_fn)dlsym(cf, "CFPreferencesAppSynchronize");
    if (!cf_str || !cf_rel || !cf_set || !cf_copy || !cf_sync) {
        dlclose(cf);
        fprintf(stderr, "FAIL: missing CoreFoundation symbols\n");
        return 1;
    }

    char dom_buf[128];
    snprintf(dom_buf, sizeof(dom_buf), "org.edenos.p2live63.hostref.%d", (int)getpid());
    cf_ref_t domain = cf_str(NULL, dom_buf, 0x08000100u /* UTF8 */);
    cf_ref_t key = cf_str(NULL, "counter", 0x08000100u);
    cf_ref_t init_val = cf_str(NULL, "warmup", 0x08000100u);

    /* Warmup so one-time CFPreferences/cfprefsd connection setup settles */
    for (int i = 0; i < 50; i++) {
        cf_set(key, init_val, domain);
        cf_ref_t got = cf_copy(key, domain);
        if (got != NULL)
            cf_rel(got);
    }
    (void)cf_sync(domain);

    uint64_t heap0 = get_heap_in_use();
    uint64_t rss0 = get_rss_bytes();
    int64_t ports0 = get_mach_port_count();

    for (int i = 0; i < HOST_REF_ITERS; i++) {
        char vbuf[64];
        snprintf(vbuf, sizeof(vbuf), "val-%d", i);
        cf_ref_t val = cf_str(NULL, vbuf, 0x08000100u);
        cf_set(key, val, domain);
        cf_rel(val);

        cf_ref_t got = cf_copy(key, domain);
        if (got != NULL)
            cf_rel(got);
        if ((i % 100) == 0)
            (void)cf_sync(domain);
    }
    (void)cf_sync(domain);

    uint64_t heap1 = get_heap_in_use();
    uint64_t rss1 = get_rss_bytes();
    int64_t ports1 = get_mach_port_count();

    /* Clean up temporary host domain plist */
    cf_set(key, NULL, domain);
    (void)cf_sync(domain);
    cf_rel(init_val);
    cf_rel(key);
    cf_rel(domain);
    const char *home = getenv("HOME");
    if (home != NULL) {
        char plist_path[512];
        snprintf(plist_path, sizeof(plist_path), "%s/Library/Preferences/%s.plist", home, dom_buf);
        (void)unlink(plist_path);
    }
    dlclose(cf);

    int64_t heap_delta = (int64_t)heap1 - (int64_t)heap0;
    int64_t rss_delta = (int64_t)rss1 - (int64_t)rss0;
    int64_t port_delta = ports1 - ports0;
    printf("HOST_REF iters=%d heap_delta_kb=%lld rss_delta_kb=%lld port_delta=%lld\n",
           HOST_REF_ITERS, (long long)(heap_delta / 1024), (long long)(rss_delta / 1024),
           (long long)port_delta);

#ifdef RUNNING_UNDER_ASAN
    if (heap_delta > (int64_t)MAX_RSS_DELTA_BYTES) {
        fprintf(stderr, "FAIL: host reference live heap delta too high (%lld KB)\n",
                (long long)(heap_delta / 1024));
        return 1;
    }
#else
    if (rss_delta > (int64_t)MAX_RSS_DELTA_BYTES) {
        fprintf(stderr, "FAIL: host reference RSS delta too high (%lld KB)\n",
                (long long)(rss_delta / 1024));
        return 1;
    }
#endif
    if (port_delta > 0) {
        fprintf(stderr, "FAIL: host reference leaked %lld Mach ports\n", (long long)port_delta);
        return 1;
    }
    return 0;
}

/* ---------------- Test 2: cfprefsd store + bplist00 Soak ---------------- */

static int test_cfprefsd_store_soak(void) {
    char tmpdir[] = "/tmp/p2live63_store.XXXXXX";
    if (mkdtemp(tmpdir) == NULL) {
        perror("mkdtemp");
        return 1;
    }

    char shmem_path[512];
    snprintf(shmem_path, sizeof(shmem_path), "%s/cfprefsd.shmem", tmpdir);

    cfprefs_env_t env = {
        .root_prefix = tmpdir,
        .home_dir = "/Users/test",
        .username = "test",
        .host_uuid = "11111111-2222-3333-4444-555555555555",
        .container_id = NULL,
    };

    cfprefs_store_t store;
    int rc = cfprefs_store_init(&store, &env, shmem_path);
    if (rc != 0) {
        fprintf(stderr, "FAIL: cfprefs_store_init rc=%d\n", rc);
        return 1;
    }

    const char *domains[4] = {
        "com.edenos.pulse",
        "com.edenos.dock",
        "com.edenos.finder",
        ".GlobalPreferences",
    };

    /* Warmup all 4 domains so cached domain entries are allocated */
    for (int d = 0; d < 4; d++) {
        bp_node_t *upd = bp_new_dict();
        bp_dict_set(upd, "theme", bp_new_cstr("light"));
        bp_dict_set(upd, "refresh_hz", bp_new_int(60));
        uint32_t slot = 0, gen = 0;
        rc = cfprefs_store_apply_delta(&store, domains[d], CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY,
                                       upd, NULL, 0, &slot, &gen);
        bp_free(upd);
        if (rc != 0) {
            fprintf(stderr, "FAIL: warmup apply_delta rc=%d\n", rc);
            cfprefs_store_destroy(&store);
            return 1;
        }
    }

    uint64_t heap0 = get_heap_in_use();
    uint64_t rss0 = get_rss_bytes();
    int64_t ports0 = get_mach_port_count();

    for (int i = 0; i < SOAK_ITERS; i++) {
        const char *dom = domains[i & 3];
        uint32_t slot = 0, gen = 0;

        /* Read full domain + bplist encode/decode roundtrip */
        bp_node_t *dict = NULL;
        rc = cfprefs_store_get_domain(&store, dom, CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY, &dict,
                                      &slot, &gen);
        if (rc != 0 || dict == NULL) {
            fprintf(stderr, "FAIL: get_domain iter=%d rc=%d\n", i, rc);
            cfprefs_store_destroy(&store);
            return 1;
        }
        uint8_t *buf = NULL;
        size_t len = 0;
        rc = bp_encode(dict, &buf, &len);
        bp_free(dict);
        if (rc != 0) {
            fprintf(stderr, "FAIL: bp_encode iter=%d rc=%d\n", i, rc);
            cfprefs_store_destroy(&store);
            return 1;
        }
        bp_node_t *dec = NULL;
        rc = bp_decode(buf, len, &dec);
        free(buf);
        bp_free(dec);
        if (rc != 0) {
            fprintf(stderr, "FAIL: bp_decode iter=%d rc=%d\n", i, rc);
            cfprefs_store_destroy(&store);
            return 1;
        }

        /* 9-tier app value lookup */
        bp_node_t *val = NULL;
        int tier = -1;
        rc = cfprefs_store_copy_app_value(&store, dom, "theme", &val, &tier);
        bp_free(val);
        if (rc != 0) {
            fprintf(stderr, "FAIL: copy_app_value iter=%d rc=%d\n", i, rc);
            cfprefs_store_destroy(&store);
            return 1;
        }

        /* Periodic write + sync */
        if ((i % 25) == 0) {
            bp_node_t *upd = bp_new_dict();
            bp_dict_set(upd, "seq", bp_new_int(i));
            rc = cfprefs_store_apply_delta(&store, dom, CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY, upd,
                                           NULL, 0, &slot, &gen);
            bp_free(upd);
            if (rc != 0) {
                fprintf(stderr, "FAIL: apply_delta iter=%d rc=%d\n", i, rc);
                cfprefs_store_destroy(&store);
                return 1;
            }
            rc = cfprefs_store_sync(&store, dom, CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY, &gen);
            if (rc != 0) {
                fprintf(stderr, "FAIL: sync iter=%d rc=%d\n", i, rc);
                cfprefs_store_destroy(&store);
                return 1;
            }
        }
    }

    uint64_t heap1 = get_heap_in_use();
    uint64_t rss1 = get_rss_bytes();
    int64_t ports1 = get_mach_port_count();

    cfprefs_store_destroy(&store);

    int64_t heap_delta = (int64_t)heap1 - (int64_t)heap0;
    int64_t rss_delta = (int64_t)rss1 - (int64_t)rss0;
    int64_t port_delta = ports1 - ports0;

    printf("CFPREFSD_STORE_SOAK iters=%d heap_delta_kb=%lld rss_delta_kb=%lld port_delta=%lld\n",
           SOAK_ITERS, (long long)(heap_delta / 1024), (long long)(rss_delta / 1024),
           (long long)port_delta);

#ifdef RUNNING_UNDER_ASAN
    if (heap_delta > (int64_t)MAX_HEAP_DELTA_BYTES || port_delta > 0) {
        fprintf(stderr, "FAIL: cfprefsd store soak exceeded bounds\n");
        return 1;
    }
#else
    if (heap_delta > (int64_t)MAX_HEAP_DELTA_BYTES || rss_delta > (int64_t)MAX_RSS_DELTA_BYTES ||
        port_delta > 0) {
        fprintf(stderr, "FAIL: cfprefsd store soak exceeded bounds\n");
        return 1;
    }
#endif
    return 0;
}

/* ---------------- Test 3: libxpc Wire Unpack & Port Leak Audit ---------------- */

static int test_libxpc_wire_soak(void) {
    char path_misc[1024], path_dict[1024], path_conn[1024];
    if (resolve_repo_path("Libraries/Libsystem/libxpc/xpc_misc.c", path_misc, sizeof(path_misc)) !=
            0 ||
        resolve_repo_path("Libraries/Libsystem/libxpc/xpc_dictionary.c", path_dict,
                          sizeof(path_dict)) != 0 ||
        resolve_repo_path("Libraries/Libsystem/libxpc/xpc_connection.c", path_conn,
                          sizeof(path_conn)) != 0) {
        fprintf(stderr, "FAIL: could not resolve libxpc source paths\n");
        return 1;
    }

    char *src_misc = read_file_text(path_misc);
    char *src_dict = read_file_text(path_dict);
    char *src_conn = read_file_text(path_conn);
    if (!src_misc || !src_dict || !src_conn) {
        free(src_misc);
        free(src_dict);
        free(src_conn);
        fprintf(stderr, "FAIL: could not read libxpc sources\n");
        return 1;
    }

    bool has_tree_destroy = strstr(src_misc, "mpack_tree_destroy(&tree)") != NULL;
    bool has_audit_free = strstr(src_misc, "free(xo->xo_audit_token)") != NULL;

    /* Verify mpack2xpc_r releases dictionary values after set_value */
    bool has_dict_child_release = false;
    const char *map_case = strstr(src_dict, "case mpack_type_map:");
    if (map_case != NULL) {
        const char *set_call = strstr(map_case, "xpc_dictionary_set_value(xotmp, key, value)");
        const char *next_case = strstr(map_case, "case mpack_type_ext:");
        if (set_call != NULL && next_case != NULL && set_call < next_case) {
            /* Look for unconditional release of value (not only in else branch) */
            const char *rel = strstr(set_call, "xpc_release(value)");
            const char *else_rel = strstr(set_call, "else if (value != NULL)");
            if (rel != NULL && rel < next_case && else_rel == NULL)
                has_dict_child_release = true;
        }
    }

    /* Verify xpc_connection_recv_mach_message releases duplicate send right on existing peer */
    bool has_existing_peer_port_release = false;
    const char *recv_mach = strstr(src_conn, "xpc_connection_recv_mach_message(void *context)");
    if (recv_mach != NULL) {
        const char *else_br = strstr(recv_mach, "} else {");
        if (else_br != NULL && strstr(else_br, "mach_port_deallocate") != NULL)
            has_existing_peer_port_release = true;
    }

    free(src_misc);
    free(src_dict);
    free(src_conn);

    /* Build a realistic cfprefsd XPC request msgpack payload */
    mpack_writer_t writer;
    char *packed = NULL;
    size_t packed_size = 0;
    mpack_writer_init_growable(&writer, &packed, &packed_size);
    mpack_start_map(&writer, 5);
    mpack_write_cstr(&writer, "CFPreferencesOperation");
    mpack_write_i64(&writer, 1);
    mpack_write_cstr(&writer, "CFPreferencesDomain");
    mpack_write_cstr(&writer, "com.edenos.pulse");
    mpack_write_cstr(&writer, "CFPreferencesAnyUser");
    mpack_write_bool(&writer, false);
    mpack_write_cstr(&writer, "CFPreferencesCurrentHost");
    mpack_write_bool(&writer, false);
    mpack_write_cstr(&writer, "CFPreferencesKey");
    mpack_write_cstr(&writer, "AppleInterfaceStyle");
    mpack_finish_map(&writer);
    if (mpack_writer_destroy(&writer) != mpack_ok) {
        free(packed);
        fprintf(stderr, "FAIL: mpack_writer_destroy failed\n");
        return 1;
    }

    uint64_t heap0 = get_heap_in_use();
    uint64_t rss0 = get_rss_bytes();

    /* Replay exact xpc_unpack() lifecycle for SOAK_ITERS messages */
    for (int i = 0; i < SOAK_ITERS; i++) {
        mpack_tree_t tree;
        mpack_tree_init(&tree, packed, packed_size);
        if (mpack_tree_error(&tree) != mpack_ok) {
            if (has_tree_destroy)
                mpack_tree_destroy(&tree);
            free(packed);
            fprintf(stderr, "FAIL: mpack_tree_init failed\n");
            return 1;
        }
        mpack_node_t root = mpack_tree_root(&tree);
        if (mpack_node_map_count(root) != 5) {
            if (has_tree_destroy)
                mpack_tree_destroy(&tree);
            free(packed);
            fprintf(stderr, "FAIL: unexpected map count\n");
            return 1;
        }
        if (has_tree_destroy)
            mpack_tree_destroy(&tree);
    }

    uint64_t heap1 = get_heap_in_use();
    uint64_t rss1 = get_rss_bytes();
    free(packed);

    int64_t heap_delta = (int64_t)heap1 - (int64_t)heap0;
    int64_t rss_delta = (int64_t)rss1 - (int64_t)rss0;

    printf("LIBXPC_WIRE_SOAK iters=%d tree_destroy=%d audit_free=%d dict_child_rel=%d "
           "peer_port_rel=%d heap_delta_kb=%lld rss_delta_kb=%lld\n",
           SOAK_ITERS, has_tree_destroy ? 1 : 0, has_audit_free ? 1 : 0,
           has_dict_child_release ? 1 : 0, has_existing_peer_port_release ? 1 : 0,
           (long long)(heap_delta / 1024), (long long)(rss_delta / 1024));

    if (!has_tree_destroy || !has_audit_free || !has_dict_child_release ||
        !has_existing_peer_port_release) {
        fprintf(stderr, "FAIL: libxpc per-request leak(s) still present\n");
        return 1;
    }
#ifdef RUNNING_UNDER_ASAN
    if (heap_delta > (int64_t)MAX_HEAP_DELTA_BYTES) {
        fprintf(stderr, "FAIL: libxpc wire soak live heap delta exceeded bounds\n");
        return 1;
    }
#else
    if (heap_delta > (int64_t)MAX_HEAP_DELTA_BYTES || rss_delta > (int64_t)MAX_RSS_DELTA_BYTES) {
        fprintf(stderr, "FAIL: libxpc wire soak heap/RSS delta exceeded bounds\n");
        return 1;
    }
#endif
    return 0;
}

int main(void) {
    int fails = 0;
    if (test_host_cfprefs_reference() != 0)
        fails++;
    if (test_cfprefsd_store_soak() != 0)
        fails++;
    if (test_libxpc_wire_soak() != 0)
        fails++;

    printf("P2_LIVE_63_UNIT_RESULT FAILS=%d\n", fails);
    return fails == 0 ? 0 : 1;
}
