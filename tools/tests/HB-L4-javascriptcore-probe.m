/* SPDX-License-Identifier: MPL-2.0 */
/* HB-L4-javascriptcore-probe.m -- Stock-SDK differential parity probe for
 * JavaScriptCore.framework (C API + Objective-C API).
 * Compiles unmodified against macOS host SDK and EdenOS dual-arch sysroots. */

#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails = 0;

static void check_pass(const char *tag, const char *detail) {
    printf("PROBE_PASS %s %s\n", tag, detail ? detail : "");
    fflush(stdout);
}

static void check_fail(const char *tag, const char *detail) {
    printf("PROBE_FAIL %s %s\n", tag, detail ? detail : "");
    fflush(stdout);
    g_fails++;
}

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

static void jstr_to_cstr(JSStringRef s, char *buf, size_t sz) {
    if (!s || sz == 0) {
        if (sz > 0) buf[0] = '\0';
        return;
    }
    JSStringGetUTF8CString(s, buf, sz);
}

/* =========================================================================
 * Custom JSClass fixtures
 * ========================================================================= */

typedef struct {
    int counter;
    int finalizedFlagIndex;
} CustomPriv;

static int g_finalizedCount = 0;

static JSValueRef custom_get_prop(JSContextRef ctx, JSObjectRef object,
                                  JSStringRef propName, JSValueRef *exception) {
    (void)exception;
    CustomPriv *p = (CustomPriv *)JSObjectGetPrivate(object);
    if (!p) return NULL;
    if (JSStringIsEqualToUTF8CString(propName, "count")) {
        return JSValueMakeNumber(ctx, (double)p->counter);
    }
    if (JSStringIsEqualToUTF8CString(propName, "doubled")) {
        return JSValueMakeNumber(ctx, (double)(p->counter * 2));
    }
    return NULL;
}

static bool custom_set_prop(JSContextRef ctx, JSObjectRef object,
                            JSStringRef propName, JSValueRef value, JSValueRef *exception) {
    CustomPriv *p = (CustomPriv *)JSObjectGetPrivate(object);
    if (!p) return false;
    if (JSStringIsEqualToUTF8CString(propName, "count")) {
        p->counter = (int)JSValueToNumber(ctx, value, exception);
        return true;
    }
    return false;
}

static void custom_finalize(JSObjectRef object) {
    CustomPriv *p = (CustomPriv *)JSObjectGetPrivate(object);
    if (p) {
        g_finalizedCount++;
        free(p);
    }
}

static JSValueRef cb_mul_add(JSContextRef ctx, JSObjectRef function, JSObjectRef thisObject,
                             size_t argc, const JSValueRef argv[], JSValueRef *exception) {
    (void)function; (void)thisObject;
    if (argc < 3) return JSValueMakeNumber(ctx, 0);
    double a = JSValueToNumber(ctx, argv[0], exception);
    double b = JSValueToNumber(ctx, argv[1], exception);
    double c = JSValueToNumber(ctx, argv[2], exception);
    return JSValueMakeNumber(ctx, a * b + c);
}

static JSObjectRef cb_point_ctor(JSContextRef ctx, JSObjectRef constructor,
                                 size_t argc, const JSValueRef argv[], JSValueRef *exception) {
    (void)constructor;
    JSObjectRef obj = JSObjectMake(ctx, NULL, NULL);
    JSStringRef kx = JSStringCreateWithUTF8CString("x");
    JSStringRef ky = JSStringCreateWithUTF8CString("y");
    JSObjectSetProperty(ctx, obj, kx, argc > 0 ? argv[0] : JSValueMakeNumber(ctx, 0),
                        kJSPropertyAttributeNone, exception);
    JSObjectSetProperty(ctx, obj, ky, argc > 1 ? argv[1] : JSValueMakeNumber(ctx, 0),
                        kJSPropertyAttributeNone, exception);
    JSStringRelease(kx);
    JSStringRelease(ky);
    return obj;
}

static int g_abDeallocCalled = 0;
static void ab_dealloc(void *bytes, void *deallocatorContext) {
    (void)deallocatorContext;
    g_abDeallocCalled++;
    free(bytes);
}

/* =========================================================================
 * JSExport ObjC fixture
 * ========================================================================= */

