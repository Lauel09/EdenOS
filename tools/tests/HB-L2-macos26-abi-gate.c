/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L2-macos26-abi-gate.c — Dual-arch (arm64 + amd64) macOS 26 ABI probe.
 * Verifies:
 *  1. LDAP.framework C ABI (ldap_initialize, ldap_simple_bind_s, ldap_search_ext_s,
 *     ldap_unbind_ext_s, ldap_err2string, ldap_url_parse, ber_* helpers).
 *  2. /usr/lib/liblzma.5.dylib XZ 5.8.3 ABI (lzma_mt_block_size,
 *     lzma_stream_encoder_mt, lzma_stream_decoder_mt) with SHA-256 roundtrip parity.
 *  3. libSystem.B.dylib re-exports for libsystem_{oslog,sysctl,telemetry,trust,util,voucher}.dylib
 *     and libsystem_trace os_log / os_signpost runtime calls.
 */
#include <CommonCrypto/CommonDigest.h>
#include <LDAP/lber.h>
#include <LDAP/ldap.h>
#include <dlfcn.h>
#include <lzma.h>
#include <os/log.h>
#include <os/signpost.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sha256_hex(const uint8_t *buf, size_t len, char out[65])
{
	unsigned char digest[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256(buf, (CC_LONG)len, digest);
	for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++) {
		snprintf(out + i * 2, 3, "%02x", digest[i]);
	}
	out[64] = '\0';
}

static int test_ldap_abi(void)
{
	const char *s0 = ldap_err2string(LDAP_SUCCESS);
	const char *s1 = ldap_err2string(LDAP_SERVER_DOWN);
	if (!s0 || strcmp(s0, "Success") != 0 || !s1 || !*s1) {
		printf("PROBE_LDAP=FAIL err2string\n");
		return 1;
	}

	/* BER encode -> flatten -> decode roundtrip */
	BerElement *ber = ber_alloc_t(LBER_USE_DER);
	if (!ber) {
		printf("PROBE_LDAP=FAIL ber_alloc_t\n");
		return 1;
	}
	if (ber_printf(ber, "{is}", (ber_int_t)42, "eden-ldap-ok") < 0) {
		ber_free(ber, 1);
		printf("PROBE_LDAP=FAIL ber_printf\n");
		return 1;
	}
	struct berval *bv = NULL;
	if (ber_flatten(ber, &bv) < 0 || !bv || bv->bv_len == 0) {
		ber_free(ber, 1);
		printf("PROBE_LDAP=FAIL ber_flatten\n");
		return 1;
	}
	ber_free(ber, 1);

	BerElement *dec = ber_init(bv);
	ber_int_t out_i = 0;
	char *out_s = NULL;
	ber_tag_t tag = ber_scanf(dec, "{ia}", &out_i, &out_s);
	ber_free(dec, 1);
	ber_bvfree(bv);
	if (tag == LBER_ERROR || out_i != 42 || !out_s || strcmp(out_s, "eden-ldap-ok") != 0) {
		if (out_s) ber_memfree(out_s);
		printf("PROBE_LDAP=FAIL ber_scanf tag=%lu i=%d\n", (unsigned long)tag, (int)out_i);
		return 1;
	}
	ber_memfree(out_s);

	/* LDAP URL parsing (used by Homebrew libcurl) */
	LDAPURLDesc *lud = NULL;
	int urc = ldap_url_parse("ldap://127.0.0.1:389/dc=eden,dc=local?cn?sub?(objectClass=*)", &lud);
	if (urc != LDAP_SUCCESS || !lud || !lud->lud_host || strcmp(lud->lud_host, "127.0.0.1") != 0 ||
	    lud->lud_port != 389 || !lud->lud_dn || strcmp(lud->lud_dn, "dc=eden,dc=local") != 0) {
		if (lud) ldap_free_urldesc(lud);
		printf("PROBE_LDAP=FAIL ldap_url_parse rc=%d\n", urc);
		return 1;
	}
	ldap_free_urldesc(lud);

	/* LDAP handle lifecycle + set_option/get_option + bind/search/unbind symbols */
	LDAP *ld = NULL;
	int rc = ldap_initialize(&ld, "ldap://127.0.0.1:1");
	if (rc != LDAP_SUCCESS || !ld) {
		printf("PROBE_LDAP=FAIL ldap_initialize rc=%d\n", rc);
		return 1;
	}
	int ver = LDAP_VERSION3;
	int got_ver = 0;
	(void)ldap_set_option(ld, LDAP_OPT_PROTOCOL_VERSION, &ver);
	(void)ldap_get_option(ld, LDAP_OPT_PROTOCOL_VERSION, &got_ver);
	if (got_ver != LDAP_VERSION3) {
		ldap_unbind_ext_s(ld, NULL, NULL);
		printf("PROBE_LDAP=FAIL option ver=%d\n", got_ver);
		return 1;
	}

	/* Verify bind/search fail cleanly on unreachable loopback port (no crash) */
	struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
	(void)ldap_set_option(ld, LDAP_OPT_NETWORK_TIMEOUT, &tv);
	int brc = ldap_simple_bind_s(ld, NULL, NULL);
	LDAPMessage *res = NULL;
	int src = ldap_search_ext_s(ld, "dc=eden,dc=local", LDAP_SCOPE_SUBTREE,
	    "(objectClass=*)", NULL, 0, NULL, NULL, &tv, 1, &res);
	if (res) ldap_msgfree(res);
	int urc2 = ldap_unbind_ext_s(ld, NULL, NULL);
	(void)brc;
	(void)src;
	(void)urc2;

	printf("PROBE_LDAP=OK err0=%s ber_i=%d\n", s0, (int)out_i);
	return 0;
}

