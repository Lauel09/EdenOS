/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host-differential test suite for EdenOS LaunchServices daemon.
 */

#include "lsdb.h"
#include "uti.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, fmt, ...)                                              \
    do {                                                                   \
        if (cond) {                                                        \
            g_pass++;                                                      \
        } else {                                                           \
            g_fail++;                                                      \
            fprintf(stderr, "FAIL [%s:%d]: " fmt "\n", __FILE__, __LINE__, \
                    ##__VA_ARGS__);                                        \
        }                                                                  \
    } while (0)

static CFStringRef cfstr(const char *s) {
    return CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
}

static bool cf_to_cstr(CFStringRef s, char *buf, size_t cap) {
    if (!s) return false;
    return CFStringGetCString(s, buf, (CFIndex)cap, kCFStringEncodingUTF8);
}

static void test_uti_host_differential(void) {
    ls_uti_registry_t *reg = ls_uti_registry_create();
    CHECK(reg != NULL && ls_uti_registry_seed_builtins(reg) == 0,
          "UTI registry seeded (%zu builtins)", ls_uti_count(reg));

    /* 1A. Byte-for-byte dynamic UTI parity vs live Apple CoreServices */
    static const char *const kDynExts[] = {
        "edenproj", "png", "c", "h", "swift", "json", "plist", "icns"
    };
    for (size_t i = 0; i < sizeof(kDynExts) / sizeof(kDynExts[0]); i++) {
        CFStringRef tag = cfstr(kDynExts[i]);
        CFStringRef apple_dyn = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassFilenameExtension, tag, NULL);
        char apple_buf[256] = {0};
        char eden_buf[256] = {0};
        bool got_apple = cf_to_cstr(apple_dyn, apple_buf, sizeof(apple_buf));
        int rc = ls_uti_encode_dynamic(LS_TAG_CLASS_FILENAME_EXTENSION,
                                       kDynExts[i], NULL, eden_buf, sizeof(eden_buf));
        if (got_apple && ls_uti_is_dynamic(apple_buf)) {
            CHECK(rc == 0 && strcmp(eden_buf, apple_buf) == 0,
                  "dyn ext '%s' byte-exact vs Apple: eden='%s' apple='%s'",
                  kDynExts[i], eden_buf, apple_buf);
        } else {
            CHECK(rc == 0 && ls_uti_is_dynamic(eden_buf), "dyn ext '%s' encoded", kDynExts[i]);
        }
        /* Also verify Apple's UTTypeCopyPreferredTagWithClass decodes our dynamic UTI */
        CFStringRef eden_cf = cfstr(eden_buf);
        CFStringRef apple_dec = UTTypeCopyPreferredTagWithClass(eden_cf, kUTTagClassFilenameExtension);
        char dec_buf[128] = {0};
        CHECK(cf_to_cstr(apple_dec, dec_buf, sizeof(dec_buf)) && strcmp(dec_buf, kDynExts[i]) == 0,
              "Apple decodes Eden dyn UTI '%s' -> '%s'", eden_buf, dec_buf);
        if (apple_dec) CFRelease(apple_dec);
        CFRelease(eden_cf);
        if (apple_dyn) CFRelease(apple_dyn);
        CFRelease(tag);
    }

    static const char *const kDynMimes[] = {
        "image/png", "application/json", "application/pdf", "video/mp4", "text/plain"
    };
    for (size_t i = 0; i < sizeof(kDynMimes) / sizeof(kDynMimes[0]); i++) {
        CFStringRef tag = cfstr(kDynMimes[i]);
        CFStringRef apple_dyn = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassMIMEType, tag, NULL);
        char apple_buf[256] = {0};
        char eden_buf[256] = {0};
        bool got_apple = cf_to_cstr(apple_dyn, apple_buf, sizeof(apple_buf));
        int rc = ls_uti_encode_dynamic(LS_TAG_CLASS_MIME_TYPE,
                                       kDynMimes[i], NULL, eden_buf, sizeof(eden_buf));
        if (got_apple && ls_uti_is_dynamic(apple_buf)) {
            CHECK(rc == 0 && strcmp(eden_buf, apple_buf) == 0,
                  "dyn mime '%s' byte-exact vs Apple: eden='%s' apple='%s'",
                  kDynMimes[i], eden_buf, apple_buf);
        } else {
            CHECK(rc == 0 && ls_uti_is_dynamic(eden_buf), "dyn mime '%s' encoded", kDynMimes[i]);
        }
        CFStringRef eden_cf = cfstr(eden_buf);
        CFStringRef apple_dec = UTTypeCopyPreferredTagWithClass(eden_cf, kUTTagClassMIMEType);
        char dec_buf[128] = {0};
        CHECK(cf_to_cstr(apple_dec, dec_buf, sizeof(dec_buf)) && strcmp(dec_buf, kDynMimes[i]) == 0,
              "Apple decodes Eden dyn MIME UTI '%s' -> '%s'", eden_buf, dec_buf);
        if (apple_dec) CFRelease(apple_dec);
        CFRelease(eden_cf);
        if (apple_dyn) CFRelease(apple_dyn);
        CFRelease(tag);
    }

    /* 1B. Built-in UTI DAG conformance matrix */
    static const struct {
        const char *uti;
        const char *ancestor;
        bool expected;
    } kConfPairs[] = {
        {"public.png", "public.image", true},
        {"public.png", "public.data", true},
        {"public.png", "public.content", true},
        {"public.png", "public.item", true},
        {"public.png", "public.text", false},
        {"public.c-source", "public.source-code", true},
        {"public.c-source", "public.plain-text", true},
        {"public.c-source", "public.text", true},
        {"public.c-source", "public.data", true},
        {"public.c-source", "public.image", false},
        {"public.svg-image", "public.image", true},
        {"public.svg-image", "public.xml", true},
        {"public.svg-image", "public.text", true},
        {"public.swift-source", "public.source-code", true},
        {"public.shell-script", "public.script", true},
        {"public.shell-script", "public.source-code", true},
        {"com.apple.application-bundle", "com.apple.bundle", true},
        {"com.apple.application-bundle", "com.apple.package", true},
        {"com.apple.application-bundle", "public.directory", true},
        {"com.adobe.pdf", "public.composite-content", true},
        {"com.adobe.pdf", "public.data", true},
        {"public.zip-archive", "public.archive", true},
        {"public.mpeg-4", "public.movie", true},
        {"public.mpeg-4", "public.audiovisual-content", true},
        {"public.mp3", "public.audio", true},
        {"PUBLIC.PNG", "public.image", true},
    };
    for (size_t i = 0; i < sizeof(kConfPairs) / sizeof(kConfPairs[0]); i++) {
        bool eden_ok = ls_uti_conforms_to(reg, kConfPairs[i].uti, kConfPairs[i].ancestor);
        CHECK(eden_ok == kConfPairs[i].expected,
              "conforms(%s -> %s): got=%d expected=%d",
              kConfPairs[i].uti, kConfPairs[i].ancestor, (int)eden_ok, (int)kConfPairs[i].expected);
    }

    /* 1C. Built-in extension & MIME tag resolution */
    static const struct {
        const char *ext;
        const char *expected_uti;
    } kExtCases[] = {
        {"png", "public.png"}, {"jpg", "public.jpeg"}, {"jpeg", "public.jpeg"},
        {"gif", "com.compuserve.gif"}, {"webp", "org.webmproject.webp"},
        {"svg", "public.svg-image"}, {"pdf", "com.adobe.pdf"}, {"json", "public.json"},
        {"html", "public.html"}, {"xml", "public.xml"}, {"txt", "public.plain-text"},
        {"c", "public.c-source"}, {"h", "public.c-header"}, {"swift", "public.swift-source"},
        {"py", "public.python-script"}, {"sh", "public.shell-script"},
        {"mp4", "public.mpeg-4"}, {"mov", "com.apple.quicktime-movie"},
        {"mp3", "public.mp3"}, {"zip", "public.zip-archive"},
        {"plist", "com.apple.property-list"}, {"app", "com.apple.application-bundle"},
    };
    for (size_t i = 0; i < sizeof(kExtCases) / sizeof(kExtCases[0]); i++) {
        char eden_buf[256] = {0};
        int rc = ls_uti_preferred_for_tag(reg, LS_TAG_CLASS_FILENAME_EXTENSION,
                                          kExtCases[i].ext, NULL, eden_buf, sizeof(eden_buf));
        CHECK(rc == 0 && ls_uti_equal(eden_buf, kExtCases[i].expected_uti),
              "ext '%s': got='%s' expected='%s'", kExtCases[i].ext, eden_buf, kExtCases[i].expected_uti);
    }

    static const struct {
        const char *mime;
        const char *expected_uti;
    } kMimeCases[] = {
        {"image/png", "public.png"}, {"image/jpeg", "public.jpeg"},
        {"application/pdf", "com.adobe.pdf"}, {"application/json", "public.json"},
        {"text/html", "public.html"}, {"text/plain", "public.plain-text"},
        {"video/mp4", "public.mpeg-4"}, {"audio/mpeg", "public.mp3"},
        {"application/zip", "public.zip-archive"}, {"image/svg+xml", "public.svg-image"},
    };
    for (size_t i = 0; i < sizeof(kMimeCases) / sizeof(kMimeCases[0]); i++) {
        char eden_buf[256] = {0};
        int rc = ls_uti_preferred_for_tag(reg, LS_TAG_CLASS_MIME_TYPE,
                                          kMimeCases[i].mime, NULL, eden_buf, sizeof(eden_buf));
        CHECK(rc == 0 && ls_uti_equal(eden_buf, kMimeCases[i].expected_uti),
              "mime '%s': got='%s' expected='%s'", kMimeCases[i].mime, eden_buf, kMimeCases[i].expected_uti);
    }

    char ebuf[128] = {0};
    CHECK(ls_uti_preferred_tag(reg, "public.png", LS_TAG_CLASS_FILENAME_EXTENSION, ebuf, sizeof(ebuf)) == 0 &&
              strcmp(ebuf, "png") == 0, "preferred ext public.png -> png");
    CHECK(ls_uti_preferred_tag(reg, "public.png", LS_TAG_CLASS_MIME_TYPE, ebuf, sizeof(ebuf)) == 0 &&
              strcmp(ebuf, "image/png") == 0, "preferred mime public.png -> image/png");

    char dyn[LS_UTI_MAX_LEN];
    CHECK(ls_uti_preferred_for_tag(reg, LS_TAG_CLASS_FILENAME_EXTENSION,
                                   ".edenproj", "public.text", dyn, sizeof(dyn)) == 0,
          "synthesize dynamic UTI for .edenproj");
    CHECK(ls_uti_is_dynamic(dyn) && !ls_uti_is_declared(reg, dyn),
          "dynamic UTI predicates: %s", dyn);
    CHECK(ls_uti_conforms_to(reg, dyn, "public.text") &&
              ls_uti_conforms_to(reg, dyn, "public.data") &&
              !ls_uti_conforms_to(reg, dyn, "public.image"),
          "dynamic UTI inherits conforming parent DAG");

    char dec_tag[LS_UTI_MAX_LEN] = {0};
    CHECK(ls_uti_preferred_tag(reg, dyn, LS_TAG_CLASS_FILENAME_EXTENSION,
                               dec_tag, sizeof(dec_tag)) == 0 &&
              strcmp(dec_tag, "edenproj") == 0,
          "dynamic UTI round-trip tag decode: '%s'", dec_tag);

    const char *p_b[] = {"org.eden.cycle-b"};
    const char *p_a[] = {"org.eden.cycle-a"};
    ls_uti_spec_t ca = {.identifier = "org.eden.cycle-a", .conforms_to = p_b, .conforms_to_count = 1};
    ls_uti_spec_t cb = {.identifier = "org.eden.cycle-b", .conforms_to = p_a, .conforms_to_count = 1};
    CHECK(ls_uti_register(reg, &ca) == 0 && ls_uti_register(reg, &cb) == 0,
          "register cyclic UTI pair");
    CHECK(ls_uti_conforms_to(reg, "org.eden.cycle-a", "org.eden.cycle-b") &&
              !ls_uti_conforms_to(reg, "org.eden.cycle-a", "public.image"),
          "cyclic UTI traversal terminates cleanly");

    ls_uti_registry_destroy(reg);
}