@protocol CalcExport <JSExport>
@property (nonatomic) double accumulator;
@property (nonatomic, readonly, copy) NSString *label;
- (double)add:(double)x;
- (double)multiply:(double)a by:(double)b;
- (NSString *)summaryWithPrefix:(NSString *)prefix;
@end

@interface EdenCalc : NSObject <CalcExport>
@property (nonatomic) double accumulator;
@property (nonatomic, copy) NSString *label;
@end

@implementation EdenCalc
- (instancetype)initWithLabel:(NSString *)lbl {
    self = [super init];
    if (self) {
        _label = [lbl copy];
        _accumulator = 10.0;
    }
    return self;
}
- (double)add:(double)x {
    _accumulator += x;
    return _accumulator;
}
- (double)multiply:(double)a by:(double)b {
    double r = a * b;
    _accumulator += r;
    return r;
}
- (NSString *)summaryWithPrefix:(NSString *)prefix {
    return [NSString stringWithFormat:@"%@:%@=%.1f", prefix, _label, _accumulator];
}
@end

/* =========================================================================
 * Test Suites
 * ========================================================================= */

static void test_c_context_eval(void) {
    JSContextGroupRef grp = JSContextGroupCreate();
    JSGlobalContextRef ctx = JSGlobalContextCreateInGroup(grp, NULL);
    JSContextGroupRef gotGrp = JSContextGetGroup(ctx);
    JSGlobalContextRef gotGlob = JSContextGetGlobalContext(ctx);

    JSStringRef good = JSStringCreateWithUTF8CString("let a = 19; let b = 23; a + b;");
    JSStringRef bad  = JSStringCreateWithUTF8CString("function ( {");
    JSValueRef exc = NULL;
    bool synGood = JSCheckScriptSyntax(ctx, good, NULL, 1, &exc);
    bool synBad  = JSCheckScriptSyntax(ctx, bad, NULL, 1, &exc);
    JSValueRef val = JSEvaluateScript(ctx, good, NULL, NULL, 1, &exc);
    double num = val ? JSValueToNumber(ctx, val, NULL) : -1.0;

    JSChar u16[] = { 'H', 'i', '!' };
    JSStringRef su16 = JSStringCreateWithCharacters(u16, 3);
    char utf8Buf[32] = {0};
    JSStringGetUTF8CString(su16, utf8Buf, sizeof(utf8Buf));
    bool strEq = JSStringIsEqualToUTF8CString(su16, "Hi!") && JSStringGetLength(su16) == 3;
    JSStringRelease(su16);
    JSStringRelease(good);
    JSStringRelease(bad);
    JSGlobalContextRelease(ctx);
    JSContextGroupRelease(grp);

    if (gotGrp == grp && gotGlob == ctx && synGood && !synBad && num == 42.0 && strEq && strcmp(utf8Buf, "Hi!") == 0) {
        check_pass("C_CONTEXT_EVAL", "sum=42 synGood=1 synBad=0 u16=Hi!");
    } else {
        char msg[128];
        snprintf(msg, sizeof(msg), "synGood=%d synBad=%d num=%.1f strEq=%d", synGood, synBad, num, strEq);
        check_fail("C_CONTEXT_EVAL", msg);
    }
}