static int test_lzma_mt(void)
{
	/* Deterministic 256 KiB payload */
	const size_t raw_len = 262144;
	uint8_t *raw = (uint8_t *)malloc(raw_len);
	if (!raw) return 1;
	uint32_t state = 0x51A7F00Du;
	for (size_t i = 0; i < raw_len; i++) {
		if ((i & 63) < 40) {
			raw[i] = (uint8_t)('A' + (i % 26));
		} else {
			state = state * 1664525u + 1013904223u;
			raw[i] = (uint8_t)(state >> 24);
		}
	}
	char raw_sha[65];
	sha256_hex(raw, raw_len, raw_sha);

	lzma_mt mt_enc;
	memset(&mt_enc, 0, sizeof(mt_enc));
	mt_enc.flags = 0;
	mt_enc.threads = 2;
	mt_enc.block_size = 65536;
	mt_enc.timeout = 0;
	mt_enc.preset = 1;
	mt_enc.filters = NULL;
	mt_enc.check = LZMA_CHECK_CRC64;

	uint64_t suggested_bs = lzma_mt_block_size(NULL);
	/* With preset-only filters=NULL, lzma_mt_block_size(filters) is tested with an explicit filter chain */
	lzma_options_lzma opt_lzma2;
	lzma_lzma_preset(&opt_lzma2, 1);
	lzma_filter filters[2] = {
		{ .id = LZMA_FILTER_LZMA2, .options = &opt_lzma2 },
		{ .id = LZMA_VLI_UNKNOWN, .options = NULL }
	};
	suggested_bs = lzma_mt_block_size(filters);
	if (suggested_bs == 0 || suggested_bs == UINT64_MAX) {
		free(raw);
		printf("PROBE_LZMA=FAIL mt_block_size=%llu\n", (unsigned long long)suggested_bs);
		return 1;
	}

	/* Multithreaded encode */
	size_t comp_cap = raw_len + 65536;
	uint8_t *comp = (uint8_t *)malloc(comp_cap);
	if (!comp) { free(raw); return 1; }

	lzma_stream strm = LZMA_STREAM_INIT;
	lzma_ret ret = lzma_stream_encoder_mt(&strm, &mt_enc);
	if (ret != LZMA_OK) {
		free(comp); free(raw);
		printf("PROBE_LZMA=FAIL encoder_mt_init ret=%d\n", (int)ret);
		return 1;
	}
	strm.next_in = raw;
	strm.avail_in = raw_len;
	strm.next_out = comp;
	strm.avail_out = comp_cap;
	ret = lzma_code(&strm, LZMA_FINISH);
	size_t comp_len = strm.total_out;
	lzma_end(&strm);
	if (ret != LZMA_STREAM_END || comp_len == 0) {
		free(comp); free(raw);
		printf("PROBE_LZMA=FAIL encoder_mt_code ret=%d out=%zu\n", (int)ret, comp_len);
		return 1;
	}

	/* Multithreaded decode */
	uint8_t *dec = (uint8_t *)malloc(raw_len + 4096);
	if (!dec) { free(comp); free(raw); return 1; }

	lzma_mt mt_dec;
	memset(&mt_dec, 0, sizeof(mt_dec));
	mt_dec.flags = LZMA_CONCATENATED;
	mt_dec.threads = 2;
	mt_dec.timeout = 0;
	mt_dec.memlimit_threading = 64 * 1024 * 1024;
	mt_dec.memlimit_stop = 128 * 1024 * 1024;

	lzma_stream dstrm = LZMA_STREAM_INIT;
	ret = lzma_stream_decoder_mt(&dstrm, &mt_dec);
	if (ret != LZMA_OK) {
		free(dec); free(comp); free(raw);
		printf("PROBE_LZMA=FAIL decoder_mt_init ret=%d\n", (int)ret);
		return 1;
	}
	dstrm.next_in = comp;
	dstrm.avail_in = comp_len;
	dstrm.next_out = dec;
	dstrm.avail_out = raw_len + 4096;
	ret = lzma_code(&dstrm, LZMA_FINISH);
	size_t dec_len = dstrm.total_out;
	lzma_end(&dstrm);
	if (ret != LZMA_STREAM_END || dec_len != raw_len) {
		free(dec); free(comp); free(raw);
		printf("PROBE_LZMA=FAIL decoder_mt_code ret=%d out=%zu\n", (int)ret, dec_len);
		return 1;
	}

	char dec_sha[65];
	sha256_hex(dec, dec_len, dec_sha);
	int eq = (strcmp(raw_sha, dec_sha) == 0);
	free(dec);
	free(comp);
	free(raw);
	if (!eq) {
		printf("PROBE_LZMA=FAIL sha_mismatch raw=%s dec=%s\n", raw_sha, dec_sha);
		return 1;
	}
	printf("PROBE_LZMA=OK ver=%s mt_bs=%llu comp=%zu sha256=%s\n",
	    lzma_version_string(), (unsigned long long)suggested_bs, comp_len, dec_sha);
	return 0;
}

