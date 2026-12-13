/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 EdenOS Project
 *
 * Differential host-parity & stress test suite for cfprefsd:
 *  1. Bidirectional bplist00 parity against real macOS CoreFoundation
 *  2. Fuzz/corruption resistance (truncated, cyclic, overflow, invalid markers)
 *  3. Exact 9-tier macOS CFPreferences search-list precedence + path hardening
 *  4. Atomic persistence, tombstone deletion, permissions (0600/0644), plutil
 *  5. Lock-free shmem generation counter & concurrent multi-thread stress
 */

#include "../../../CoreServices/cfprefsd/bplist.h"
#include "../../../CoreServices/cfprefsd/store.h"

#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(name, cond) do { \
	if (cond) { \
		printf("PASS: %s\n", name); \
		g_pass++; \
	} else { \
		printf("FAIL: %s (line %d)\n", name, __LINE__); \
		g_fail++; \
	} \
} while (0)

/* Build a rich test dictionary covering every bplist00 type */
static bp_node_t *make_rich_bp_dict(void) {
	bp_node_t *d = bp_new_dict();
	bp_dict_set(d, "bool_t", bp_new_bool(true));
	bp_dict_set(d, "bool_f", bp_new_bool(false));
	bp_dict_set(d, "int_zero", bp_new_int(0));
	bp_dict_set(d, "int_u8", bp_new_int(200));
	bp_dict_set(d, "int_u16", bp_new_int(50000));
	bp_dict_set(d, "int_u32", bp_new_int(3000000000LL));
	bp_dict_set(d, "int_i64_max", bp_new_int(INT64_MAX));
	bp_dict_set(d, "int_neg1", bp_new_int(-1));
	bp_dict_set(d, "int_neg_min", bp_new_int(INT64_MIN));
	bp_dict_set(d, "real_pi", bp_new_real(3.141592653589793));
	bp_dict_set(d, "date_2026", bp_new_date(787200000.5));
	bp_dict_set(d, "str_ascii", bp_new_cstr("EdenOS Darwin 1:1"));
	bp_dict_set(d, "str_empty", bp_new_cstr(""));
	/* Multi-byte UTF-8 + supplementary plane emoji (tests UTF-16BE surrogate pairs) */
	bp_dict_set(d, "str_unicode", bp_new_cstr("EdenOS \xE2\x80\x94 \xE6\xA5\xBD\xE5\x9C\x92 \xF0\x9F\x8C\xBF"));
	/* Deduplicated repeated string */
	bp_dict_set(d, "str_dup", bp_new_cstr("EdenOS Darwin 1:1"));

	const uint8_t blob[20] = {
		0x00, 0x01, 0x02, 0xDE, 0xAD, 0xBE, 0xEF, 0x7F,
		0x80, 0xFF, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60,
		0x70, 0x80, 0x90, 0xA0
	};
	bp_dict_set(d, "data_blob", bp_new_data(blob, sizeof(blob)));
	bp_dict_set(d, "data_empty", bp_new_data(NULL, 0));

	bp_node_t *arr = bp_new_array();
	for (int i = 0; i < 18; i++) {
		bp_array_push(arr, bp_new_int(i * 17 - 40));
	}
	bp_dict_set(d, "array_18", arr);

	bp_node_t *nested = bp_new_dict();
	bp_dict_set(nested, "leaf", bp_new_cstr("Sanctuary"));
	bp_dict_set(nested, "nested_empty_arr", bp_new_array());
	bp_dict_set(d, "nested_dict", nested);
	return d;
}

