/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host-differential & concurrency test suite for EdenOS /usr/libexec/pboard.
 *
 * Verifies:
 *   1. Canonical pasteboard aliasing & unique pasteboard lifecycle.
 *   2. Monotonic changeCount & PB_SYNC_MODIFIED / PB_SYNC_CLIENT_IS_OWNER.
 *   3. Multi-item, multi-UTI binary-safe storage & flavor flags
 *      (SenderOnly, RequestOnly, Duplicate rejection, non-owner rejection).
 *   4. Cross-peer Lazy Promise Provider materialization, caching,
 *      stale-generation race rejection, and dead-owner disconnect handling.
 *   5. UTF-8 <-> UTF-16LE / UTF-16BE(BOM) & legacy NSPasteboardType <-> UTI
 *      translation cross-checked against Apple CoreFoundation CFString.
 *   6. Memory quota enforcement & invalid UTF-8 U+FFFD hardening.
 *   7. 8-thread 400-operation concurrency stress test under ASan/UBSan.
 */

#include "store.h"
#include "uti_translate.h"

#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, fmt, ...)                                                 \
    do {                                                                      \
        if (cond) {                                                           \
            g_pass++;                                                         \
        } else {                                                              \
            g_fail++;                                                         \
            fprintf(stderr, "FAIL [%s:%d]: " fmt "\n", __func__, __LINE__,    \
                    ##__VA_ARGS__);                                           \
        }                                                                     \
    } while (0)

/* =========================================================================
 * 1. Canonical Names, Unique Boards & Sync/Ownership State Machine
 * ========================================================================= */

static void test_names_and_sync(void) {
    pb_store_t *s = pb_store_create(NULL);
    CHECK(s != NULL, "pb_store_create");

    char name[128];
    uint64_t gen1 = 0u, gen2 = 0u;
    CHECK(pb_store_open(s, "NSGeneralPboard", 10u, name, sizeof(name), &gen1) == PB_OK &&
              strcmp(name, "com.apple.pasteboard.clipboard") == 0 && gen1 == 1u,
          "NSGeneralPboard -> canonical clipboard");

    uint32_t sflags = 0u;
    CHECK(pb_store_sync(s, "NSGeneralPboard", 10u, 0u, &gen2, &sflags) == PB_OK &&
              gen2 == 1u && (sflags & PB_SYNC_MODIFIED) != 0u &&
              (sflags & PB_SYNC_CLIENT_IS_OWNER) == 0u,
          "initial sync reports MODIFIED and not owner");

    /* Clear assigns ownership to peer 10 and increments changeCount */
    CHECK(pb_store_clear(s, "NSGeneralPboard", 10u, &gen2) == PB_OK && gen2 == 2u,
          "clear increments changeCount to 2");

    CHECK(pb_store_sync(s, "com.apple.pasteboard.clipboard", 10u, 2u, &gen1, &sflags) == PB_OK &&
              gen1 == 2u && (sflags & PB_SYNC_MODIFIED) == 0u &&
              (sflags & PB_SYNC_CLIENT_IS_OWNER) != 0u,
          "owner sync at current gen -> IS_OWNER, not MODIFIED");

    CHECK(pb_store_sync(s, "NSGeneralPboard", 20u, 1u, &gen1, &sflags) == PB_OK &&
              gen1 == 2u && (sflags & PB_SYNC_MODIFIED) != 0u &&
              (sflags & PB_SYNC_CLIENT_IS_OWNER) == 0u,
          "other peer sync -> MODIFIED, not owner");

    /* Non-owner cannot put flavors */
    CHECK(pb_store_put_flavor(s, "NSGeneralPboard", 20u, 1u,
                              "public.utf8-plain-text",
                              (const uint8_t *)"nope", 4u, 0u) == PB_ERR_NOT_OWNER,
          "non-owner put_flavor rejected");

    /* Unique pasteboard lifecycle */
    char uname[128];
    CHECK(pb_store_open(s, NULL, 30u, uname, sizeof(uname), &gen1) == PB_OK &&
              strncmp(uname, "com.apple.pasteboard.unique.", 28) == 0,
          "unique pasteboard created: %s", uname);
    CHECK(pb_store_release_unique(s, uname, 99u) == PB_ERR_NOT_OWNER,
          "non-owner cannot release unique board");
    CHECK(pb_store_release_unique(s, uname, 30u) == PB_OK,
          "owner releases unique board");
    CHECK(pb_store_sync(s, uname, 30u, 0u, &gen1, &sflags) == PB_ERR_NOT_FOUND,
          "released unique board is gone");

    pb_store_destroy(s);
}

/* =========================================================================
 * 2. Multi-Item, Multi-UTI, Binary Safety & Flavor Flags
 * ========================================================================= */

static void test_items_and_flags(void) {
    pb_store_t *s = pb_store_create(NULL);
    uint64_t gen = 0u;
    CHECK(pb_store_clear(s, "NSDragPboard", 100u, &gen) == PB_OK, "clear drag");

    const uint8_t bin_data[] = {0x89, 'P', 'N', 'G', 0x00, 0x01, 0x02, 0xff};
    CHECK(pb_store_put_flavor(s, "NSDragPboard", 100u, 1001u,
                              "NSPasteboardTypePNG", bin_data, sizeof(bin_data),
                              PB_FLAVOR_NO_FLAGS) == PB_OK,
          "put PNG flavor");
    CHECK(pb_store_put_flavor(s, "NSDragPboard", 100u, 1001u, "public.png",
                              bin_data, sizeof(bin_data), 0u) ==
              PB_ERR_DUPLICATE_FLAVOR,
          "duplicate canonical UTI rejected");
    CHECK(pb_store_put_flavor(s, "NSDragPboard", 100u, 1001u, "com.eden.private",
                              (const uint8_t *)"secret", 6u,
                              PB_FLAVOR_SENDER_ONLY) == PB_OK,
          "put SenderOnly flavor");
    CHECK(pb_store_put_flavor(s, "NSDragPboard", 100u, 1001u, "com.eden.ondemand",
                              (const uint8_t *)"lazy", 4u,
                              PB_FLAVOR_REQUEST_ONLY) == PB_OK,
          "put RequestOnly flavor");
    CHECK(pb_store_put_flavor(s, "NSDragPboard", 100u, 1002u,
                              "public.utf8-plain-text",
                              (const uint8_t *)"item2", 5u, 0u) == PB_OK,
          "put item 2");

    uint32_t icount = 0u;
    uint64_t id0 = 0u, id1 = 0u;
    CHECK(pb_store_get_item_count(s, "NSDragPboard", &icount) == PB_OK && icount == 2u,
          "item count == 2");
    CHECK(pb_store_get_item_id(s, "NSDragPboard", 0u, &id0) == PB_OK && id0 == 1001u,
          "item[0] == 1001");
    CHECK(pb_store_get_item_id(s, "NSDragPboard", 1u, &id1) == PB_OK && id1 == 1002u,
          "item[1] == 1002");

    /* Copy flavors for owner (sees PNG + SenderOnly, NOT RequestOnly) */
    char **fl = NULL;
    uint32_t fcnt = 0u;
    CHECK(pb_store_copy_flavors(s, "NSDragPboard", 100u, 1001u, &fl, &fcnt) == PB_OK &&
              fcnt == 2u,
          "owner sees 2 enumerated flavors (got %u)", fcnt);
    pb_store_free_string_list(fl, fcnt);

    /* Copy flavors for non-owner (sees PNG only) */
    CHECK(pb_store_copy_flavors(s, "NSDragPboard", 200u, 1001u, &fl, &fcnt) == PB_OK &&
              fcnt == 1u && strcmp(fl[0], "public.png") == 0,
          "non-owner sees 1 enumerated flavor (public.png)");
    pb_store_free_string_list(fl, fcnt);

    /* Non-owner cannot fetch SenderOnly, CAN fetch RequestOnly directly */
    uint8_t *out = NULL;
    size_t olen = 0u;
    uint32_t oflags = 0u;
    CHECK(pb_store_get_flavor_data(s, "NSDragPboard", 200u, 1001u,
                                   "com.eden.private", &out, &olen, &oflags) ==
              PB_ERR_NOT_FOUND,
          "non-owner blocked from SenderOnly");
    CHECK(pb_store_get_flavor_data(s, "NSDragPboard", 100u, 1001u,
                                   "com.eden.private", &out, &olen, &oflags) == PB_OK &&
              olen == 6u && memcmp(out, "secret", 6u) == 0,
          "owner reads SenderOnly");
    free(out);

    CHECK(pb_store_get_flavor_data(s, "NSDragPboard", 200u, 1001u,
                                   "com.eden.ondemand", &out, &olen, &oflags) == PB_OK &&
              olen == 4u && memcmp(out, "lazy", 4u) == 0,
          "non-owner reads RequestOnly by explicit UTI");
    free(out);

    /* Binary-safe PNG roundtrip via canonical UTI */
    CHECK(pb_store_get_flavor_data(s, "NSDragPboard", 200u, 1001u,
                                   "public.png", &out, &olen, &oflags) == PB_OK &&
              olen == sizeof(bin_data) && memcmp(out, bin_data, sizeof(bin_data)) == 0,
          "binary-safe PNG roundtrip");
    free(out);

    pb_store_destroy(s);
}

/* =========================================================================
 * 3. Lazy Promise Provider (Materialization, Caching, Race & Dead Owner)
 * ========================================================================= */

typedef struct {
    atomic_int calls;
    bool clear_mid_promise;
    pb_store_t *store;
} promise_test_ctx_t;

static pb_status_t test_promise_resolver(const char *pb_name, uint64_t item_id,
                                         const char *uti, uint64_t owner_peer_id,
                                         uint8_t **out_data, size_t *out_len,
                                         void *ctx) {
    (void)item_id;
    (void)uti;
    (void)owner_peer_id;
    promise_test_ctx_t *p = (promise_test_ctx_t *)ctx;
    atomic_fetch_add(&p->calls, 1);

    if (p->clear_mid_promise) {
        /* Simulate another app clearing the pasteboard while promise runs! */
        uint64_t g = 0u;
        pb_store_clear(p->store, pb_name, 999u, &g);
    }

    const char *msg = "Materialized-On-Demand-Payload";
    size_t n = strlen(msg);
    uint8_t *buf = (uint8_t *)malloc(n);
    if (!buf) return PB_ERR_NO_MEM;
    memcpy(buf, msg, n);
    *out_data = buf;
    *out_len = n;
    return PB_OK;
}

static void test_lazy_promises(void) {
    promise_test_ctx_t pctx;
    memset(&pctx, 0, sizeof(pctx));
    atomic_init(&pctx.calls, 0);

    pb_store_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.promise_resolver = test_promise_resolver;
    cfg.promise_ctx = &pctx;

    pb_store_t *s = pb_store_create(&cfg);
    pctx.store = s;

    uint64_t gen = 0u;
    pb_store_clear(s, "NSGeneralPboard", 42u, &gen);
    CHECK(pb_store_put_flavor(s, "NSGeneralPboard", 42u, 1u,
                              "public.utf8-plain-text", NULL, 0u,
                              PB_FLAVOR_PROMISED) == PB_OK,
          "register promised flavor");
    CHECK(pb_store_total_bytes(s) == 0u, "promised flavor uses 0 bytes upfront");

    /* First read materializes promise */
    uint8_t *out = NULL;
    size_t olen = 0u;
    uint32_t oflags = 0u;
    CHECK(pb_store_get_flavor_data(s, "NSGeneralPboard", 77u, 1u,
                                   "public.utf8-plain-text", &out, &olen,
                                   &oflags) == PB_OK &&
              olen == 30u &&
              memcmp(out, "Materialized-On-Demand-Payload", 30u) == 0 &&
              (oflags & PB_FLAVOR_PROMISED) == 0u,
          "lazy promise materialized on first read");
    free(out);
    CHECK(atomic_load(&pctx.calls) == 1, "promise invoked exactly once");

    /* Second read uses cached bytes without re-invoking provider */
    CHECK(pb_store_get_flavor_data(s, "NSGeneralPboard", 88u, 1u,
                                   "public.utf8-plain-text", &out, &olen,
                                   &oflags) == PB_OK &&
              olen == 30u,
          "second read hits cache");
    free(out);
    CHECK(atomic_load(&pctx.calls) == 1, "promise NOT re-invoked on cached read");

    /* Stale-generation race: board cleared while promise callback is in-flight */
    pb_store_clear(s, "NSGeneralPboard", 42u, &gen);
    pb_store_put_flavor(s, "NSGeneralPboard", 42u, 1u, "public.utf8-plain-text",
                        NULL, 0u, PB_FLAVOR_PROMISED);
    pctx.clear_mid_promise = true;
    CHECK(pb_store_get_flavor_data(s, "NSGeneralPboard", 77u, 1u,
                                   "public.utf8-plain-text", &out, &olen,
                                   &oflags) == PB_ERR_STALE_GENERATION,
          "stale generation detected when board cleared mid-promise");
    pctx.clear_mid_promise = false;

    /* Dead-owner disconnect invalidates unfulfilled promises */
    pb_store_clear(s, "NSGeneralPboard", 42u, &gen);
    pb_store_put_flavor(s, "NSGeneralPboard", 42u, 1u, "public.utf8-plain-text",
                        NULL, 0u, PB_FLAVOR_PROMISED);
    pb_store_peer_disconnected(s, 42u);
    CHECK(pb_store_get_flavor_data(s, "NSGeneralPboard", 77u, 1u,
                                   "public.utf8-plain-text", &out, &olen,
                                   &oflags) == PB_ERR_PROMISE_FAILED,
          "disconnected owner fails unfulfilled promise cleanly");

    pb_store_destroy(s);
}

/* =========================================================================
 * 4. Differential UTF-8 <-> UTF-16 & Legacy UTI Translation vs Apple CFString
 * ========================================================================= */

static void test_unicode_translation_vs_apple_cf(void) {
    /* Includes ASCII, Latin, Devanagari, CJK, and 4-byte emoji surrogate pairs */
    const char *sample = "EdenOS \xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87 "
                         "\xF0\x9F\x8C\xB1\xF0\x9F\x9A\x80 \xE4\xB8\x96\xE7\x95\x8C";
    size_t sample_len = strlen(sample);

    /* Compute Apple CoreFoundation reference UTF-16LE bytes */
    CFStringRef cfstr = CFStringCreateWithBytes(
        kCFAllocatorDefault, (const UInt8 *)sample, (CFIndex)sample_len,
        kCFStringEncodingUTF8, false);
    CHECK(cfstr != NULL, "CFStringCreateWithBytes");
    CFIndex cf_u16_len = 0;
    CFStringGetBytes(cfstr, CFRangeMake(0, CFStringGetLength(cfstr)),
                     kCFStringEncodingUTF16LE, 0, false, NULL, 0, &cf_u16_len);
    uint8_t *cf_u16 = (uint8_t *)malloc((size_t)cf_u16_len);
    CFStringGetBytes(cfstr, CFRangeMake(0, CFStringGetLength(cfstr)),
                     kCFStringEncodingUTF16LE, 0, false, cf_u16, cf_u16_len,
                     &cf_u16_len);

    pb_store_t *s = pb_store_create(NULL);
    uint64_t gen = 0u;
    pb_store_clear(s, "NSGeneralPboard", 1u, &gen);
    pb_store_put_flavor(s, "NSGeneralPboard", 1u, 1u, "NSStringPboardType",
                        (const uint8_t *)sample, sample_len, 0u);

    /* Request UTF-16LE via on-the-fly translation and compare byte-for-byte with Apple CFString */
    uint8_t *u16 = NULL;
    size_t u16_len = 0u;
    uint32_t fl = 0u;
    CHECK(pb_store_get_flavor_data(s, "NSGeneralPboard", 2u, 1u,
                                   "public.utf16-plain-text", &u16, &u16_len,
                                   &fl) == PB_OK &&
              (fl & PB_FLAVOR_SYSTEM_TRANSLATED) != 0u &&
              u16_len == (size_t)cf_u16_len &&
              memcmp(u16, cf_u16, u16_len) == 0,
          "UTF-8 -> UTF-16LE matches Apple CoreFoundation byte-for-byte");

    /* Request UTF-16 external (with LE BOM 0xFF 0xFE) */
    uint8_t *u16ext = NULL;
    size_t u16ext_len = 0u;
    CHECK(pb_store_get_flavor_data(s, "NSGeneralPboard", 2u, 1u,
                                   "public.utf16-external-plain-text",
                                   &u16ext, &u16ext_len, &fl) == PB_OK &&
              u16ext_len == (size_t)cf_u16_len + 2u &&
              u16ext[0] == 0xffu && u16ext[1] == 0xfeu &&
              memcmp(u16ext + 2u, cf_u16, (size_t)cf_u16_len) == 0,
          "UTF-8 -> UTF-16 external (BOM) matches Apple CoreFoundation");

    /* Reverse direction: put UTF-16BE with BOM (0xFE 0xFF), read back as public.utf8-plain-text */
    CFIndex cf_be_len = 0;
    CFStringGetBytes(cfstr, CFRangeMake(0, CFStringGetLength(cfstr)),
                     kCFStringEncodingUTF16BE, 0, false, NULL, 0, &cf_be_len);
    uint8_t *cf_be = (uint8_t *)malloc((size_t)cf_be_len + 2u);
    CHECK(cf_be != NULL, "malloc cf_be");
    if (!cf_be) {
        free(u16);
        free(u16ext);
        free(cf_u16);
        CFRelease(cfstr);
        pb_store_destroy(s);
        return;
    }
    cf_be[0] = 0xfeu;
    cf_be[1] = 0xffu;
    CFStringGetBytes(cfstr, CFRangeMake(0, CFStringGetLength(cfstr)),
                     kCFStringEncodingUTF16BE, 0, false, cf_be + 2u, cf_be_len,
                     &cf_be_len);

    pb_store_clear(s, "NSFindPboard", 1u, &gen);
    pb_store_put_flavor(s, "NSFindPboard", 1u, 1u,
                        "public.utf16-external-plain-text", cf_be,
                        (size_t)cf_be_len + 2u, 0u);
    uint8_t *rt_utf8 = NULL;
    size_t rt_len = 0u;
    CHECK(pb_store_get_flavor_data(s, "NSFindPboard", 2u, 1u,
                                   "public.utf8-plain-text", &rt_utf8, &rt_len,
                                   &fl) == PB_OK &&
              (fl & PB_FLAVOR_SYSTEM_TRANSLATED) != 0u &&
              rt_len == sample_len && memcmp(rt_utf8, sample, sample_len) == 0,
          "UTF-16BE+BOM -> UTF-8 matches original byte-for-byte");

    free(u16);
    free(u16ext);
    free(rt_utf8);
    free(cf_u16);
    free(cf_be);
    CFRelease(cfstr);
    pb_store_destroy(s);
}

/* =========================================================================
 * 5. Quota Enforcement & Invalid UTF-8 Hardening
 * ========================================================================= */

static void test_quotas_and_hardening(void) {
    pb_store_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.max_flavor_bytes = 64u;
    cfg.max_total_bytes = 128u;
    pb_store_t *s = pb_store_create(&cfg);

    uint64_t gen = 0u;
    pb_store_clear(s, "NSGeneralPboard", 1u, &gen);
    uint8_t big[100];
    memset(big, 'A', sizeof(big));
    CHECK(pb_store_put_flavor(s, "NSGeneralPboard", 1u, 1u, "public.data", big,
                              sizeof(big), 0u) == PB_ERR_QUOTA_EXCEEDED,
          "oversized flavor rejected by quota");

    /* Invalid UTF-8 byte sequence replaced with U+FFFD without crashing */
    const uint8_t bad_utf8[] = {'O', 'K', 0xffu, 0xfeu, '!'};
    uint8_t *out = NULL;
    size_t olen = 0u;
    CHECK(pb_transcode_unicode_text("public.utf8-plain-text", bad_utf8,
                                    sizeof(bad_utf8), "public.utf16-plain-text",
                                    &out, &olen) &&
              olen == 10u && out[4] == 0xfdu && out[5] == 0xffu,
          "invalid UTF-8 replaced cleanly with U+FFFD");
    free(out);
    pb_store_destroy(s);
}

/* =========================================================================
 * 6. 8-Thread 400-Operation Concurrency Stress Test
 * ========================================================================= */

typedef struct {
    pb_store_t *store;
    uint64_t peer_id;
} stress_arg_t;

static void *stress_worker(void *arg) {
    stress_arg_t *a = (stress_arg_t *)arg;
    for (int i = 0; i < 50; i++) {
        uint64_t gen = 0u;
        pb_store_clear(a->store, "NSGeneralPboard", a->peer_id, &gen);
        char msg[64];
        int n = snprintf(msg, sizeof(msg), "peer-%llu-iter-%d",
                         (unsigned long long)a->peer_id, i);
        (void)pb_store_put_flavor(a->store, "NSGeneralPboard", a->peer_id, 1u,
                                  "public.utf8-plain-text",
                                  (const uint8_t *)msg, (size_t)n, 0u);
        uint8_t *out = NULL;
        size_t olen = 0u;
        uint32_t fl = 0u;
        if (pb_store_get_flavor_data(a->store, "NSGeneralPboard", a->peer_id,
                                     1u, "public.utf16-plain-text", &out, &olen,
                                     &fl) == PB_OK) {
            free(out);
        }
    }
    return NULL;
}

static void test_concurrency_stress(void) {
    pb_store_t *s = pb_store_create(NULL);
    pthread_t th[8];
    stress_arg_t args[8];
    for (int i = 0; i < 8; i++) {
        args[i].store = s;
        args[i].peer_id = (uint64_t)(i + 1);
        pthread_create(&th[i], NULL, stress_worker, &args[i]);
    }
    for (int i = 0; i < 8; i++) {
        pthread_join(th[i], NULL);
    }
    uint64_t gen = 0u;
    uint32_t fl = 0u;
    CHECK(pb_store_sync(s, "NSGeneralPboard", 1u, 0u, &gen, &fl) == PB_OK &&
              gen >= 401u,
          "8-thread 400-clear stress test changeCount=%llu",
          (unsigned long long)gen);
    pb_store_destroy(s);
}

/* =========================================================================
 * 7. Legacy <-> macOS Constant <-> Modern UTI Pasteboard Alias Round-Trips
 * ========================================================================= */

static void test_legacy_and_macos_aliases(void) {
    pb_store_t *s = pb_store_create(NULL);
    CHECK(s != NULL, "pb_store_create for alias test");

    /* Board name aliasing: old literal <-> new macOS constant <-> canonical */
    struct {
        const char *old_name;
        const char *macos_name;
        const char *canonical;
    } boards[] = {
        {"NSGeneralPboard", "Apple CFPasteboard general", "com.apple.pasteboard.clipboard"},
        {"NSFindPboard", "Apple CFPasteboard find", "com.apple.pasteboard.find"},
        {"NSDragPboard", "Apple CFPasteboard drag", "com.apple.pasteboard.drag"},
        {"NSFontPboard", "Apple CFPasteboard font", "com.apple.pasteboard.font"},
        {"NSRulerPboard", "Apple CFPasteboard ruler", "com.apple.pasteboard.ruler"},
    };
    for (size_t i = 0; i < sizeof(boards) / sizeof(boards[0]); i++) {
        uint64_t gen = 0u;
        uint8_t *out = NULL;
        size_t olen = 0u;
        uint32_t fl = 0u;
        const char *payload1 = "old-to-new-board";
        const char *payload2 = "new-to-old-board";

        /* Write via old board name, read via new macOS board name and canonical */
        CHECK(pb_store_clear(s, boards[i].old_name, 10u, &gen) == PB_OK,
              "clear %s", boards[i].old_name);
        CHECK(pb_store_put_flavor(s, boards[i].old_name, 10u, 1u,
                                  "public.utf8-plain-text",
                                  (const uint8_t *)payload1, strlen(payload1), 0u) == PB_OK,
              "put on %s", boards[i].old_name);
        CHECK(pb_store_get_flavor_data(s, boards[i].macos_name, 20u, 1u,
                                       "public.utf8-plain-text", &out, &olen, &fl) == PB_OK &&
                  olen == strlen(payload1) && memcmp(out, payload1, olen) == 0,
              "board old->new %s -> %s", boards[i].old_name, boards[i].macos_name);
        free(out);
        out = NULL;

        /* Write via new macOS board name, read via old board name and canonical */
        CHECK(pb_store_clear(s, boards[i].macos_name, 20u, &gen) == PB_OK,
              "clear %s", boards[i].macos_name);
        CHECK(pb_store_put_flavor(s, boards[i].macos_name, 20u, 1u,
                                  "public.utf8-plain-text",
                                  (const uint8_t *)payload2, strlen(payload2), 0u) == PB_OK,
              "put on %s", boards[i].macos_name);
        CHECK(pb_store_get_flavor_data(s, boards[i].old_name, 10u, 1u,
                                       "public.utf8-plain-text", &out, &olen, &fl) == PB_OK &&
                  olen == strlen(payload2) && memcmp(out, payload2, olen) == 0,
              "board new->old %s -> %s", boards[i].macos_name, boards[i].old_name);
        free(out);
        out = NULL;
        CHECK(pb_store_get_flavor_data(s, boards[i].canonical, 10u, 1u,
                                       "public.utf8-plain-text", &out, &olen, &fl) == PB_OK &&
                  olen == strlen(payload2) && memcmp(out, payload2, olen) == 0,
              "board new->canonical %s -> %s", boards[i].macos_name, boards[i].canonical);
        free(out);
    }

    /* Pasteboard type aliasing: old literal <-> new macOS constant <-> modern UTI */
    struct {
        const char *old_type;
        const char *macos_type;
        const char *modern_uti;
    } types[] = {
        {"NSRTFPboardType", "NeXT Rich Text Format v1.0 pasteboard type", "public.rtf"},
        {"NSRTFDPboardType", "NeXT RTFD pasteboard type", "com.apple.flat-rtfd"},
        {"NSTIFFPboardType", "NeXT TIFF v4.0 pasteboard type", "public.tiff"},
        {"NSPDFPboardType", "Apple PDF pasteboard type", "com.adobe.pdf"},
        {"NSPICTPboardType", "Apple PICT pasteboard type", "com.apple.pict"},
        {"NSPostScriptPboardType", "NeXT Encapsulated PostScript v1.2 pasteboard type", "com.adobe.encapsulated-postscript"},
        {"NSURLPboardType", "Apple URL pasteboard type", "public.url"},
        {"NSColorPboardType", "NSColor pasteboard type", "com.apple.cocoa.pasteboard.color"},
        {"NSFontPboardType", "NeXT font pasteboard type", "com.apple.cocoa.pasteboard.character-formatting"},
        {"NSRulerPboardType", "NeXT ruler pasteboard type", "com.apple.cocoa.pasteboard.paragraph-formatting"},
        {"NSTabularTextPboardType", "NeXT tabular text pasteboard type", "public.utf8-tab-separated-values-text"},
        {"NSFileContentsPboardType", "NXFileContentsPboardType", "com.apple.cocoa.pasteboard.file-contents"},
    };
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        uint64_t gen = 0u;
        uint8_t *out = NULL;
        size_t olen = 0u;
        uint32_t fl = 0u;
        const char *p_old = "payload-from-old-type";
        const char *p_new = "payload-from-macos-type";
        const char *p_uti = "payload-from-modern-uti";

        /* 1) Old -> new macOS constant & modern UTI */
        CHECK(pb_store_clear(s, "Apple CFPasteboard general", 1u, &gen) == PB_OK, "clear");
        CHECK(pb_store_put_flavor(s, "Apple CFPasteboard general", 1u, 1u,
                                  types[i].old_type,
                                  (const uint8_t *)p_old, strlen(p_old), 0u) == PB_OK,
              "put old %s", types[i].old_type);
        CHECK(pb_store_get_flavor_data(s, "Apple CFPasteboard general", 2u, 1u,
                                       types[i].macos_type, &out, &olen, &fl) == PB_OK &&
                  olen == strlen(p_old) && memcmp(out, p_old, olen) == 0,
              "old->macos %s -> %s", types[i].old_type, types[i].macos_type);
        free(out);
        out = NULL;
        CHECK(pb_store_get_flavor_data(s, "Apple CFPasteboard general", 2u, 1u,
                                       types[i].modern_uti, &out, &olen, &fl) == PB_OK &&
                  olen == strlen(p_old) && memcmp(out, p_old, olen) == 0,
              "old->uti %s -> %s", types[i].old_type, types[i].modern_uti);
        free(out);
        out = NULL;

        /* 2) New macOS constant -> old & modern UTI */
        CHECK(pb_store_clear(s, "Apple CFPasteboard general", 1u, &gen) == PB_OK, "clear");
        CHECK(pb_store_put_flavor(s, "Apple CFPasteboard general", 1u, 1u,
                                  types[i].macos_type,
                                  (const uint8_t *)p_new, strlen(p_new), 0u) == PB_OK,
              "put macos %s", types[i].macos_type);
        CHECK(pb_store_get_flavor_data(s, "Apple CFPasteboard general", 2u, 1u,
                                       types[i].old_type, &out, &olen, &fl) == PB_OK &&
                  olen == strlen(p_new) && memcmp(out, p_new, olen) == 0,
              "macos->old %s -> %s", types[i].macos_type, types[i].old_type);
        free(out);
        out = NULL;
        CHECK(pb_store_get_flavor_data(s, "Apple CFPasteboard general", 2u, 1u,
                                       types[i].modern_uti, &out, &olen, &fl) == PB_OK &&
                  olen == strlen(p_new) && memcmp(out, p_new, olen) == 0,
              "macos->uti %s -> %s", types[i].macos_type, types[i].modern_uti);
        free(out);
        out = NULL;

        /* 3) Modern UTI -> old & new macOS constant */
        CHECK(pb_store_clear(s, "Apple CFPasteboard general", 1u, &gen) == PB_OK, "clear");
        CHECK(pb_store_put_flavor(s, "Apple CFPasteboard general", 1u, 1u,
                                  types[i].modern_uti,
                                  (const uint8_t *)p_uti, strlen(p_uti), 0u) == PB_OK,
              "put uti %s", types[i].modern_uti);
        CHECK(pb_store_get_flavor_data(s, "Apple CFPasteboard general", 2u, 1u,
                                       types[i].old_type, &out, &olen, &fl) == PB_OK &&
                  olen == strlen(p_uti) && memcmp(out, p_uti, olen) == 0,
              "uti->old %s -> %s", types[i].modern_uti, types[i].old_type);
        free(out);
        out = NULL;
        CHECK(pb_store_get_flavor_data(s, "Apple CFPasteboard general", 2u, 1u,
                                       types[i].macos_type, &out, &olen, &fl) == PB_OK &&
                  olen == strlen(p_uti) && memcmp(out, p_uti, olen) == 0,
              "uti->macos %s -> %s", types[i].modern_uti, types[i].macos_type);
        free(out);
    }

    pb_store_destroy(s);
}

int main(void) {
    printf("=== EdenOS Clean-Room pboard Host-Differential Test Suite ===\n");
    test_names_and_sync();
    test_items_and_flags();
    test_lazy_promises();
    test_unicode_translation_vs_apple_cf();
    test_quotas_and_hardening();
    test_concurrency_stress();
    test_legacy_and_macos_aliases();

    printf("RESULT: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
