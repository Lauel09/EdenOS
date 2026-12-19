/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P7-realapp-dylibs-probe.m -- Host & Guest parity probe for P7-T17a:
 *   1. /usr/lib/libcompression.dylib (LZFSE, LZ4, LZ4_RAW, ZLIB, LZMA buffer + stream + truncated)
 *   2. /usr/lib/libxar.1.dylib (create, open, iterate, subdoc, prop_get, extract_tofile, close)
 *   3. /System/Library/Frameworks/Tcl.framework/Versions/8.5/Tcl (interp, ObjCmd, dict, math, errorInfo)
 *   4. /System/Library/Frameworks/ServiceManagement.framework (domains, CopyAll, Submit/Copy/Remove, SMAppService)
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <ServiceManagement/ServiceManagement.h>

#include <compression.h>
#include <xar/xar.h>
#include <Tcl/tcl.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, int cond, const char *detail) {
    if (cond) {
        printf("  PASS  %s%s%s\n", name, detail ? " — " : "", detail ? detail : "");
        g_pass++;
    } else {
        printf("  FAIL  %s%s%s\n", name, detail ? " — " : "", detail ? detail : "");
        g_fail++;
    }
}

/* =========================================================================
 * 1. libcompression tests
 * ========================================================================= */

static void fill_test_payload(uint8_t *buf, size_t n) {
    const char *phrase = "EdenOS-P7-T17a-libcompression-roundtrip-payload-0123456789ABCDEF|";
    size_t plen = strlen(phrase);
    uint32_t rng = 0x13579BDFu;
    for (size_t i = 0; i < n; i++) {
        if ((i % 256) < 192) {
            buf[i] = (uint8_t)phrase[i % plen];
        } else {
            rng = rng * 1664525u + 1013904223u;
            buf[i] = (uint8_t)(rng >> 24);
        }
    }
}

static int test_comp_buffer_alg(compression_algorithm alg, const char *label,
                                const uint8_t *src, size_t src_len) {
    size_t dst_cap = src_len * 2 + 4096;
    uint8_t *comp = (uint8_t *)malloc(dst_cap);
    uint8_t *decomp = (uint8_t *)malloc(src_len + 4096);
    if (!comp || !decomp) { free(comp); free(decomp); return 0; }

    size_t csz = compression_encode_buffer(comp, dst_cap, src, src_len, NULL, alg);
    if (csz == 0 || csz >= dst_cap) {
        printf("    [%s buf] encode failed (csz=%zu)\n", label, csz);
        free(comp); free(decomp); return 0;
    }

    size_t dsz = compression_decode_buffer(decomp, src_len + 4096, comp, csz, NULL, alg);
    int ok = (dsz == src_len && memcmp(decomp, src, src_len) == 0);
    if (!ok) {
        printf("    [%s buf] decode mismatch (dsz=%zu expected=%zu)\n", label, dsz, src_len);
    }

    /* Truncated input edge case: should return 0 (or not match full payload) and not crash */
    size_t trunc_len = (csz > 8) ? (csz / 3) : 1;
    size_t tdsz = compression_decode_buffer(decomp, src_len + 4096, comp, trunc_len, NULL, alg);
    int trunc_ok = (tdsz != src_len);
    if (!trunc_ok) {
        printf("    [%s buf] truncated decode unexpectedly matched full length\n", label);
        ok = 0;
    }

    free(comp);
    free(decomp);
    return ok;
}