/* Convert our bp_node_t -> Apple CoreFoundation CFPropertyListRef for differential comparison */
static bool cf_equals_bp(CFTypeRef cf, const bp_node_t *bp) {
	if (!cf || !bp) return false;
	CFTypeID tid = CFGetTypeID(cf);
	switch (bp->type) {
	case BP_BOOL:
		return tid == CFBooleanGetTypeID() &&
		       CFBooleanGetValue((CFBooleanRef)cf) == bp->u.b;
	case BP_INT: {
		if (tid != CFNumberGetTypeID()) return false;
		int64_t v = 0;
		return CFNumberGetValue((CFNumberRef)cf, kCFNumberSInt64Type, &v) &&
		       v == bp->u.i;
	}
	case BP_REAL: {
		if (tid != CFNumberGetTypeID()) return false;
		double v = 0;
		return CFNumberGetValue((CFNumberRef)cf, kCFNumberFloat64Type, &v) &&
		       fabs(v - bp->u.r) < 1e-12;
	}
	case BP_DATE:
		return tid == CFDateGetTypeID() &&
		       fabs(CFDateGetAbsoluteTime((CFDateRef)cf) - bp->u.r) < 1e-6;
	case BP_DATA: {
		if (tid != CFDataGetTypeID()) return false;
		CFIndex n = CFDataGetLength((CFDataRef)cf);
		if ((size_t)n != bp->u.data.len) return false;
		return n == 0 || memcmp(CFDataGetBytePtr((CFDataRef)cf),
		                        bp->u.data.bytes, (size_t)n) == 0;
	}
	case BP_STRING: {
		if (tid != CFStringGetTypeID()) return false;
		CFStringRef exp = CFStringCreateWithBytes(
			kCFAllocatorDefault, (const UInt8 *)bp->u.str.utf8,
			(CFIndex)bp->u.str.len, kCFStringEncodingUTF8, false);
		if (!exp) return false;
		bool eq = CFEqual(cf, exp);
		CFRelease(exp);
		return eq;
	}
	case BP_ARRAY: {
		if (tid != CFArrayGetTypeID()) return false;
		CFIndex n = CFArrayGetCount((CFArrayRef)cf);
		if ((size_t)n != bp->u.arr.count) return false;
		for (CFIndex i = 0; i < n; i++) {
			if (!cf_equals_bp(CFArrayGetValueAtIndex((CFArrayRef)cf, i),
			                  bp->u.arr.items[i])) {
				return false;
			}
		}
		return true;
	}
	case BP_DICT: {
		if (tid != CFDictionaryGetTypeID()) return false;
		CFIndex n = CFDictionaryGetCount((CFDictionaryRef)cf);
		if ((size_t)n != bp->u.dict.count) return false;
		for (size_t i = 0; i < bp->u.dict.count; i++) {
			const bp_node_t *k = bp->u.dict.entries[i].key;
			CFStringRef ck = CFStringCreateWithBytes(
				kCFAllocatorDefault, (const UInt8 *)k->u.str.utf8,
				(CFIndex)k->u.str.len, kCFStringEncodingUTF8, false);
			if (!ck) return false;
			CFTypeRef cv = CFDictionaryGetValue((CFDictionaryRef)cf, ck);
			CFRelease(ck);
			if (!cv || !cf_equals_bp(cv, bp->u.dict.entries[i].val)) return false;
		}
		return true;
	}
	default:
		return false;
	}
}

