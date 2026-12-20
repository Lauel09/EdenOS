/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-WEB-1-jsc-probe.m -- End-to-end verification probe for upstream WebKit
 * JavaScriptCore.framework (ES2024 + ICU Intl + ObjC JSContext/JSExport/Blocks/
 * JSManagedValue + WebAssembly Fibonacci & IEEE CRC32 + JIT hot-loop benchmark).
 *
 * Compiles and runs identically on macOS host (Apple JavaScriptCore.framework)
 * and EdenOS arm64 / amd64 guests.
 */
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import <mach/mach_time.h>
#import <stdint.h>
#import <stdio.h>
#import <stdlib.h>
#import <string.h>

static int g_fails = 0;

static void check_pass(const char *tag, const char *detail) {
    printf("PROBE_PASS %s %s\n", tag, detail ? detail : "ok");
    fflush(stdout);
}

static void check_fail(const char *tag, const char *detail) {
    printf("PROBE_FAIL %s %s\n", tag, detail ? detail : "failed");
    fflush(stdout);
    g_fails++;
}

static double now_ms(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) {
        mach_timebase_info(&tb);
    }
    uint64_t t = mach_absolute_time();
    return ((double)t * (double)tb.numer / (double)tb.denom) / 1e6;
}

static uint32_t host_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

/* =========================================================================
 * 1. C API: ES2024 (BigInt, Symbol, Proxy, Promise, TypedArray, Intl, CFString)
 * ========================================================================= */