static void test_c_es2023_features(void) {
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    const char *src =
        "class Box { #v; constructor(v){ this.#v = v; } get val(){ return this.#v; } }\n"
        "const b = new Box(7);\n"
        "const m = new Map([['k', 11], ['j', 5]]);\n"
        "const s = new Set([1, 2, 2, 3]);\n"
        "const re = /(?<word>[a-z]+)-(?<num>\\d+)/.exec('eden-2026');\n"
        "const big = ((1n << 64n) + 42n).toString();\n"
        "globalThis.__micro = 0;\n"
        "Promise.resolve(21).then(x => { globalThis.__micro = x * 2; });\n"
        "JSON.stringify({ box: b.val, map: m.get('k'), set: s.size, word: re.groups.word, num: re.groups.num, big });\n";

    JSStringRef sref = JSStringCreateWithUTF8CString(src);
    JSValueRef exc = NULL;
    JSValueRef res = JSEvaluateScript(ctx, sref, NULL, NULL, 1, &exc);
    JSStringRelease(sref);

    char jsonBuf[256] = {0};
    if (res && !exc) {
        JSStringRef rs = JSValueToStringCopy(ctx, res, NULL);
        jstr_to_cstr(rs, jsonBuf, sizeof(jsonBuf));
        JSStringRelease(rs);
    }

    /* Check microtask ran */
    JSStringRef ms = JSStringCreateWithUTF8CString("globalThis.__micro");
    JSValueRef mv = JSEvaluateScript(ctx, ms, NULL, NULL, 1, NULL);
    JSStringRelease(ms);
    int micro = mv ? (int)JSValueToNumber(ctx, mv, NULL) : -1;

    /* Test JSValueMakeFromJSONString + JSValueCreateJSONString */
    JSStringRef jsIn = JSStringCreateWithUTF8CString("{\"ok\":true,\"n\":99}");
    JSValueRef parsed = JSValueMakeFromJSONString(ctx, jsIn);
    JSStringRelease(jsIn);
    JSStringRef roundtrip = parsed ? JSValueCreateJSONString(ctx, parsed, 0, NULL) : NULL;
    char rtBuf[64] = {0};
    if (roundtrip) {
        jstr_to_cstr(roundtrip, rtBuf, sizeof(rtBuf));
        JSStringRelease(roundtrip);
    }

    JSGlobalContextRelease(ctx);

    const char *want = "{\"box\":7,\"map\":11,\"set\":3,\"word\":\"eden\",\"num\":\"2026\",\"big\":\"18446744073709551658\"}";
    if (strcmp(jsonBuf, want) == 0 && micro == 42 && strcmp(rtBuf, "{\"ok\":true,\"n\":99}") == 0) {
        check_pass("C_ES2023_FEATURES", "class=7 map=11 set=3 regex=eden-2026 bigint=ok promise=42 json=ok");
    } else {
        char msg[384];
        snprintf(msg, sizeof(msg), "json=%s micro=%d rt=%s", jsonBuf, micro, rtBuf);
        check_fail("C_ES2023_FEATURES", msg);
    }
}

static void test_c_custom_class(void) {
    g_finalizedCount = 0;
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);

    JSClassDefinition def = kJSClassDefinitionEmpty;
    def.className = "Counter";
    def.getProperty = custom_get_prop;
    def.setProperty = custom_set_prop;
    def.finalize = custom_finalize;
    JSClassRef cls = JSClassCreate(&def);

    CustomPriv *priv = (CustomPriv *)calloc(1, sizeof(CustomPriv));
    priv->counter = 10;
    JSObjectRef obj = JSObjectMake(ctx, cls, priv);

    JSObjectRef global = JSContextGetGlobalObject(ctx);
    JSStringRef kCounter = JSStringCreateWithUTF8CString("ctr");
    JSObjectSetProperty(ctx, global, kCounter, obj, kJSPropertyAttributeNone, NULL);

    JSStringRef sc = JSStringCreateWithUTF8CString("ctr.count = ctr.count + 5; ctr.doubled;");
    JSValueRef v = JSEvaluateScript(ctx, sc, NULL, NULL, 1, NULL);
    JSStringRelease(sc);
    double doubled = v ? JSValueToNumber(ctx, v, NULL) : -1.0;
    int privAfter = priv->counter;

    bool delOk = JSObjectDeleteProperty(ctx, global, kCounter, NULL);
    JSStringRelease(kCounter);

    JSGarbageCollect(ctx);
    JSGlobalContextRelease(ctx);
    JSClassRelease(cls);

    if (doubled == 30.0 && privAfter == 15 && delOk && g_finalizedCount == 1) {
        check_pass("C_CUSTOM_CLASS", "count=15 doubled=30 finalized=1");
    } else {
        char msg[128];
        snprintf(msg, sizeof(msg), "doubled=%.1f priv=%d del=%d fin=%d", doubled, privAfter, delOk, g_finalizedCount);
        check_fail("C_CUSTOM_CLASS", msg);
    }
}