static int test_libsystem_and_trace(int check_eden_reexports)
{
	/* Exercise os_log and os_signpost runtime ABI */
	os_log_t log = os_log_create("org.edenos.abi", "hb_l2");
	if (!log) {
		printf("PROBE_TRACE=FAIL os_log_create\n");
		return 1;
	}
	(void)os_log_type_enabled(log, OS_LOG_TYPE_DEFAULT);
	os_log(log, "HB_L2_OSLOG_PROBE_OK");
	os_signpost_id_t spid = os_signpost_id_generate(log);
	(void)os_signpost_enabled(log);
	os_signpost_interval_begin(log, spid, "hb_l2_interval");
	os_signpost_interval_end(log, spid, "hb_l2_interval");
	printf("PROBE_TRACE=OK spid=%llu\n", (unsigned long long)spid);

	if (check_eden_reexports) {
		static const char *const libs[6] = {
			"/usr/lib/system/libsystem_oslog.dylib",
			"/usr/lib/system/libsystem_sysctl.dylib",
			"/usr/lib/system/libsystem_telemetry.dylib",
			"/usr/lib/system/libsystem_trust.dylib",
			"/usr/lib/system/libsystem_util.dylib",
			"/usr/lib/system/libsystem_voucher.dylib",
		};
		for (int i = 0; i < 6; i++) {
			void *h = dlopen(libs[i], RTLD_LAZY | RTLD_NOLOAD);
			if (!h) h = dlopen(libs[i], RTLD_LAZY);
			if (!h) {
				printf("PROBE_REEXPORTS=FAIL dlopen %s err=%s\n", libs[i], dlerror());
				return 1;
			}
		}
		/* Verify key symbols resolve via RTLD_DEFAULT */
		static const char *const syms[] = {
			"os_log_create",
			"os_log_type_enabled",
			"os_signpost_id_generate",
			"os_signpost_enabled",
			"sysctlbyname",
			"voucher_copy",
		};
		for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
			if (!dlsym(RTLD_DEFAULT, syms[i])) {
				printf("PROBE_REEXPORTS=FAIL dlsym %s\n", syms[i]);
				return 1;
			}
		}
		printf("PROBE_REEXPORTS=OK count=6\n");
	}
	return 0;
}

int main(int argc, char **argv)
{
	int check_eden_reexports = 1;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--host") == 0) {
			check_eden_reexports = 0;
		}
	}
	int fails = 0;
	fails += test_ldap_abi();
	fails += test_lzma_mt();
	fails += test_libsystem_and_trace(check_eden_reexports);
	printf("HB_L2_PROBE_DONE fails=%d\n", fails);
	return fails == 0 ? 0 : 1;
}