static void test_c_es2024_and_intl(void) {
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    if (!ctx) {
        check_fail("C_ES2024_FEATURES", "JSGlobalContextCreate returned NULL");
        return;
    }

    JSValueRef exc = NULL;

    /* 1a. BigInt C API + JS arithmetic */
    JSStringRef biStr = JSStringCreateWithUTF8CString("340282366920938463463374607431768211455");
    JSValueRef biVal = JSBigIntCreateWithString(ctx, biStr, &exc);
    JSStringRelease(biStr);
    bool biOk = (exc == NULL && biVal != NULL && JSValueIsBigInt(ctx, biVal));
    JSStringRef biExpr = JSStringCreateWithUTF8CString("((1n << 128n) - 1n).toString()");
    JSValueRef biRes = JSEvaluateScript(ctx, biExpr, NULL, NULL, 1, &exc);
    JSStringRelease(biExpr);
    if (biOk && !exc && biRes) {
        JSStringRef s = JSValueToStringCopy(ctx, biRes, NULL);
        biOk = (s != NULL && JSStringIsEqualToUTF8CString(s, "340282366920938463463374607431768211455"));
        if (s) JSStringRelease(s);
    } else {
        biOk = false;
    }

    /* 1b. Symbol C API */
    JSStringRef symDesc = JSStringCreateWithUTF8CString("eden.token");
    JSValueRef sym = JSValueMakeSymbol(ctx, symDesc);
    JSStringRelease(symDesc);
    bool symOk = (sym != NULL && JSValueIsSymbol(ctx, sym));

    /* 1c. Proxy + ES2024 Object.groupBy / Array.prototype.toSorted */
    const char *es2024Src =
        "(function() {"
        "  const target = { a: 10 };"
        "  const p = new Proxy(target, { get(t, k) { return k in t ? t[k] * 2 : 99; } });"
        "  if (p.a !== 20 || p.missing !== 99) return 'proxy-fail';"
        "  const sorted = [3, 1, 4, 1, 5].toSorted((x, y) => x - y);"
        "  if (sorted.join(',') !== '1,1,3,4,5') return 'tosorted-fail';"
        "  const g = Object.groupBy([1, 2, 3, 4], n => n % 2 === 0 ? 'even' : 'odd');"
        "  if (g.even.join(',') !== '2,4' || g.odd.join(',') !== '1,3') return 'groupby-fail';"
        "  return 'ok';"
        "})()";
    JSStringRef esSrc = JSStringCreateWithUTF8CString(es2024Src);
    JSValueRef esRes = JSEvaluateScript(ctx, esSrc, NULL, NULL, 1, &exc);
    JSStringRelease(esSrc);
    bool esOk = false;
    if (!exc && esRes) {
        JSStringRef s = JSValueToStringCopy(ctx, esRes, NULL);
        esOk = (s != NULL && JSStringIsEqualToUTF8CString(s, "ok"));
        if (s) JSStringRelease(s);
    }

    /* 1d. Deferred Promise + microtask draining */
    JSObjectRef resolveFn = NULL;
    JSObjectRef rejectFn = NULL;
    JSObjectRef promise = JSObjectMakeDeferredPromise(ctx, &resolveFn, &rejectFn, &exc);
    bool promiseOk = false;
    if (!exc && promise && resolveFn) {
        JSObjectRef global = JSContextGetGlobalObject(ctx);
        JSStringRef pKey = JSStringCreateWithUTF8CString("__p");
        JSObjectSetProperty(ctx, global, pKey, promise, kJSPropertyAttributeNone, NULL);
        JSStringRelease(pKey);

        JSStringRef attachSrc = JSStringCreateWithUTF8CString(
            "var __promiseResult = 0; __p.then(v => v + 2).then(v => { __promiseResult = v; });");
        JSEvaluateScript(ctx, attachSrc, NULL, NULL, 1, &exc);
        JSStringRelease(attachSrc);

        JSValueRef arg = JSValueMakeNumber(ctx, 40.0);
        JSObjectCallAsFunction(ctx, resolveFn, NULL, 1, &arg, &exc);

        JSStringRef readSrc = JSStringCreateWithUTF8CString("__promiseResult");
        JSValueRef pr = JSEvaluateScript(ctx, readSrc, NULL, NULL, 1, &exc);
        JSStringRelease(readSrc);
        if (!exc && pr && JSValueToNumber(ctx, pr, NULL) == 42.0) {
            promiseOk = true;
        }
    }

    /* 1e. TypedArray / ArrayBuffer + CRC32 */
    JSObjectRef ta = JSObjectMakeTypedArray(ctx, kJSTypedArrayTypeUint8Array, 16, &exc);
    uint32_t taCrc = 0;
    bool taOk = false;
    if (!exc && ta && JSValueGetTypedArrayType(ctx, ta, NULL) == kJSTypedArrayTypeUint8Array) {
        uint8_t *bytes = (uint8_t *)JSObjectGetTypedArrayBytesPtr(ctx, ta, &exc);
        size_t len = JSObjectGetTypedArrayByteLength(ctx, ta, &exc);
        if (!exc && bytes && len == 16) {
            for (size_t i = 0; i < len; i++) bytes[i] = (uint8_t)(i * 17u + 3u);
            taCrc = host_crc32(bytes, len);
            taOk = true;
        }
    }

    /* 1f. Intl via ICU */
    const char *intlSrc =
        "(function() {"
        "  const nf = new Intl.NumberFormat('en-US', { style: 'currency', currency: 'USD' }).format(1234567.89);"
        "  const cmp = new Intl.Collator('en').compare('apple', 'banana');"
        "  return (nf === '$1,234,567.89' && cmp < 0) ? nf : ('bad:' + nf + ':' + cmp);"
        "})()";
    JSStringRef iSrc = JSStringCreateWithUTF8CString(intlSrc);
    JSValueRef iRes = JSEvaluateScript(ctx, iSrc, NULL, NULL, 1, &exc);
    JSStringRelease(iSrc);
    bool intlOk = false;
    if (!exc && iRes) {
        JSStringRef s = JSValueToStringCopy(ctx, iRes, NULL);
        intlOk = (s != NULL && JSStringIsEqualToUTF8CString(s, "$1,234,567.89"));
        if (s) JSStringRelease(s);
    }

    /* 1g. JSStringRefCF roundtrip */
    CFStringRef cfIn = CFSTR("EdenOS-JSC-Unicode-\u03b1\u03b2\u03b3");
    JSStringRef jsCF = JSStringCreateWithCFString(cfIn);
    CFStringRef cfOut = jsCF ? JSStringCopyCFString(kCFAllocatorDefault, jsCF) : NULL;
    bool cfOk = (cfOut != NULL && CFEqual(cfIn, cfOut));
    if (cfOut) CFRelease(cfOut);
    if (jsCF) JSStringRelease(jsCF);

    JSGlobalContextRelease(ctx);

    char detail[256];
    snprintf(detail, sizeof(detail),
             "bigint=%d sym=%d es2024=%d promise=%d ta=%d(crc=0x%08x) intl=%d cf=%d",
             biOk, symOk, esOk, promiseOk, taOk, taCrc, intlOk, cfOk);
    if (biOk && symOk && esOk && promiseOk && taOk && intlOk && cfOk) {
        check_pass("C_ES2024_FEATURES", detail);
    } else {
        check_fail("C_ES2024_FEATURES", detail);
    }
}