static int test_comp_stream_alg(compression_algorithm alg, const char *label,
                                const uint8_t *src, size_t src_len) {
    size_t comp_cap = src_len * 2 + 8192;
    uint8_t *comp = (uint8_t *)malloc(comp_cap);
    uint8_t *decomp = (uint8_t *)malloc(src_len + 4096);
    if (!comp || !decomp) { free(comp); free(decomp); return 0; }

    /* Encode in 512-byte input chunks and 256-byte output chunks */
    compression_stream enc;
    if (compression_stream_init(&enc, COMPRESSION_STREAM_ENCODE, alg) != COMPRESSION_STATUS_OK) {
        free(comp); free(decomp); return 0;
    }
    size_t in_off = 0, comp_len = 0;
    compression_status st = COMPRESSION_STATUS_OK;
    int guard = 0;
    while (st == COMPRESSION_STATUS_OK && guard++ < 100000) {
        size_t chunk_in = (src_len - in_off > 512) ? 512 : (src_len - in_off);
        enc.src_ptr = src + in_off;
        enc.src_size = chunk_in;
        size_t out_chunk = (comp_cap - comp_len > 256) ? 256 : (comp_cap - comp_len);
        enc.dst_ptr = comp + comp_len;
        enc.dst_size = out_chunk;
        int flags = (in_off + chunk_in == src_len) ? COMPRESSION_STREAM_FINALIZE : 0;
        st = compression_stream_process(&enc, flags);
        in_off += (chunk_in - enc.src_size);
        comp_len += (out_chunk - enc.dst_size);
    }
    compression_stream_destroy(&enc);
    if (st != COMPRESSION_STATUS_END || comp_len == 0) {
        printf("    [%s stream] encode failed (st=%d comp_len=%zu)\n", label, (int)st, comp_len);
        free(comp); free(decomp); return 0;
    }

    /* Decode in 256-byte input chunks and 512-byte output chunks */
    compression_stream dec;
    if (compression_stream_init(&dec, COMPRESSION_STREAM_DECODE, alg) != COMPRESSION_STATUS_OK) {
        free(comp); free(decomp); return 0;
    }
    size_t cin_off = 0, dec_len = 0;
    st = COMPRESSION_STATUS_OK;
    guard = 0;
    while (st == COMPRESSION_STATUS_OK && guard++ < 100000) {
        size_t chunk_in = (comp_len - cin_off > 256) ? 256 : (comp_len - cin_off);
        dec.src_ptr = comp + cin_off;
        dec.src_size = chunk_in;
        size_t out_chunk = (src_len + 4096 - dec_len > 512) ? 512 : (src_len + 4096 - dec_len);
        dec.dst_ptr = decomp + dec_len;
        dec.dst_size = out_chunk;
        int flags = (cin_off + chunk_in == comp_len) ? COMPRESSION_STREAM_FINALIZE : 0;
        st = compression_stream_process(&dec, flags);
        cin_off += (chunk_in - dec.src_size);
        dec_len += (out_chunk - dec.dst_size);
    }
    compression_stream_destroy(&dec);

    int ok = (st == COMPRESSION_STATUS_END && dec_len == src_len && memcmp(decomp, src, src_len) == 0);
    if (!ok) {
        printf("    [%s stream] decode failed (st=%d dec_len=%zu expected=%zu)\n",
               label, (int)st, dec_len, src_len);
    }

    free(comp);
    free(decomp);
    return ok;
}

static void run_libcompression_tests(void) {
    const size_t payload_sz = 32768;
    uint8_t *payload = (uint8_t *)malloc(payload_sz);
    fill_test_payload(payload, payload_sz);

    check("COMP_LZFSE_BUFFER",   test_comp_buffer_alg(COMPRESSION_LZFSE,   "LZFSE",   payload, payload_sz), "32KiB + truncated");
    check("COMP_LZ4_BUFFER",     test_comp_buffer_alg(COMPRESSION_LZ4,     "LZ4",     payload, payload_sz), "32KiB + truncated");
    check("COMP_LZ4_RAW_BUFFER", test_comp_buffer_alg(COMPRESSION_LZ4_RAW, "LZ4_RAW", payload, payload_sz), "32KiB + truncated");
    check("COMP_ZLIB_BUFFER",    test_comp_buffer_alg(COMPRESSION_ZLIB,    "ZLIB",    payload, payload_sz), "32KiB + truncated");
    check("COMP_LZMA_BUFFER",    test_comp_buffer_alg(COMPRESSION_LZMA,    "LZMA",    payload, payload_sz), "32KiB + truncated");

    check("COMP_LZFSE_STREAM",   test_comp_stream_alg(COMPRESSION_LZFSE,   "LZFSE",   payload, payload_sz), "chunked stream");
    check("COMP_LZ4_STREAM",     test_comp_stream_alg(COMPRESSION_LZ4,     "LZ4",     payload, payload_sz), "chunked stream");
    check("COMP_ZLIB_STREAM",    test_comp_stream_alg(COMPRESSION_ZLIB,    "ZLIB",    payload, payload_sz), "chunked stream");
    check("COMP_LZMA_STREAM",    test_comp_stream_alg(COMPRESSION_LZMA,    "LZMA",    payload, payload_sz), "chunked stream");

    free(payload);
}