static void test_c_callback_ctor(void) {
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    JSObjectRef global = JSContextGetGlobalObject(ctx);

    JSStringRef fnName = JSStringCreateWithUTF8CString("mulAdd");
    JSObjectRef fn = JSObjectMakeFunctionWithCallback(ctx, fnName, cb_mul_add);
    JSObjectSetProperty(ctx, global, fnName, fn, kJSPropertyAttributeNone, NULL);

    JSStringRef ctorName = JSStringCreateWithUTF8CString("Point");
    JSObjectRef ctor = JSObjectMakeConstructor(ctx, NULL, cb_point_ctor);
    JSObjectSetProperty(ctx, global, ctorName, ctor, kJSPropertyAttributeNone, NULL);

    bool isFn = JSObjectIsFunction(ctx, fn);
    bool isCtor = JSObjectIsConstructor(ctx, ctor);

    JSStringRef sc = JSStringCreateWithUTF8CString("const p = new Point(3, 4); mulAdd(p.x, p.y, 10);");
    JSValueRef r = JSEvaluateScript(ctx, sc, NULL, NULL, 1, NULL);
    double rval = r ? JSValueToNumber(ctx, r, NULL) : -1.0;

    JSStringRelease(sc);
    JSStringRelease(fnName);
    JSStringRelease(ctorName);
    JSGlobalContextRelease(ctx);

    if (isFn && isCtor && rval == 22.0) {
        check_pass("C_CALLBACK_CTOR", "isFn=1 isCtor=1 mulAdd=22");
    } else {
        char msg[128];
        snprintf(msg, sizeof(msg), "isFn=%d isCtor=%d rval=%.1f", isFn, isCtor, rval);
        check_fail("C_CALLBACK_CTOR", msg);
    }
}

static void test_c_typed_arrays(void) {
    g_abDeallocCalled = 0;
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    JSObjectRef global = JSContextGetGlobalObject(ctx);
    JSValueRef exc = NULL;

    /* 1. Uint8Array created from C, mutated in JS, read back in C */
    JSObjectRef u8 = JSObjectMakeTypedArray(ctx, kJSTypedArrayTypeUint8Array, 16, &exc);
    JSTypedArrayType tU8 = JSValueGetTypedArrayType(ctx, u8, &exc);
    size_t u8Len = JSObjectGetTypedArrayLength(ctx, u8, &exc);
    size_t u8ByteLen = JSObjectGetTypedArrayByteLength(ctx, u8, &exc);
    uint8_t *u8Ptr = (uint8_t *)JSObjectGetTypedArrayBytesPtr(ctx, u8, &exc);
    for (size_t i = 0; i < 16; i++) u8Ptr[i] = (uint8_t)(i * 3 + 1);

    JSStringRef ku8 = JSStringCreateWithUTF8CString("u8");
    JSObjectSetProperty(ctx, global, ku8, u8, kJSPropertyAttributeNone, &exc);
    JSStringRef sc1 = JSStringCreateWithUTF8CString("for (let i = 0; i < u8.length; i++) u8[i] = (u8[i] ^ 0x5A) & 0xFF;");
    JSEvaluateScript(ctx, sc1, NULL, NULL, 1, &exc);
    JSStringRelease(sc1);
    JSStringRelease(ku8);
    uint32_t u8Crc = crc32_buf(u8Ptr, 16);

    /* 2. Float32Array no-copy */
    float *fbuf = (float *)calloc(4, sizeof(float));
    fbuf[0] = 1.5f; fbuf[1] = 2.5f; fbuf[2] = 3.5f; fbuf[3] = 4.5f;
    JSObjectRef f32 = JSObjectMakeTypedArrayWithBytesNoCopy(ctx, kJSTypedArrayTypeFloat32Array,
                                                            fbuf, 4 * sizeof(float), ab_dealloc, NULL, &exc);
    JSTypedArrayType tF32 = JSValueGetTypedArrayType(ctx, f32, &exc);
    JSStringRef kf32 = JSStringCreateWithUTF8CString("f32");
    JSObjectSetProperty(ctx, global, kf32, f32, kJSPropertyAttributeNone, &exc);
    JSStringRef sc2 = JSStringCreateWithUTF8CString("f32[0] + f32[1] + f32[2] + f32[3];");
    JSValueRef fsumV = JSEvaluateScript(ctx, sc2, NULL, NULL, 1, &exc);
    double fsum = fsumV ? JSValueToNumber(ctx, fsumV, NULL) : -1.0;
    JSStringRelease(sc2);
    JSStringRelease(kf32);

    JSGlobalContextRelease(ctx);

    if (tU8 == kJSTypedArrayTypeUint8Array && u8Len == 16 && u8ByteLen == 16 &&
        tF32 == kJSTypedArrayTypeFloat32Array && fabs(fsum - 12.0) < 1e-6 && g_abDeallocCalled == 1) {
        char msg[128];
        snprintf(msg, sizeof(msg), "u8Len=16 f32Sum=12.0 dealloc=1 crc=0x%08x", u8Crc);
        check_pass("C_TYPED_ARRAYS", msg);
    } else {
        char msg[160];
        snprintf(msg, sizeof(msg), "tU8=%d len=%zu fsum=%.2f dealloc=%d", (int)tU8, u8Len, fsum, g_abDeallocCalled);
        check_fail("C_TYPED_ARRAYS", msg);
    }
}