static void test_lsdb_ranking_and_snapshots(void) {
    ls_db_t *db = ls_db_create();
    CHECK(db != NULL, "ls_db_create succeeded");

    CHECK(ls_version_compare("15.10.2", "15.2.9") > 0, "15.10.2 > 15.2.9");
    CHECK(ls_version_compare("2.0", "2.0.0") == 0, "2.0 == 2.0.0");
    CHECK(ls_version_compare("1.9.9", "2.0") < 0, "1.9.9 < 2.0");

    const char *img_utis[] = {"public.image"};
    const char *png_utis[] = {"public.png"};
    ls_doc_type_spec_t preview_docs[] = {
        {.utis = img_utis, .uti_count = 1, .role = LS_ROLE_VIEWER, .rank = LS_RANK_DEFAULT},
    };
    ls_bundle_spec_t preview = {
        .bundle_id = "com.apple.Preview",
        .path = "/System/Applications/Preview.app",
        .executable = "Preview",
        .version = "11.0",
        .doc_types = preview_docs,
        .doc_type_count = 1,
    };
    CHECK(ls_db_register_bundle(db, &preview) == 0, "register Preview.app");

    ls_doc_type_spec_t editor_docs[] = {
        {.utis = png_utis, .uti_count = 1, .role = LS_ROLE_EDITOR, .rank = LS_RANK_DEFAULT},
    };
    ls_bundle_spec_t editor = {
        .bundle_id = "org.eden.PixelEditor",
        .path = "/Applications/PixelEditor.app",
        .executable = "PixelEditor",
        .version = "2.1.0",
        .doc_types = editor_docs,
        .doc_type_count = 1,
    };
    CHECK(ls_db_register_bundle(db, &editor) == 0, "register PixelEditor.app");

    ls_doc_type_spec_t none_docs[] = {
        {.utis = png_utis, .uti_count = 1, .role = LS_ROLE_EDITOR, .rank = LS_RANK_NONE},
    };
    ls_bundle_spec_t none_app = {
        .bundle_id = "org.eden.NoneApp",
        .path = "/Applications/NoneApp.app",
        .executable = "NoneApp",
        .version = "99.0",
        .doc_types = none_docs,
        .doc_type_count = 1,
    };
    CHECK(ls_db_register_bundle(db, &none_app) == 0, "register NoneApp.app");

    char bid[LS_MAX_BUNDLE_ID] = {0};
    CHECK(ls_db_copy_default_handler_for_uti(db, "public.png", LS_ROLE_ALL, bid, sizeof(bid)) == 0 &&
              strcmp(bid, "org.eden.PixelEditor") == 0,
          "exact UTI match (PixelEditor) beats ancestor (Preview): got '%s'", bid);

    CHECK(ls_db_copy_default_handler_for_uti(db, "public.png", LS_ROLE_VIEWER, bid, sizeof(bid)) == 0 &&
              strcmp(bid, "com.apple.Preview") == 0,
          "role=Viewer selects Preview: got '%s'", bid);

    CHECK(ls_db_copy_default_handler_for_filename(db, "shot.jpeg",
                                                  LS_ROLE_ALL, bid, sizeof(bid)) == 0 &&
              strcmp(bid, "com.apple.Preview") == 0,
          "filename shot.jpeg resolves via public.image -> Preview: got '%s'", bid);

    ls_doc_type_spec_t owner_docs[] = {
        {.utis = png_utis, .uti_count = 1, .role = LS_ROLE_EDITOR, .rank = LS_RANK_OWNER},
    };
    ls_bundle_spec_t owner_app = {
        .bundle_id = "org.eden.PngStudio",
        .path = "/Applications/PngStudio.app",
        .executable = "PngStudio",
        .version = "1.0.0",
        .doc_types = owner_docs,
        .doc_type_count = 1,
    };
    CHECK(ls_db_register_bundle(db, &owner_app) == 0, "register PngStudio (Owner)");
    CHECK(ls_db_copy_default_handler_for_uti(db, "public.png", LS_ROLE_ALL, bid, sizeof(bid)) == 0 &&
              strcmp(bid, "org.eden.PngStudio") == 0,
          "LS_RANK_OWNER beats LS_RANK_DEFAULT: got '%s'", bid);

    CHECK(ls_db_set_user_uti_handler(db, "public.png", LS_ROLE_ALL, "com.apple.Preview") == 0,
          "set user UTI override -> Preview");
    CHECK(ls_db_copy_default_handler_for_uti(db, "public.png", LS_ROLE_ALL, bid, sizeof(bid)) == 0 &&
              strcmp(bid, "com.apple.Preview") == 0,
          "user override beats Owner rank: got '%s'", bid);

    const char *web_schemes[] = {"eden", "edens"};
    ls_url_type_spec_t browser_urls[] = {
        {.schemes = web_schemes, .scheme_count = 2, .rank = LS_RANK_DEFAULT},
    };
    ls_bundle_spec_t safari = {
        .bundle_id = "com.apple.Safari",
        .path = "/System/Applications/Safari.app",
        .executable = "Safari",
        .version = "18.0",
        .url_types = browser_urls,
        .url_type_count = 1,
    };
    ls_bundle_spec_t meridian = {
        .bundle_id = "org.eden.Meridian",
        .path = "/Applications/Meridian.app",
        .executable = "Meridian",
        .version = "1.2.0",
        .url_types = browser_urls,
        .url_type_count = 1,
    };
    CHECK(ls_db_register_bundle(db, &safari) == 0 && ls_db_register_bundle(db, &meridian) == 0,
          "register Safari & Meridian URL handlers");
    CHECK(ls_db_copy_default_handler_for_url(db, "edens://local/docs", bid, sizeof(bid)) == 0 &&
              strcmp(bid, "com.apple.Safari") == 0,
          "higher version Safari wins equal-rank edens: got '%s'", bid);

    CHECK(ls_db_set_user_url_handler(db, "edens", "org.eden.Meridian") == 0,
          "set user URL override for edens -> Meridian");
    CHECK(ls_db_copy_default_handler_for_url(db, "EDENS://local/docs", bid, sizeof(bid)) == 0 &&
              strcmp(bid, "org.eden.Meridian") == 0,
          "case-insensitive URL scheme override selects Meridian: got '%s'", bid);

    char snap_path[256];
    snprintf(snap_path, sizeof(snap_path), "/tmp/eden-lsdb-test-%ld.lsdb", (long)getpid());
    CHECK(ls_db_save_snapshot(db, snap_path) == 0, "save atomic LSDB snapshot");

    ls_db_t *db2 = ls_db_create();
    CHECK(ls_db_load_snapshot(db2, snap_path) == 0, "load LSDB snapshot into fresh DB");
    CHECK(ls_db_bundle_count(db2) == ls_db_bundle_count(db) &&
              ls_db_generation(db2) == ls_db_generation(db),
          "snapshot preserved bundle count (%zu) and generation (%llu)",
          ls_db_bundle_count(db2), (unsigned long long)ls_db_generation(db2));
    CHECK(ls_db_copy_default_handler_for_uti(db2, "public.png", LS_ROLE_ALL, bid, sizeof(bid)) == 0 &&
              strcmp(bid, "com.apple.Preview") == 0,
          "reloaded snapshot preserved user UTI override");
    CHECK(ls_db_copy_default_handler_for_url(db2, "edens://local/docs", bid, sizeof(bid)) == 0 &&
              strcmp(bid, "org.eden.Meridian") == 0,
          "reloaded snapshot preserved user URL override");

    FILE *fp = fopen(snap_path, "r+b");
    if (fp) {
        fseek(fp, 24, SEEK_SET);
        int c = fgetc(fp);
        fseek(fp, 24, SEEK_SET);
        fputc(c ^ 0xFF, fp);
        fclose(fp);
    }
    CHECK(ls_db_load_snapshot(db2, snap_path) != 0, "corrupted LSDB snapshot rejected by CRC32");
    unlink(snap_path);

    size_t before = ls_db_bundle_count(db);
    CHECK(ls_db_unregister_bundle(db, "/Applications/NoneApp.app") == 0 &&
              ls_db_bundle_count(db) == before - 1u,
          "unregister bundle decrements count");

    ls_db_destroy(db2);
    ls_db_destroy(db);
}