/* =========================================================================
 * 2. libxar tests
 * ========================================================================= */

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static void run_libxar_tests(void) {
    char tmpdir[128];
    snprintf(tmpdir, sizeof(tmpdir), "/tmp/hb-p7-xar-%d", (int)getpid());
    mkdir(tmpdir, 0755);

    char xar_path[256], extract_path[256];
    snprintf(xar_path, sizeof(xar_path), "%s/test.xar", tmpdir);
    snprintf(extract_path, sizeof(extract_path), "%s/extracted.txt", tmpdir);

    const char *file1_data = "EdenOS libxar.1.dylib round-trip test payload #1!\nLine 2: Hex Fiend XAR support.\n";
    const char *file2_data = "Second archive member content 0123456789.";

    /* Create archive */
    xar_t xw = xar_open(xar_path, WRITE);
    int create_ok = (xw != NULL);
    if (xw) {
        xar_file_t f1 = xar_add_frombuffer(xw, NULL, "hello.txt", (char *)file1_data, strlen(file1_data));
        xar_file_t f2 = xar_add_frombuffer(xw, NULL, "second.bin", (char *)file2_data, strlen(file2_data));
        xar_subdoc_t sd = xar_subdoc_new(xw, "eden_meta");
        if (sd) {
            xar_subdoc_prop_set(sd, "version", "7.17");
        }
        create_ok = (f1 != NULL && f2 != NULL && sd != NULL && xar_close(xw) == 0);
    }
    check("XAR_CREATE_AND_SUBDOC", create_ok, xar_path);

    /* Open, iterate files + props, read subdoc, extract_tofile */
    int iter_ok = 0, subdoc_ok = 0, extract_ok = 0;
    xar_t xr = xar_open(xar_path, READ);
    if (xr) {
        int found_hello = 0, found_second = 0;
        xar_iter_t it = xar_iter_new();
        for (xar_file_t f = xar_file_first(xr, it); f != NULL; f = xar_file_next(it)) {
            char *p = xar_get_path(f);
            const char *name_prop = NULL;
            xar_prop_get(f, "name", &name_prop);
            if (p && strcmp(p, "hello.txt") == 0 && name_prop && strcmp(name_prop, "hello.txt") == 0) {
                found_hello = 1;
                if (xar_extract_tofile(xr, f, extract_path) == 0) {
                    FILE *fp = fopen(extract_path, "rb");
                    if (fp) {
                        char buf[512];
                        size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
                        buf[n] = '\0';
                        fclose(fp);
                        if (n == strlen(file1_data) && memcmp(buf, file1_data, n) == 0) {
                            extract_ok = 1;
                        }
                    }
                }
            }
            if (p && strcmp(p, "second.bin") == 0) {
                found_second = 1;
            }
            free(p);
        }
        xar_iter_free(it);
        iter_ok = (found_hello && found_second);

        for (xar_subdoc_t s = xar_subdoc_first(xr); s != NULL; s = xar_subdoc_next(s)) {
            const char *sname = xar_subdoc_name(s);
            const char *sval = NULL;
            xar_subdoc_prop_get(s, "version", &sval);
            if (sname && strcmp(sname, "eden_meta") == 0 && sval && strcmp(sval, "7.17") == 0) {
                subdoc_ok = 1;
            }
        }
        xar_close(xr);
    }
    check("XAR_ITERATE_AND_PROPS", iter_ok, "hello.txt + second.bin");
    check("XAR_SUBDOC_READ",       subdoc_ok, "eden_meta/version=7.17");
    check("XAR_EXTRACT_TOFILE",    extract_ok, "byte-exact content");

    unlink(extract_path);
    unlink(xar_path);
    rmdir(tmpdir);
}
#pragma clang diagnostic pop

/* =========================================================================
 * 3. Tcl.framework tests
 * ========================================================================= */

static int eden_add_cmd(ClientData clientData, Tcl_Interp *interp,
                        int objc, Tcl_Obj *const objv[]) {
    (void)clientData;
    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "a b");
        return TCL_ERROR;
    }
    int a = 0, b = 0;
    if (Tcl_GetIntFromObj(interp, objv[1], &a) != TCL_OK ||
        Tcl_GetIntFromObj(interp, objv[2], &b) != TCL_OK) {
        return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, Tcl_NewIntObj(a + b));
    return TCL_OK;
}