/* =========================================================================
 * 2. ObjC API: JSContext / JSValue / JSManagedValue / JSExport / Blocks / Exc
 * ========================================================================= */
@protocol CounterExport <JSExport>
@property (nonatomic, assign) int32_t value;
- (int32_t)add:(int32_t)delta;
JSExportAs(scaleBy,
- (double)scaleByFactor:(double)factor offset:(double)offset
);
@end

@interface CounterObj : NSObject <CounterExport>
@property (nonatomic, assign) int32_t value;
@end

@implementation CounterObj
- (int32_t)add:(int32_t)delta {
    self.value += delta;
    return self.value;
}
- (double)scaleByFactor:(double)factor offset:(double)offset {
    return (double)self.value * factor + offset;
}
@end

static void test_objc_api(void) {
    @autoreleasepool {
        JSVirtualMachine *vm = [[JSVirtualMachine alloc] init];
        JSContext *ctx = [[JSContext alloc] initWithVirtualMachine:vm];
        ctx.name = @"P8-WEB-1-TestContext";

        __block NSString *capturedExc = nil;
        ctx.exceptionHandler = ^(JSContext *context, JSValue *exception) {
            context.exception = exception;
            capturedExc = [exception toString];
        };

        /* Block bridging */
        ctx[@"objcMul"] = ^int32_t(int32_t a, int32_t b) {
            return a * b;
        };
        JSValue *mulRes = [ctx evaluateScript:@"objcMul(6, 7)"];
        BOOL blockOk = ([mulRes toInt32] == 42);

        /* JSExport bridging */
        CounterObj *counter = [[CounterObj alloc] init];
        counter.value = 10;
        ctx[@"counter"] = counter;
        JSValue *expRes = [ctx evaluateScript:
            @"counter.value = 15; const a = counter.add(5); const s = counter.scaleBy(2.5, 1.0); a + s"];
        BOOL exportOk = (counter.value == 20 && fabs([expRes toDouble] - 71.0) < 1e-6);

        /* JSManagedValue */
        NSObject *owner = [[NSObject alloc] init];
        JSValue *jsObj = [ctx evaluateScript:@"({ tag: 'managed-ok', n: 77 })"];
        JSManagedValue *mv = [JSManagedValue managedValueWithValue:jsObj andOwner:owner];
        JSGarbageCollect(ctx.JSGlobalContextRef);
        BOOL managedOk = (mv.value != nil && [[mv.value[@"tag"] toString] isEqualToString:@"managed-ok"] &&
                          [mv.value[@"n"] toInt32] == 77);
        [vm removeManagedReference:mv withOwner:owner];

        /* Exception handling */
        [ctx evaluateScript:@"throw new TypeError('eden-exc-test')"];
        BOOL excOk = (capturedExc != nil && [capturedExc containsString:@"eden-exc-test"]);

        char detail[256];
        snprintf(detail, sizeof(detail), "block=%d export=%d managed=%d exc=%d",
                 (int)blockOk, (int)exportOk, (int)managedOk, (int)excOk);
        if (blockOk && exportOk && managedOk && excOk) {
            check_pass("OBJC_BRIDGE_AND_EXPORT", detail);
        } else {
            check_fail("OBJC_BRIDGE_AND_EXPORT", detail);
        }
    }
}