static void test_objc_context_eval_exc(void) {
    @autoreleasepool {
        JSVirtualMachine *vm = [[JSVirtualMachine alloc] init];
        JSContext *ctx1 = [[JSContext alloc] initWithVirtualMachine:vm];
        JSContext *ctx2 = [[JSContext alloc] initWithVirtualMachine:vm];
        __block NSString *caught = nil;
        ctx1.exceptionHandler = ^(JSContext *c, JSValue *e) {
            c.exception = e;
            caught = [e toString];
        };

        NSURL *url = [NSURL URLWithString:@"https://eden.local/test.js"];
        JSValue *ok = [ctx1 evaluateScript:@"21 * 2" withSourceURL:url];
        [ctx1 evaluateScript:@"throw new Error('boom-42');" withSourceURL:url];

        JSContext *wrapped = [JSContext contextWithJSGlobalContextRef:ctx1.JSGlobalContextRef];
        JSValue *ok2 = [ctx2 evaluateScript:@"'vm-shared'"];

        if (ok.toInt32 == 42 && caught && [caught containsString:@"boom-42"] &&
            wrapped == ctx1 && [ok2.toString isEqualToString:@"vm-shared"]) {
            check_pass("OBJC_CONTEXT_EVAL_EXC", "val=42 caught=boom-42 vmShared=1");
        } else {
            char msg[160];
            snprintf(msg, sizeof(msg), "val=%d caught=%s wrappedEq=%d",
                     ok.toInt32, caught ? caught.UTF8String : "(null)", wrapped == ctx1);
            check_fail("OBJC_CONTEXT_EVAL_EXC", msg);
        }
    }
}

static void test_objc_jsvalue_roundtrip(void) {
    @autoreleasepool {
        JSContext *ctx = [[JSContext alloc] init];
        ctx[@"str"] = @"hello-eden";
        ctx[@"num"] = @3.5;
        ctx[@"flag"] = @YES;
        ctx[@"arr"] = @[@10, @20, @"thirty"];
        ctx[@"dict"] = @{ @"k": @"v", @"n": @7 };

        JSValue *vStr  = ctx[@"str"];
        JSValue *vNum  = ctx[@"num"];
        JSValue *vFlag = ctx[@"flag"];
        JSValue *vArr  = ctx[@"arr"];
        JSValue *vDict = ctx[@"dict"];

        NSArray *rtArr = [vArr toArray];
        NSDictionary *rtDict = [vDict toDictionary];
        JSValue *vElem = vArr[2];

        JSValue *fn = [ctx evaluateScript:@"(function(a, b) { return a + b; })"];
        JSValue *callRes = [fn callWithArguments:@[@17, @25]];

        JSValue *obj = [ctx evaluateScript:@"({ base: 100, add(x) { return this.base + x; } })"];
        JSValue *invRes = [obj invokeMethod:@"add" withArguments:@[@23]];

        JSManagedValue *mv = [JSManagedValue managedValueWithValue:vStr];

        BOOL ok = vStr.isString && [vStr.toString isEqualToString:@"hello-eden"] &&
                  vNum.isNumber && fabs(vNum.toDouble - 3.5) < 1e-9 &&
                  vFlag.isBoolean && vFlag.toBool == YES &&
                  vArr.isArray && rtArr.count == 3 && [vElem.toString isEqualToString:@"thirty"] &&
                  vDict.isObject && [rtDict[@"k"] isEqualToString:@"v"] && [rtDict[@"n"] intValue] == 7 &&
                  callRes.toInt32 == 42 && invRes.toInt32 == 123 &&
                  [mv.value.toString isEqualToString:@"hello-eden"];

        if (ok) {
            check_pass("OBJC_JSVALUE_ROUNDTRIP", "str=ok num=3.5 flag=1 arr=3 dict=ok call=42 inv=123 mv=ok");
        } else {
            check_fail("OBJC_JSVALUE_ROUNDTRIP", "roundtrip mismatch");
        }
    }
}