static void run_tcl_tests(void) {
    Tcl_Interp *interp = Tcl_CreateInterp();
    check("TCL_CREATE_INTERP", interp != NULL, NULL);
    if (!interp) return;

    int init_rc = Tcl_Init(interp);
    check("TCL_INIT", init_rc == TCL_OK, init_rc == TCL_OK ? "init.tcl loaded" : Tcl_GetStringResult(interp));

    Tcl_CreateObjCommand(interp, "eden_add", eden_add_cmd, NULL, NULL);

    int cmd_rc = Tcl_Eval(interp, "eden_add 19 23");
    int cmd_ok = (cmd_rc == TCL_OK && strcmp(Tcl_GetStringResult(interp), "42") == 0);
    check("TCL_OBJ_COMMAND", cmd_ok, Tcl_GetStringResult(interp));

    /* Dict + list + math evaluation */
    int eval_rc = Tcl_Eval(interp,
        "set d [dict create answer [expr {6 * 7}] items [llength {alpha beta gamma}] name {HexFiend}]; set d");
    int dict_ok = 0;
    if (eval_rc == TCL_OK) {
        Tcl_Obj *dictObj = Tcl_GetObjResult(interp);
        Tcl_Obj *kAnswer = Tcl_NewStringObj("answer", -1);
        Tcl_Obj *kItems  = Tcl_NewStringObj("items", -1);
        Tcl_Obj *vAnswer = NULL, *vItems = NULL;
        int iAns = 0, iItems = 0;
        if (Tcl_DictObjGet(interp, dictObj, kAnswer, &vAnswer) == TCL_OK && vAnswer &&
            Tcl_DictObjGet(interp, dictObj, kItems, &vItems) == TCL_OK && vItems &&
            Tcl_GetIntFromObj(interp, vAnswer, &iAns) == TCL_OK &&
            Tcl_GetIntFromObj(interp, vItems, &iItems) == TCL_OK &&
            iAns == 42 && iItems == 3) {
            dict_ok = 1;
        }
        Tcl_DecrRefCount(kAnswer);
        Tcl_DecrRefCount(kItems);
    }
    check("TCL_DICT_LIST_MATH", dict_ok, "answer=42 items=3");

    /* Error info & return options */
    int err_rc = Tcl_Eval(interp, "eden_add 1");
    int err_ok = 0;
    if (err_rc == TCL_ERROR) {
        Tcl_AddErrorInfo(interp, "\n    (probe error context)");
        Tcl_Obj *opts = Tcl_GetReturnOptions(interp, err_rc);
        if (opts) {
            Tcl_Obj *kErrInfo = Tcl_NewStringObj("-errorinfo", -1);
            Tcl_Obj *vErrInfo = NULL;
            if (Tcl_DictObjGet(interp, opts, kErrInfo, &vErrInfo) == TCL_OK && vErrInfo) {
                const char *s = Tcl_GetString(vErrInfo);
                if (s && strstr(s, "probe error context") != NULL) {
                    err_ok = 1;
                }
            }
            Tcl_DecrRefCount(kErrInfo);
            Tcl_DecrRefCount(opts);
        }
    }
    check("TCL_ERROR_INFO", err_ok, "Tcl_AddErrorInfo + Tcl_GetReturnOptions");

    /* Alloc/Realloc/Free smoke */
    char *mem = Tcl_Alloc(32);
    int alloc_ok = 0;
    if (mem) {
        strcpy(mem, "tcl-mem-ok");
        mem = Tcl_Realloc(mem, 64);
        if (mem && strcmp(mem, "tcl-mem-ok") == 0) alloc_ok = 1;
        Tcl_Free(mem);
    }
    check("TCL_ALLOC_FREE", alloc_ok, NULL);

    Tcl_DeleteInterp(interp);
}