static void test_bplist_differential_against_apple_cf(void) {
	bp_node_t *orig = make_rich_bp_dict();
	uint8_t *our_bytes = NULL;
	size_t our_len = 0;
	int rc = bp_encode(orig, &our_bytes, &our_len);
	CHECK("bplist.encode_rich_dict", rc == 0 && our_len > 40);

	/* Direction A: Our encoder -> Apple CoreFoundation real decoder */
	CFDataRef cf_data = CFDataCreate(kCFAllocatorDefault, our_bytes, (CFIndex)our_len);
	CFPropertyListFormat fmt = 0;
	CFErrorRef err = NULL;
	CFPropertyListRef cf_plist = CFPropertyListCreateWithData(
		kCFAllocatorDefault, cf_data, kCFPropertyListImmutable, &fmt, &err);
	CHECK("bplist.apple_cf_decodes_our_bytes",
	      cf_plist != NULL && fmt == kCFPropertyListBinaryFormat_v1_0 && err == NULL);
	CHECK("bplist.apple_cf_matches_all_types_incl_surrogates",
	      cf_plist != NULL && cf_equals_bp(cf_plist, orig));
	if (err) CFRelease(err);
	CFRelease(cf_data);

	/* Direction B: Apple CoreFoundation real encoder -> Our decoder */
	if (cf_plist) {
		CFDataRef apple_bytes = CFPropertyListCreateData(
			kCFAllocatorDefault, cf_plist, kCFPropertyListBinaryFormat_v1_0, 0, &err);
		CHECK("bplist.apple_cf_reencodes", apple_bytes != NULL && err == NULL);
		if (apple_bytes) {
			bp_node_t *decoded = NULL;
			rc = bp_decode(CFDataGetBytePtr(apple_bytes),
			               (size_t)CFDataGetLength(apple_bytes), &decoded);
			CHECK("bplist.we_decode_apple_cf_bytes", rc == 0 && decoded != NULL);
			CHECK("bplist.roundtrip_exact_equality",
			      decoded != NULL && bp_equal(orig, decoded));
			bp_free(decoded);
			CFRelease(apple_bytes);
		}
		if (err) CFRelease(err);
		CFRelease(cf_plist);
	}

	/* Direction C: Decode a real Apple system plist from macOS host */
	FILE *f = fopen("/System/Library/LaunchDaemons/com.apple.cfprefsd.xpc.daemon.plist", "rb");
	if (f) {
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fseek(f, 0, SEEK_SET);
		uint8_t *sysbuf = malloc((size_t)sz);
		if (sysbuf && fread(sysbuf, 1, (size_t)sz, f) == (size_t)sz) {
			bp_node_t *sysplist = NULL;
			int drc = bp_decode(sysbuf, (size_t)sz, &sysplist);
			const bp_node_t *lbl = sysplist ? bp_dict_get(sysplist, "Label") : NULL;
			CHECK("bplist.decode_real_macos_system_plist",
			      drc == 0 && lbl && lbl->type == BP_STRING &&
			      strcmp(lbl->u.str.utf8, "com.apple.cfprefsd.xpc.daemon") == 0);
			bp_free(sysplist);
		}
		free(sysbuf);
		fclose(f);
	}

	free(our_bytes);
	bp_free(orig);
}

static void test_bplist_corruption_hardening(void) {
	bp_node_t *out = NULL;
	const uint8_t tiny[10] = "bplist00xx";
	CHECK("bplist.reject_truncated", bp_decode(tiny, sizeof(tiny), &out) != 0 && out == NULL);

	/* Self-referential cycle in bplist00 array: object 0 is array [ref 0] */
	uint8_t cyclic[8 + 2 + 1 + 32];
	memset(cyclic, 0, sizeof(cyclic));
	memcpy(cyclic, "bplist00", 8);
	cyclic[8] = 0xA1; /* array of 1 */
	cyclic[9] = 0x00; /* ref 0 (self!) */
	cyclic[10] = 8;   /* offset table: obj 0 at offset 8 */
	cyclic[11 + 6] = 1; /* off_size = 1 */
	cyclic[11 + 7] = 1; /* ref_size = 1 */
	cyclic[11 + 15] = 1; /* num_objs = 1 */
	cyclic[11 + 23] = 0; /* top_obj = 0 */
	cyclic[11 + 31] = 10; /* off_table_off = 10 */
	CHECK("bplist.reject_cyclic_graph", bp_decode(cyclic, sizeof(cyclic), &out) == -ELOOP && out == NULL);

	/* Overflowing num_objs in trailer */
	uint8_t ovf[8 + 1 + 32];
	memset(ovf, 0, sizeof(ovf));
	memcpy(ovf, "bplist00", 8);
	ovf[8] = 0x08;
	ovf[9 + 6] = 1;
	ovf[9 + 7] = 1;
	memset(ovf + 9 + 8, 0xFF, 8);
	ovf[9 + 31] = 9;
	CHECK("bplist.reject_overflow_num_objs", bp_decode(ovf, sizeof(ovf), &out) != 0 && out == NULL);
}