/* =========================================================================
 * 3. WebAssembly (BBQ/OMG): Iterative Fibonacci + IEEE CRC32 in Wasm
 * ========================================================================= */
static void test_webassembly(void) {
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    JSValueRef exc = NULL;

    /*
     * Hand-assembled valid Wasm 1.0 binary modules:
     * (1) fib(n: i32) -> i32  (iterative Fibonacci)
     * (2) crc32(ptr: i32, len: i32) -> i32  (IEEE 802.3 CRC32 over exported linear memory)
     */
    const char *wasmScript =
        "(function() {"
        "  if (typeof WebAssembly !== 'object') return 'no-wasm';"
        /* Module 1: iterative fib(n)
         * (module
         *   (func (export "fib") (param $n i32) (result i32)
         *     (local $a i32) (local $b i32) (local $t i32)
         *     (local.set $a (i32.const 0))
         *     (local.set $b (i32.const 1))
         *     (block $break
         *       (loop $loop
         *         (br_if $break (i32.le_s (local.get $n) (i32.const 0)))
         *         (local.set $t (i32.add (local.get $a) (local.get $b)))
         *         (local.set $a (local.get $b))
         *         (local.set $b (local.get $t))
         *         (local.set $n (i32.sub (local.get $n) (i32.const 1)))
         *         (br $loop)))
         *     (local.get $a)))
         */
        "  const fibBody = ["
        "    0x01,0x03,0x7f,"
        "    0x41,0x00,0x21,0x01,"
        "    0x41,0x01,0x21,0x02,"
        "    0x02,0x40,"
        "      0x03,0x40,"
        "        0x20,0x00,0x41,0x00,0x4c,0x0d,0x01,"
        "        0x20,0x01,0x20,0x02,0x6a,0x21,0x03,"
        "        0x20,0x02,0x21,0x01,"
        "        0x20,0x03,0x21,0x02,"
        "        0x20,0x00,0x41,0x01,0x6b,0x21,0x00,"
        "        0x0c,0x00,"
        "      0x0b,"
        "    0x0b,"
        "    0x20,0x01,"
        "    0x0b"
        "  ];"
        "  const fibBytes = new Uint8Array(["
        "    0x00,0x61,0x73,0x6d, 0x01,0x00,0x00,0x00,"
        "    0x01,0x06,0x01,0x60,0x01,0x7f,0x01,0x7f,"
        "    0x03,0x02,0x01,0x00,"
        "    0x07,0x07,0x01,0x03,0x66,0x69,0x62,0x00,0x00,"
        "    0x0a, fibBody.length + 2, 0x01, fibBody.length, ...fibBody"
        "  ]);"
        "  const fibInst = new WebAssembly.Instance(new WebAssembly.Module(fibBytes));"
        "  const f30 = fibInst.exports.fib(30);"
        "  const f40 = fibInst.exports.fib(40);"
        "  if (f30 !== 832040 || f40 !== 102334155) return 'fib-bad:' + f30 + ':' + f40;"

        /* Module 2: IEEE CRC32 over exported linear memory
         * (module
         *   (memory (export "mem") 1)
         *   (func (export "crc32") (param $ptr i32) (param $len i32) (result i32)
         *     (local $crc i32) (local $i i32) (local $b i32)
         *     (local.set $crc (i32.const -1))
         *     (local.set $i (i32.const 0))
         *     (block $outer_brk
         *       (loop $outer
         *         (br_if $outer_brk (i32.ge_u (local.get $i) (local.get $len)))
         *         (local.set $crc (i32.xor (local.get $crc) (i32.load8_u (i32.add (local.get $ptr) (local.get $i)))))
         *         (local.set $b (i32.const 0))
         *         (block $inner_brk
         *           (loop $inner
         *             (br_if $inner_brk (i32.ge_u (local.get $b) (i32.const 8)))
         *             (if (i32.and (local.get $crc) (i32.const 1))
         *               (then (local.set $crc (i32.xor (i32.shr_u (local.get $crc) (i32.const 1)) (i32.const 0xedb88320))))
         *               (else (local.set $crc (i32.shr_u (local.get $crc) (i32.const 1)))))
         *             (local.set $b (i32.add (local.get $b) (i32.const 1)))
         *             (br $inner)))
         *         (local.set $i (i32.add (local.get $i) (i32.const 1)))
         *         (br $outer)))
         *     (i32.xor (local.get $crc) (i32.const -1))))
         */
        "  const crcBody = ["
        "    0x01,0x03,0x7f,"                                 /* 3 i32 locals: 2=crc, 3=i, 4=b */
        "    0x41,0x7f,0x21,0x02,"                            /* crc = -1 */
        "    0x41,0x00,0x21,0x03,"                            /* i = 0 */
        "    0x02,0x40,"                                      /* block $outer_brk */
        "      0x03,0x40,"                                    /* loop $outer */
        "        0x20,0x03,0x20,0x01,0x4f,0x0d,0x01,"         /* br_if 1 (i >=u len) */
        "        0x20,0x02,"                                  /* crc */
        "        0x20,0x00,0x20,0x03,0x6a,0x2d,0x00,0x00,"    /* i32.load8_u(ptr + i) */
        "        0x73,0x21,0x02,"                             /* crc ^= byte */
        "        0x41,0x00,0x21,0x04,"                        /* b = 0 */
        "        0x02,0x40,"                                  /* block $inner_brk */
        "          0x03,0x40,"                                /* loop $inner */
        "            0x20,0x04,0x41,0x08,0x4f,0x0d,0x01,"     /* br_if 1 (b >=u 8) */
        "            0x20,0x02,0x41,0x01,0x71,"               /* crc & 1 */
        "            0x04,0x40,"                              /* if */
        "              0x20,0x02,0x41,0x01,0x76,"             /* crc >>> 1 */
        "              0x41,0xa0,0x86,0xe2,0xed,0x7e,"        /* i32.const -306674912 (0xedb88320) */
        "              0x73,0x21,0x02,"                       /* crc = (crc >>> 1) ^ 0xedb88320 */
        "            0x05,"                                   /* else */
        "              0x20,0x02,0x41,0x01,0x76,0x21,0x02,"   /* crc = crc >>> 1 */
        "            0x0b,"                                   /* end if */
        "            0x20,0x04,0x41,0x01,0x6a,0x21,0x04,"     /* b++ */
        "            0x0c,0x00,"                              /* br $inner */
        "          0x0b,"                                     /* end loop */
        "        0x0b,"                                       /* end block */
        "        0x20,0x03,0x41,0x01,0x6a,0x21,0x03,"         /* i++ */
        "        0x0c,0x00,"                                  /* br $outer */
        "      0x0b,"                                         /* end loop */
        "    0x0b,"                                           /* end block */
        "    0x20,0x02,0x41,0x7f,0x73,"                       /* crc ^ -1 */
        "    0x0b"                                            /* end func */
        "  ];"
        "  const codeSec = [0x0a, crcBody.length + 2, 0x01, crcBody.length, ...crcBody];"
        "  const crcBytes = new Uint8Array(["
        "    0x00,0x61,0x73,0x6d, 0x01,0x00,0x00,0x00,"
        "    0x01,0x07,0x01,0x60,0x02,0x7f,0x7f,0x01,0x7f,"
        "    0x03,0x02,0x01,0x00,"
        "    0x05,0x03,0x01,0x00,0x01,"
        "    0x07,0x0f,0x02,"
        "      0x03,0x6d,0x65,0x6d,0x02,0x00,"
        "      0x05,0x63,0x72,0x63,0x33,0x32,0x00,0x00,"
        "    ...codeSec"
        "  ]);"
        "  const crcInst = new WebAssembly.Instance(new WebAssembly.Module(crcBytes));"
        "  const mem = new Uint8Array(crcInst.exports.mem.buffer);"
        "  const msg = '123456789';"
        "  for (let i = 0; i < msg.length; i++) mem[i] = msg.charCodeAt(i);"
        "  const digest = (crcInst.exports.crc32(0, msg.length) >>> 0).toString(16);"
        "  if (digest !== 'cbf43926') return 'crc-bad:' + digest;"
        "  return 'ok:fib30=' + f30 + ',fib40=' + f40 + ',crc32=0x' + digest;"
        "})()";

    JSStringRef s = JSStringCreateWithUTF8CString(wasmScript);
    JSValueRef res = JSEvaluateScript(ctx, s, NULL, NULL, 1, &exc);
    JSStringRelease(s);

    if (exc) {
        JSStringRef es = JSValueToStringCopy(ctx, exc, NULL);
        char ebuf[256] = {0};
        if (es) {
            JSStringGetUTF8CString(es, ebuf, sizeof(ebuf));
            JSStringRelease(es);
        }
        check_fail("WASM_FIB_CRC32", ebuf);
    } else {
        JSStringRef rs = JSValueToStringCopy(ctx, res, NULL);
        char rbuf[256] = {0};
        if (rs) {
            JSStringGetUTF8CString(rs, rbuf, sizeof(rbuf));
            JSStringRelease(rs);
        }
        if (strncmp(rbuf, "ok:", 3) == 0) {
            check_pass("WASM_FIB_CRC32", rbuf + 3);
        } else {
            check_fail("WASM_FIB_CRC32", rbuf);
        }
    }
    JSGlobalContextRelease(ctx);
}