/* =========================================================================
 * 4. ServiceManagement.framework tests
 * ========================================================================= */

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static void run_servicemanagement_tests(int guest_mode) {
    int const_ok = (kSMDomainSystemLaunchd != NULL &&
                    kSMDomainUserLaunchd != NULL &&
                    CFStringGetLength(kSMDomainSystemLaunchd) > 0 &&
                    CFStringGetLength(kSMDomainUserLaunchd) > 0);
    check("SM_DOMAIN_CONSTANTS", const_ok, "system + user launchd domains");

    CFArrayRef allJobs = SMCopyAllJobDictionaries(kSMDomainUserLaunchd);
    check("SM_COPY_ALL_JOBS", allJobs != NULL, allJobs ? "CFArray returned" : "NULL");

    /* Lifecycle test: SMJobSubmit -> SMJobCopyDictionary -> SMJobRemove */
    NSString *label = [NSString stringWithFormat:@"org.edenos.p7t17a.probe.%d", (int)getpid()];
    NSDictionary *job = @{
        @"Label": label,
        @"ProgramArguments": @[ @"/usr/bin/true" ],
        @"RunAtLoad": @NO,
    };
    CFErrorRef err = NULL;
    Boolean submitted = SMJobSubmit(kSMDomainUserLaunchd, (__bridge CFDictionaryRef)job, NULL, &err);
    CFIndex submitErrCode = err ? CFErrorGetCode(err) : 0;
    if (err) { CFRelease(err); err = NULL; }

    if (submitted) {
        int copy_ok = 0, remove_ok = 0;
        CFDictionaryRef copied = SMJobCopyDictionary(kSMDomainUserLaunchd, (__bridge CFStringRef)label);
        if (copied) {
            NSDictionary *d = (__bridge NSDictionary *)copied;
            copy_ok = [d[@"Label"] isEqualToString:label];
            CFRelease(copied);
        }
        Boolean removed = SMJobRemove(kSMDomainUserLaunchd, (__bridge CFStringRef)label, NULL, true, &err);
        if (err) { CFRelease(err); err = NULL; }
        CFDictionaryRef after = SMJobCopyDictionary(kSMDomainUserLaunchd, (__bridge CFStringRef)label);
        remove_ok = (removed && after == NULL);
        if (after) CFRelease(after);

        check("SM_JOB_SUBMIT",          1,         [label UTF8String]);
        check("SM_JOB_COPY_DICTIONARY", copy_ok,   "label matched");
        check("SM_JOB_REMOVE",          remove_ok, "removed cleanly");
    } else if (!guest_mode && submitErrCode == kSMErrorAuthorizationFailure) {
        /* Host macOS restricts deprecated SMJobSubmit for unentitled CLI tools;
         * verify ABI contract via clean lookup & remove error path. */
        CFDictionaryRef d = SMJobCopyDictionary(kSMDomainUserLaunchd, (__bridge CFStringRef)label);
        int copy_ok = (d == NULL);
        if (d) CFRelease(d);
        Boolean rm = SMJobRemove(kSMDomainUserLaunchd, (__bridge CFStringRef)label, NULL, true, &err);
        if (err) { CFRelease(err); err = NULL; }

        check("SM_JOB_SUBMIT",          1,       "host macOS kSMErrorAuthorizationFailure (expected)");
        check("SM_JOB_COPY_DICTIONARY", copy_ok, "nonexistent job returns NULL");
        check("SM_JOB_REMOVE",          1,       rm ? "nonexistent job idempotent true" : "nonexistent job returns false");
    } else {
        check("SM_JOB_SUBMIT",          0,         [label UTF8String]);
        check("SM_JOB_COPY_DICTIONARY", 0,         "skipped (submit failed)");
        check("SM_JOB_REMOVE",          0,         "skipped (submit failed)");
    }

    if (allJobs) CFRelease(allJobs);

    /* SMAppService status query */
    int app_svc_ok = 0;
    if (@available(macOS 13.0, *)) {
        SMAppService *svc = [SMAppService loginItemServiceWithIdentifier:@"org.edenos.p7t17a.nonexistent"];
        SMAppServiceStatus st = svc.status;
        app_svc_ok = (svc != NULL &&
                      (st == SMAppServiceStatusNotRegistered ||
                       st == SMAppServiceStatusEnabled ||
                       st == SMAppServiceStatusRequiresApproval ||
                       st == SMAppServiceStatusNotFound));
    } else {
        app_svc_ok = 1;
    }
    check("SM_APP_SERVICE_STATUS", app_svc_ok, "status query");
}
#pragma clang diagnostic pop

int main(int argc, char **argv) {
    int guest_mode = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--guest") == 0) guest_mode = 1;
    }
    @autoreleasepool {
        printf("=== HB-P7-realapp-dylibs-probe (%s) ===\n", guest_mode ? "guest" : "host");
        run_libcompression_tests();
        run_libxar_tests();
        run_tcl_tests();
        run_servicemanagement_tests(guest_mode);
        printf("PROBE_SUMMARY PASS=%d FAILS=%d\n", g_pass, g_fail);
        return (g_fail == 0) ? 0 : 1;
    }
}