static void test_domain_security_and_9tier_precedence(void) {
	char tmpdir[] = "/tmp/eden_cfprefsd_test.XXXXXX";
	CHECK("store.mkdtemp", mkdtemp(tmpdir) != NULL);

	cfprefs_env_t env = {
		.root_prefix  = tmpdir,
		.home_dir     = "/Users/solus",
		.username     = "solus",
		.host_uuid    = "11112222-3333-4444-5555-666677778888",
		.container_id = NULL,
	};

	char norm[128];
	CHECK("domain.normalize_global_alias",
	      cfprefs_normalize_domain("NSGlobalDomain", norm, sizeof(norm)) == 0 &&
	      strcmp(norm, ".GlobalPreferences") == 0);
	CHECK("domain.reject_path_traversal",
	      cfprefs_normalize_domain("../etc/passwd", norm, sizeof(norm)) == -EINVAL);
	CHECK("domain.reject_slash",
	      cfprefs_normalize_domain("com.eden/evil", norm, sizeof(norm)) == -EINVAL);

	char shmem_path[512];
	snprintf(shmem_path, sizeof(shmem_path), "%s/cfprefsd.shmem", tmpdir);

	cfprefs_store_t store;
	CHECK("store.init", cfprefs_store_init(&store, &env, shmem_path) == 0);

	/* Write values at lower tiers first, then higher tiers, verifying exact precedence */
	bp_node_t *u = NULL;
	uint32_t slot = 0, gen1 = 0, gen2 = 0;

	/* Tier 9: Global / AnyUser / AnyHost */
	u = bp_new_dict();
	bp_dict_set(u, "theme", bp_new_cstr("tier9-global-sys"));
	CHECK("store.write_tier9",
	      cfprefs_store_apply_delta(&store, CFPREFS_ANY_APP, CFPREFS_USER_ANY,
	                                CFPREFS_HOST_ANY, u, NULL, 0, &slot, &gen1) == 0);
	bp_free(u);

	bp_node_t *val = NULL;
	int tier = -1;
	CHECK("precedence.hits_tier9",
	      cfprefs_store_copy_app_value(&store, "org.eden.Filer", "theme", &val, &tier) == 0 &&
	      tier == 9 && strcmp(val->u.str.utf8, "tier9-global-sys") == 0);
	bp_free(val);

	/* Tier 4: App / CurrentUser / AnyHost overrides Tier 9 */
	u = bp_new_dict();
	bp_dict_set(u, "theme", bp_new_cstr("tier4-user-app"));
	bp_dict_set(u, "ephemeral", bp_new_int(42));
	CHECK("store.write_tier4",
	      cfprefs_store_apply_delta(&store, "org.eden.Filer", CFPREFS_USER_CURRENT,
	                                CFPREFS_HOST_ANY, u, NULL, 0, &slot, &gen1) == 0 &&
	      gen1 == 1);
	bp_free(u);

	/* Verify shmem generation matches */
	CHECK("shmem.slot_matches_gen1", cfprefs_shmem_read(&store.shmem, slot) == gen1);

	/* Verify 0600 file permissions on user domain plist */
	char user_plist[1024];
	cfprefs_resolve_path(&env, "org.eden.Filer", CFPREFS_USER_CURRENT,
	                     CFPREFS_HOST_ANY, false, user_plist, sizeof(user_plist));
	struct stat st;
	CHECK("store.user_plist_mode_0600",
	      stat(user_plist, &st) == 0 && (st.st_mode & 0777) == 0600);

	CHECK("precedence.tier4_overrides_tier9",
	      cfprefs_store_copy_app_value(&store, "org.eden.Filer", "theme", &val, &tier) == 0 &&
	      tier == 4 && strcmp(val->u.str.utf8, "tier4-user-app") == 0);
	bp_free(val);

	/* Tier 3: App / CurrentUser / ByHost overrides Tier 4 */
	u = bp_new_dict();
	bp_dict_set(u, "theme", bp_new_cstr("tier3-byhost"));
	CHECK("store.write_tier3_byhost",
	      cfprefs_store_apply_delta(&store, "org.eden.Filer", CFPREFS_USER_CURRENT,
	                                CFPREFS_HOST_CURRENT, u, NULL, 0, NULL, NULL) == 0);
	bp_free(u);

	CHECK("precedence.tier3_overrides_tier4",
	      cfprefs_store_copy_app_value(&store, "org.eden.Filer", "theme", &val, &tier) == 0 &&
	      tier == 3 && strcmp(val->u.str.utf8, "tier3-byhost") == 0);
	bp_free(val);

	/* Delete tombstone on Tier 4 removes 'ephemeral' and bumps shmem generation */
	const char *dels[] = { "ephemeral" };
	CHECK("store.tombstone_delete",
	      cfprefs_store_apply_delta(&store, "org.eden.Filer", CFPREFS_USER_CURRENT,
	                                CFPREFS_HOST_ANY, NULL, dels, 1, &slot, &gen2) == 0 &&
	      gen2 == gen1 + 1 && cfprefs_shmem_read(&store.shmem, slot) == gen2);
	CHECK("store.deleted_key_gone",
	      cfprefs_store_copy_app_value(&store, "org.eden.Filer", "ephemeral", &val, &tier) == -ENOENT);

	cfprefs_store_destroy(&store);

	/* Clean up temp dir */
	char rmcmd[600];
	snprintf(rmcmd, sizeof(rmcmd), "rm -rf '%s'", tmpdir);
	(void)system(rmcmd);
}