typedef struct {
    ls_db_t *db;
    int tid;
} worker_arg_t;

static void *reader_thread(void *arg) {
    worker_arg_t *wa = (worker_arg_t *)arg;
    char bid[LS_MAX_BUNDLE_ID];
    for (int i = 0; i < 400; i++) {
        (void)ls_db_copy_default_handler_for_uti(wa->db, "public.png", LS_ROLE_ALL, bid, sizeof(bid));
        (void)ls_db_copy_default_handler_for_url(wa->db, "edens://local", bid, sizeof(bid));
        (void)ls_db_generation(wa->db);
    }
    return NULL;
}

static void *writer_thread(void *arg) {
    worker_arg_t *wa = (worker_arg_t *)arg;
    const char *utis[] = {"public.png"};
    ls_doc_type_spec_t doc = {.utis = utis, .uti_count = 1, .role = LS_ROLE_EDITOR, .rank = LS_RANK_DEFAULT};
    for (int i = 0; i < 80; i++) {
        char id[64], path[128], ver[32];
        snprintf(id, sizeof(id), "org.eden.WorkerApp.%d.%d", wa->tid, i % 8);
        snprintf(path, sizeof(path), "/Applications/Worker_%d_%d.app", wa->tid, i % 8);
        snprintf(ver, sizeof(ver), "1.%d", i);
        ls_bundle_spec_t b = {
            .bundle_id = id,
            .path = path,
            .executable = "Worker",
            .version = ver,
            .doc_types = &doc,
            .doc_type_count = 1,
        };
        (void)ls_db_register_bundle(wa->db, &b);
        if ((i % 4) == 0) {
            (void)ls_db_unregister_bundle(wa->db, path);
        }
    }
    return NULL;
}

static void test_multithread_concurrency(void) {
    ls_db_t *db = ls_db_create();
    pthread_t threads[8];
    worker_arg_t args[8];

    for (int i = 0; i < 8; i++) {
        args[i].db = db;
        args[i].tid = i;
        pthread_create(&threads[i], NULL, (i < 6) ? reader_thread : writer_thread, &args[i]);
    }
    for (int i = 0; i < 8; i++) {
        pthread_join(threads[i], NULL);
    }
    CHECK(ls_db_generation(db) > 100u, "8-thread concurrency completed cleanly (gen=%llu)",
          (unsigned long long)ls_db_generation(db));
    ls_db_destroy(db);
}

#pragma clang diagnostic pop

int main(void) {
    printf("=== EdenOS Clean-Room LaunchServices Host-Differential Test Suite ===\n");
    test_uti_host_differential();
    test_lsdb_ranking_and_snapshots();
    test_multithread_concurrency();
    printf("RESULT: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