static void test_objc_block_bridge(void) {
    @autoreleasepool {
        JSContext *ctx = [[JSContext alloc] init];
        ctx[@"add"] = ^int(int a, int b) {
            return a + b;
        };
        ctx[@"concat3"] = ^NSString *(NSString *a, NSString *b, NSString *c) {
            return [NSString stringWithFormat:@"%@-%@-%@", a, b, c];
        };
        ctx[@"scale"] = ^double(double x, double k) {
            return x * k;
        };
        ctx[@"sumAll"] = ^int(void) {
            NSArray *args = [JSContext currentArguments];
            int total = 0;
            for (JSValue *v in args) total += [v toInt32];
            return total;
        };

        int rAdd = [[ctx evaluateScript:@"add(19, 23)"] toInt32];
        NSString *rCat = [[ctx evaluateScript:@"concat3('a', 'b', 'c')"] toString];
        double rScale = [[ctx evaluateScript:@"scale(2.5, 4.0)"] toDouble];
        int rVar = [[ctx evaluateScript:@"sumAll(1, 2, 3, 4, 5)"] toInt32];

        if (rAdd == 42 && [rCat isEqualToString:@"a-b-c"] &&
            fabs(rScale - 10.0) < 1e-9 && rVar == 15) {
            check_pass("OBJC_BLOCK_BRIDGE", "add=42 concat3=a-b-c scale=10.0 sumAll=15");
        } else {
            char msg[160];
            snprintf(msg, sizeof(msg), "add=%d cat=%s scale=%.2f var=%d",
                     rAdd, rCat ? rCat.UTF8String : "(null)", rScale, rVar);
            check_fail("OBJC_BLOCK_BRIDGE", msg);
        }
    }
}

static void test_objc_jsexport_bridge(void) {
    @autoreleasepool {
        JSContext *ctx = [[JSContext alloc] init];
        EdenCalc *calc = [[EdenCalc alloc] initWithLabel:@"core"];
        ctx[@"calc"] = calc;

        JSValue *r = [ctx evaluateScript:
            @"calc.accumulator = 5;"
             "calc.add(7);"
             "const m = calc.multiplyBy(3, 4);"
             "calc.summaryWithPrefix('res') + '|' + m + '|' + calc.label;"];
        NSString *out = [r toString];
        id rtObj = [ctx[@"calc"] toObject];

        if ([out isEqualToString:@"res:core=24.0|12|core"] &&
            fabs(calc.accumulator - 24.0) < 1e-9 && rtObj == calc) {
            check_pass("OBJC_JSEXPORT_BRIDGE", "out=res:core=24.0|12|core acc=24.0 identity=1");
        } else {
            char msg[160];
            snprintf(msg, sizeof(msg), "out=%s acc=%.1f id=%d",
                     out ? out.UTF8String : "(null)", calc.accumulator, rtObj == calc);
            check_fail("OBJC_JSEXPORT_BRIDGE", msg);
        }
    }
}

int main(void) {
    @autoreleasepool {
        test_c_context_eval();
        test_c_es2023_features();
        test_c_custom_class();
        test_c_callback_ctor();
        test_c_typed_arrays();
        test_objc_context_eval_exc();
        test_objc_jsvalue_roundtrip();
        test_objc_block_bridge();
        test_objc_jsexport_bridge();
    }
    printf("HB_L4_JAVASCRIPTCORE_PROBE_DONE fails=%d\n", g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