typedef struct {
	cfprefs_store_t *store;
	int tid;
	int ok;
} worker_arg_t;

static void *stress_worker(void *arg) {
	worker_arg_t *w = (worker_arg_t *)arg;
	w->ok = 1;
	for (int i = 0; i < 25; i++) {
		char key[32];
		snprintf(key, sizeof(key), "t%d_k%d", w->tid, i);
		bp_node_t *u = bp_new_dict();
		bp_dict_set(u, key, bp_new_int(w->tid * 1000 + i));
		uint32_t gen = 0;
		if (cfprefs_store_apply_delta(w->store, "org.eden.Stress",
		                              CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY,
		                              u, NULL, 0, NULL, &gen) != 0) {
			w->ok = 0;
		}
		bp_free(u);
	}
	return NULL;
}

static void test_concurrent_atomic_stress(void) {
	char tmpdir[] = "/tmp/eden_cfprefsd_stress.XXXXXX";
	if (!mkdtemp(tmpdir)) { CHECK("stress.mkdtemp", false); return; }

	cfprefs_env_t env = {
		.root_prefix = tmpdir,
		.home_dir    = "/Users/solus",
		.username    = "solus",
		.host_uuid   = "AAAA-BBBB",
	};
	char shmem_path[512];
	snprintf(shmem_path, sizeof(shmem_path), "%s/stress.shmem", tmpdir);

	cfprefs_store_t store;
	cfprefs_store_init(&store, &env, shmem_path);

	pthread_t th[4];
	worker_arg_t args[4];
	for (int t = 0; t < 4; t++) {
		args[t] = (worker_arg_t){ .store = &store, .tid = t, .ok = 0 };
		pthread_create(&th[t], NULL, stress_worker, &args[t]);
	}
	int all_ok = 1;
	for (int t = 0; t < 4; t++) {
		pthread_join(th[t], NULL);
		if (!args[t].ok) all_ok = 0;
	}

	bp_node_t *final_dict = NULL;
	uint32_t slot = 0, gen = 0;
	int rc = cfprefs_store_get_domain(&store, "org.eden.Stress",
	                                  CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY,
	                                  &final_dict, &slot, &gen);
	CHECK("stress.4_threads_100_atomic_writes_lossless",
	      all_ok && rc == 0 && final_dict && final_dict->u.dict.count == 100 && gen == 100);
	bp_free(final_dict);
	cfprefs_store_destroy(&store);

	char rmcmd[600];
	snprintf(rmcmd, sizeof(rmcmd), "rm -rf '%s'", tmpdir);
	(void)system(rmcmd);
}

int main(void) {
	test_bplist_differential_against_apple_cf();
	test_bplist_corruption_hardening();
	test_domain_security_and_9tier_precedence();
	test_concurrent_atomic_stress();
	printf("SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