/* =========================================================================
 * 4. Hot Numeric Loop (for JIT vs Interpreter tier-up speedup proof)
 * ========================================================================= */
static void test_hot_loop(uint32_t iters) {
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    JSValueRef exc = NULL;

    char script[512];
    snprintf(script, sizeof(script),
        "(function(N) {"
        "  function hot(n) {"
        "    let h = 0x811c9dc5 | 0;"
        "    for (let i = 1; i <= n; i++) {"
        "      h = Math.imul(h ^ i, 0x01000193);"
        "      h = (h + (h >>> 13)) | 0;"
        "    }"
        "    return h >>> 0;"
        "  }"
        "  return hot(N);"
        "})(%u)", iters);

    JSStringRef s = JSStringCreateWithUTF8CString(script);
    double t0 = now_ms();
    JSValueRef res = JSEvaluateScript(ctx, s, NULL, NULL, 1, &exc);
    double elapsed = now_ms() - t0;
    JSStringRelease(s);

    if (exc || !res) {
        check_fail("JIT_HOT_LOOP", "exception during hot loop");
    } else {
        uint32_t got = (uint32_t)JSValueToUInt32(ctx, res, NULL);
        /* Compute reference hash in C to verify exact JIT numerical fidelity */
        uint32_t h = 0x811c9dc5u;
        for (uint32_t i = 1; i <= iters; i++) {
            h = (h ^ i) * 0x01000193u;
            h = h + (h >> 13);
        }
        char detail[256];
        snprintf(detail, sizeof(detail), "iters=%u hash=0x%08x expected=0x%08x elapsed_ms=%.2f",
                 iters, got, h, elapsed);
        if (got == h) {
            check_pass("JIT_HOT_LOOP", detail);
        } else {
            check_fail("JIT_HOT_LOOP", detail);
        }
    }
    JSGlobalContextRelease(ctx);
}

int main(int argc, char **argv) {
    uint32_t iters = 5000000u;
    int benchOnly = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bench-only") == 0) {
            benchOnly = 1;
        } else if (strncmp(argv[i], "--iters=", 8) == 0) {
            iters = (uint32_t)strtoul(argv[i] + 8, NULL, 10);
        }
    }

    if (!benchOnly) {
        test_c_es2024_and_intl();
        test_objc_api();
        test_webassembly();
    }
    test_hot_loop(iters);

    printf("P8_WEB_1_JSC_PROBE_DONE fails=%d\n", g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
