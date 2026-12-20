/* SPDX-License-Identifier: MPL-2.0 */
#import "JavaScriptCore.h"

#import <CoreFoundation/CoreFoundation.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import <pthread.h>
#import <stdlib.h>
#import <string.h>

NSString *const JSPropertyDescriptorWritableKey     = @"writable";
NSString *const JSPropertyDescriptorEnumerableKey   = @"enumerable";
NSString *const JSPropertyDescriptorConfigurableKey = @"configurable";
NSString *const JSPropertyDescriptorValueKey        = @"value";
NSString *const JSPropertyDescriptorGetKey          = @"get";
NSString *const JSPropertyDescriptorSetKey          = @"set";

/* =========================================================================
 * Thread-Local Call Frame Stack (currentContext / currentThis / currentArguments)
 * ========================================================================= */

typedef struct JSCCallFrame {
    __unsafe_unretained JSContext *context;
    __unsafe_unretained JSValue *callee;
    __unsafe_unretained JSValue *thisVal;
    __unsafe_unretained NSArray *arguments;
    struct JSCCallFrame *prev;
} JSCCallFrame;

static _Thread_local JSCCallFrame *t_jscCallStack = NULL;

/* =========================================================================
 * Global Context Wrapper Registry (JSGlobalContextRef -> JSContext *)
 * ========================================================================= */

static pthread_mutex_t g_ctxMapLock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableDictionaryRef g_ctxMap = NULL;

static void jsc_register_context(JSGlobalContextRef ref, JSContext *ctx) {
    pthread_mutex_lock(&g_ctxMapLock);
    if (!g_ctxMap) {
        g_ctxMap = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, NULL);
    }
    CFDictionarySetValue(g_ctxMap, ref, (__bridge const void *)ctx);
    pthread_mutex_unlock(&g_ctxMapLock);
}

static void jsc_unregister_context(JSGlobalContextRef ref, JSContext *ctx) {
    pthread_mutex_lock(&g_ctxMapLock);
    if (g_ctxMap) {
        const void *cur = CFDictionaryGetValue(g_ctxMap, ref);
        if (cur == (__bridge const void *)ctx) {
            CFDictionaryRemoveValue(g_ctxMap, ref);
        }
    }
    pthread_mutex_unlock(&g_ctxMapLock);
}

static JSContext *jsc_lookup_context(JSGlobalContextRef ref) {
    if (!ref) return nil;
    pthread_mutex_lock(&g_ctxMapLock);
    JSContext *found = nil;
    if (g_ctxMap) {
        const void *p = CFDictionaryGetValue(g_ctxMap, ref);
        if (p) found = (__bridge JSContext *)p;
    }
    pthread_mutex_unlock(&g_ctxMapLock);
    return found;
}

/* =========================================================================
 * Private Extensions
 * ========================================================================= */

@interface JSVirtualMachine () {
    JSContextGroupRef _group;
    NSMutableDictionary *_managedRefs;
    pthread_mutex_t _lock;
}
@property (readonly) JSContextGroupRef group;
@end

@interface JSContext () {
    JSGlobalContextRef _ctx;
    JSVirtualMachine *_virtualMachine;
    JSValue *_exception;
    void (^_exceptionHandler)(JSContext *, JSValue *);
    NSString *_name;
    BOOL _inspectable;
}
- (void)_notifyExceptionRef:(JSValueRef)excRef;
@end

@interface JSValue () {
    JSContext *_context;
    JSValueRef _value;
}
@end

/* =========================================================================
 * ObjC Type Encoding & Block ABI Helpers
 * ========================================================================= */

enum {
    JSC_BLOCK_HAS_COPY_DISPOSE = (1 << 25),
    JSC_BLOCK_HAS_SIGNATURE    = (1 << 30),
};

struct JSCBlockDescriptor1 {
    unsigned long reserved;
    unsigned long size;
};

struct JSCBlockDescriptor2 {
    void (*copy)(void *dst, const void *src);
    void (*dispose)(const void *src);
};

struct JSCBlockDescriptor3 {
    const char *signature;
    const char *layout;
};

struct JSCBlockLiteral {
    void *isa;
    int flags;
    int reserved;
    void *invoke;
    struct JSCBlockDescriptor1 *descriptor;
};

typedef enum {
    JSC_ARG_VOID = 0,
    JSC_ARG_OBJ,
    JSC_ARG_JSVALUE,
    JSC_ARG_BOOL,
    JSC_ARG_INT32,
    JSC_ARG_UINT32,
    JSC_ARG_INT64,
    JSC_ARG_UINT64,
    JSC_ARG_FLOAT,
    JSC_ARG_DOUBLE,
} JSCArgKind;

typedef struct {
    JSCArgKind retKind;
    int argCount;
    JSCArgKind argKinds[8];
} JSCSigInfo;

static const char *jsc_skip_qualifiers(const char *p) {
    while (*p == 'r' || *p == 'n' || *p == 'N' || *p == 'o' || *p == 'O' || *p == 'R' || *p == 'V') {
        p++;
    }
    return p;
}

static const char *jsc_parse_one_type(const char *p, JSCArgKind *outKind) {
    p = jsc_skip_qualifiers(p);
    if (!*p) {
        *outKind = JSC_ARG_VOID;
        return p;
    }
    char c = *p++;
    switch (c) {
        case 'v': *outKind = JSC_ARG_VOID; break;
        case '@': {
            *outKind = JSC_ARG_OBJ;
            if (*p == '?') {
                p++;
            } else if (*p == '"') {
                const char *start = p + 1;
                p++;
                while (*p && *p != '"') p++;
                size_t len = (size_t)(p - start);
                if (len == 7 && strncmp(start, "JSValue", 7) == 0) {
                    *outKind = JSC_ARG_JSVALUE;
                }
                if (*p == '"') p++;
            }
            break;
        }
        case 'B':
        case 'c': *outKind = JSC_ARG_BOOL; break;
        case 's':
        case 'i': *outKind = JSC_ARG_INT32; break;
        case 'S':
        case 'I':
        case 'C': *outKind = JSC_ARG_UINT32; break;
        case 'l':
        case 'q': *outKind = JSC_ARG_INT64; break;
        case 'L':
        case 'Q': *outKind = JSC_ARG_UINT64; break;
        case 'f': *outKind = JSC_ARG_FLOAT; break;
        case 'd': *outKind = JSC_ARG_DOUBLE; break;
        case ':':
        case '#':
        case '*': *outKind = JSC_ARG_INT64; break;
        case '^': {
            JSCArgKind dummy;
            p = jsc_parse_one_type(p, &dummy);
            *outKind = JSC_ARG_INT64;
            break;
        }
        case '{': {
            int depth = 1;
            while (*p && depth > 0) {
                if (*p == '{') depth++;
                else if (*p == '}') depth--;
                p++;
            }
            *outKind = JSC_ARG_INT64;
            break;
        }
        default:
            *outKind = JSC_ARG_INT64;
            break;
    }
    while (*p >= '0' && *p <= '9') p++;
    return p;
}

static bool jsc_parse_signature(const char *sig, int skipArgs, JSCSigInfo *info) {
    memset(info, 0, sizeof(*info));
    if (!sig || !*sig) return false;
    const char *p = jsc_parse_one_type(sig, &info->retKind);
    int idx = 0;
    while (*p) {
        JSCArgKind k = JSC_ARG_VOID;
        const char *next = jsc_parse_one_type(p, &k);
        if (next == p) break;
        p = next;
        if (idx >= skipArgs) {
            int ai = idx - skipArgs;
            if (ai < 8) {
                info->argKinds[ai] = k;
                info->argCount = ai + 1;
            }
        }
        idx++;
    }
    return true;
}

static const char *jsc_block_signature(id blockObj) {
    struct JSCBlockLiteral *blk = (__bridge struct JSCBlockLiteral *)blockObj;
    if (!blk || !(blk->flags & JSC_BLOCK_HAS_SIGNATURE)) return NULL;
    uint8_t *desc = (uint8_t *)blk->descriptor;
    desc += sizeof(struct JSCBlockDescriptor1);
    if (blk->flags & JSC_BLOCK_HAS_COPY_DISPOSE) {
        desc += sizeof(struct JSCBlockDescriptor2);
    }
    struct JSCBlockDescriptor3 *d3 = (struct JSCBlockDescriptor3 *)desc;
    return d3->signature;
}

static bool jsc_is_block(id obj) {
    if (!obj) return false;
    Class blkClass = NSClassFromString(@"NSBlock");
    return blkClass && [obj isKindOfClass:blkClass];
}

/* =========================================================================
 * Generic 0-4 Arg Invoker (handles GPR int/obj + FPR double/float on arm64 & x86_64)
 * ========================================================================= */

typedef union {
    intptr_t i;
    double d;
    float f;
    void *p;
} JSCArgSlot;

static JSCArgSlot jsc_marshal_js_arg(JSContext *ctx, JSValue *val, JSCArgKind kind, NSMutableArray *retainPool) {
    JSCArgSlot s;
    memset(&s, 0, sizeof(s));
    if (!val) val = [JSValue valueWithUndefinedInContext:ctx];
    switch (kind) {
        case JSC_ARG_JSVALUE:
            [retainPool addObject:val];
            s.p = (__bridge void *)val;
            break;
        case JSC_ARG_OBJ: {
            id o = [val toObject];
            if (o) [retainPool addObject:o];
            s.p = (__bridge void *)o;
            break;
        }
        case JSC_ARG_BOOL:   s.i = [val toBool] ? 1 : 0; break;
        case JSC_ARG_INT32:  s.i = (intptr_t)[val toInt32]; break;
        case JSC_ARG_UINT32: s.i = (intptr_t)(uintptr_t)[val toUInt32]; break;
        case JSC_ARG_INT64:  s.i = (intptr_t)[val toInt64]; break;
        case JSC_ARG_UINT64: s.i = (intptr_t)(uintptr_t)[val toUInt64]; break;
        case JSC_ARG_FLOAT:  s.f = (float)[val toDouble]; break;
        case JSC_ARG_DOUBLE: s.d = [val toDouble]; break;
        default: break;
    }
    return s;
}

static JSValueRef jsc_marshal_objc_return(JSContext *ctx, JSCArgKind retKind, JSCArgSlot ret) {
    JSContextRef cref = ctx.JSGlobalContextRef;
    switch (retKind) {
        case JSC_ARG_VOID:   return JSValueMakeUndefined(cref);
        case JSC_ARG_BOOL:   return JSValueMakeBoolean(cref, ret.i != 0);
        case JSC_ARG_INT32:  return JSValueMakeNumber(cref, (double)(int32_t)ret.i);
        case JSC_ARG_UINT32: return JSValueMakeNumber(cref, (double)(uint32_t)ret.i);
        case JSC_ARG_INT64:  return JSValueMakeNumber(cref, (double)(int64_t)ret.i);
        case JSC_ARG_UINT64: return JSValueMakeNumber(cref, (double)(uint64_t)ret.i);
        case JSC_ARG_FLOAT:  return JSValueMakeNumber(cref, (double)ret.f);
        case JSC_ARG_DOUBLE: return JSValueMakeNumber(cref, ret.d);
        case JSC_ARG_OBJ:
        case JSC_ARG_JSVALUE: {
            id obj = (__bridge id)ret.p;
            JSValue *v = [JSValue valueWithObject:obj inContext:ctx];
            return v ? v.JSValueRef : JSValueMakeUndefined(cref);
        }
    }
    return JSValueMakeUndefined(cref);
}

/* Dispatch a C function pointer (block->invoke or objc_msgSend) with 0..4 user args.
 * If hasSel is true, passes (target, sel, args...); otherwise (target, args...). */
static JSCArgSlot jsc_invoke_fn(void *fn, void *target, SEL sel, bool hasSel,
                                const JSCSigInfo *sig, const JSCArgSlot *args) {
    JSCArgSlot ret;
    memset(&ret, 0, sizeof(ret));

    bool anyFloat = false;
    bool allDouble = true;
    for (int i = 0; i < sig->argCount; i++) {
        if (sig->argKinds[i] == JSC_ARG_DOUBLE || sig->argKinds[i] == JSC_ARG_FLOAT) {
            anyFloat = true;
        } else {
            allDouble = false;
        }
    }
    bool retIsDouble = (sig->retKind == JSC_ARG_DOUBLE);
    bool retIsFloat  = (sig->retKind == JSC_ARG_FLOAT);
    bool retIsVoid   = (sig->retKind == JSC_ARG_VOID);

    if (!anyFloat) {
        intptr_t a0 = sig->argCount > 0 ? args[0].i : 0;
        intptr_t a1 = sig->argCount > 1 ? args[1].i : 0;
        intptr_t a2 = sig->argCount > 2 ? args[2].i : 0;
        intptr_t a3 = sig->argCount > 3 ? args[3].i : 0;

        if (!hasSel) {
            if (retIsVoid) {
                switch (sig->argCount) {
                    case 0: ((void (*)(void *))fn)(target); break;
                    case 1: ((void (*)(void *, intptr_t))fn)(target, a0); break;
                    case 2: ((void (*)(void *, intptr_t, intptr_t))fn)(target, a0, a1); break;
                    case 3: ((void (*)(void *, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2); break;
                    default: ((void (*)(void *, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2, a3); break;
                }
            } else if (retIsDouble) {
                switch (sig->argCount) {
                    case 0: ret.d = ((double (*)(void *))fn)(target); break;
                    case 1: ret.d = ((double (*)(void *, intptr_t))fn)(target, a0); break;
                    case 2: ret.d = ((double (*)(void *, intptr_t, intptr_t))fn)(target, a0, a1); break;
                    case 3: ret.d = ((double (*)(void *, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2); break;
                    default: ret.d = ((double (*)(void *, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2, a3); break;
                }
            } else if (retIsFloat) {
                switch (sig->argCount) {
                    case 0: ret.f = ((float (*)(void *))fn)(target); break;
                    case 1: ret.f = ((float (*)(void *, intptr_t))fn)(target, a0); break;
                    case 2: ret.f = ((float (*)(void *, intptr_t, intptr_t))fn)(target, a0, a1); break;
                    case 3: ret.f = ((float (*)(void *, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2); break;
                    default: ret.f = ((float (*)(void *, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2, a3); break;
                }
            } else {
                switch (sig->argCount) {
                    case 0: ret.i = ((intptr_t (*)(void *))fn)(target); break;
                    case 1: ret.i = ((intptr_t (*)(void *, intptr_t))fn)(target, a0); break;
                    case 2: ret.i = ((intptr_t (*)(void *, intptr_t, intptr_t))fn)(target, a0, a1); break;
                    case 3: ret.i = ((intptr_t (*)(void *, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2); break;
                    default: ret.i = ((intptr_t (*)(void *, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, a0, a1, a2, a3); break;
                }
            }
        } else {
            if (retIsVoid) {
                switch (sig->argCount) {
                    case 0: ((void (*)(void *, SEL))fn)(target, sel); break;
                    case 1: ((void (*)(void *, SEL, intptr_t))fn)(target, sel, a0); break;
                    case 2: ((void (*)(void *, SEL, intptr_t, intptr_t))fn)(target, sel, a0, a1); break;
                    case 3: ((void (*)(void *, SEL, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2); break;
                    default: ((void (*)(void *, SEL, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2, a3); break;
                }
            } else if (retIsDouble) {
                switch (sig->argCount) {
                    case 0: ret.d = ((double (*)(void *, SEL))fn)(target, sel); break;
                    case 1: ret.d = ((double (*)(void *, SEL, intptr_t))fn)(target, sel, a0); break;
                    case 2: ret.d = ((double (*)(void *, SEL, intptr_t, intptr_t))fn)(target, sel, a0, a1); break;
                    case 3: ret.d = ((double (*)(void *, SEL, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2); break;
                    default: ret.d = ((double (*)(void *, SEL, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2, a3); break;
                }
            } else if (retIsFloat) {
                switch (sig->argCount) {
                    case 0: ret.f = ((float (*)(void *, SEL))fn)(target, sel); break;
                    case 1: ret.f = ((float (*)(void *, SEL, intptr_t))fn)(target, sel, a0); break;
                    case 2: ret.f = ((float (*)(void *, SEL, intptr_t, intptr_t))fn)(target, sel, a0, a1); break;
                    case 3: ret.f = ((float (*)(void *, SEL, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2); break;
                    default: ret.f = ((float (*)(void *, SEL, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2, a3); break;
                }
            } else {
                switch (sig->argCount) {
                    case 0: ret.i = ((intptr_t (*)(void *, SEL))fn)(target, sel); break;
                    case 1: ret.i = ((intptr_t (*)(void *, SEL, intptr_t))fn)(target, sel, a0); break;
                    case 2: ret.i = ((intptr_t (*)(void *, SEL, intptr_t, intptr_t))fn)(target, sel, a0, a1); break;
                    case 3: ret.i = ((intptr_t (*)(void *, SEL, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2); break;
                    default: ret.i = ((intptr_t (*)(void *, SEL, intptr_t, intptr_t, intptr_t, intptr_t))fn)(target, sel, a0, a1, a2, a3); break;
                }
            }
        }
        return ret;
    }

    if (allDouble) {
        double d0 = sig->argCount > 0 ? (sig->argKinds[0] == JSC_ARG_FLOAT ? (double)args[0].f : args[0].d) : 0.0;
        double d1 = sig->argCount > 1 ? (sig->argKinds[1] == JSC_ARG_FLOAT ? (double)args[1].f : args[1].d) : 0.0;
        double d2 = sig->argCount > 2 ? (sig->argKinds[2] == JSC_ARG_FLOAT ? (double)args[2].f : args[2].d) : 0.0;
        double d3 = sig->argCount > 3 ? (sig->argKinds[3] == JSC_ARG_FLOAT ? (double)args[3].f : args[3].d) : 0.0;

        if (!hasSel) {
            if (retIsVoid) {
                switch (sig->argCount) {
                    case 1: ((void (*)(void *, double))fn)(target, d0); break;
                    case 2: ((void (*)(void *, double, double))fn)(target, d0, d1); break;
                    case 3: ((void (*)(void *, double, double, double))fn)(target, d0, d1, d2); break;
                    default: ((void (*)(void *, double, double, double, double))fn)(target, d0, d1, d2, d3); break;
                }
            } else if (retIsDouble) {
                switch (sig->argCount) {
                    case 1: ret.d = ((double (*)(void *, double))fn)(target, d0); break;
                    case 2: ret.d = ((double (*)(void *, double, double))fn)(target, d0, d1); break;
                    case 3: ret.d = ((double (*)(void *, double, double, double))fn)(target, d0, d1, d2); break;
                    default: ret.d = ((double (*)(void *, double, double, double, double))fn)(target, d0, d1, d2, d3); break;
                }
            } else {
                switch (sig->argCount) {
                    case 1: ret.i = ((intptr_t (*)(void *, double))fn)(target, d0); break;
                    case 2: ret.i = ((intptr_t (*)(void *, double, double))fn)(target, d0, d1); break;
                    case 3: ret.i = ((intptr_t (*)(void *, double, double, double))fn)(target, d0, d1, d2); break;
                    default: ret.i = ((intptr_t (*)(void *, double, double, double, double))fn)(target, d0, d1, d2, d3); break;
                }
            }
        } else {
            if (retIsVoid) {
                switch (sig->argCount) {
                    case 1: ((void (*)(void *, SEL, double))fn)(target, sel, d0); break;
                    case 2: ((void (*)(void *, SEL, double, double))fn)(target, sel, d0, d1); break;
                    case 3: ((void (*)(void *, SEL, double, double, double))fn)(target, sel, d0, d1, d2); break;
                    default: ((void (*)(void *, SEL, double, double, double, double))fn)(target, sel, d0, d1, d2, d3); break;
                }
            } else if (retIsDouble) {
                switch (sig->argCount) {
                    case 1: ret.d = ((double (*)(void *, SEL, double))fn)(target, sel, d0); break;
                    case 2: ret.d = ((double (*)(void *, SEL, double, double))fn)(target, sel, d0, d1); break;
                    case 3: ret.d = ((double (*)(void *, SEL, double, double, double))fn)(target, sel, d0, d1, d2); break;
                    default: ret.d = ((double (*)(void *, SEL, double, double, double, double))fn)(target, sel, d0, d1, d2, d3); break;
                }
            } else {
                switch (sig->argCount) {
                    case 1: ret.i = ((intptr_t (*)(void *, SEL, double))fn)(target, sel, d0); break;
                    case 2: ret.i = ((intptr_t (*)(void *, SEL, double, double))fn)(target, sel, d0, d1); break;
                    case 3: ret.i = ((intptr_t (*)(void *, SEL, double, double, double))fn)(target, sel, d0, d1, d2); break;
                    default: ret.i = ((intptr_t (*)(void *, SEL, double, double, double, double))fn)(target, sel, d0, d1, d2, d3); break;
                }
            }
        }
        return ret;
    }

    /* Mixed GPR + FPR (e.g. (id, double) or (double, id)) — handle common 2-arg mixed shapes */
    if (sig->argCount == 2) {
        bool f0 = (sig->argKinds[0] == JSC_ARG_DOUBLE || sig->argKinds[0] == JSC_ARG_FLOAT);
        if (!f0) {
            if (!hasSel) {
                if (retIsDouble) ret.d = ((double (*)(void *, intptr_t, double))fn)(target, args[0].i, args[1].d);
                else if (retIsVoid) ((void (*)(void *, intptr_t, double))fn)(target, args[0].i, args[1].d);
                else ret.i = ((intptr_t (*)(void *, intptr_t, double))fn)(target, args[0].i, args[1].d);
            } else {
                if (retIsDouble) ret.d = ((double (*)(void *, SEL, intptr_t, double))fn)(target, sel, args[0].i, args[1].d);
                else if (retIsVoid) ((void (*)(void *, SEL, intptr_t, double))fn)(target, sel, args[0].i, args[1].d);
                else ret.i = ((intptr_t (*)(void *, SEL, intptr_t, double))fn)(target, sel, args[0].i, args[1].d);
            }
        } else {
            if (!hasSel) {
                if (retIsDouble) ret.d = ((double (*)(void *, double, intptr_t))fn)(target, args[0].d, args[1].i);
                else if (retIsVoid) ((void (*)(void *, double, intptr_t))fn)(target, args[0].d, args[1].i);
                else ret.i = ((intptr_t (*)(void *, double, intptr_t))fn)(target, args[0].d, args[1].i);
            } else {
                if (retIsDouble) ret.d = ((double (*)(void *, SEL, double, intptr_t))fn)(target, sel, args[0].d, args[1].i);
                else if (retIsVoid) ((void (*)(void *, SEL, double, intptr_t))fn)(target, sel, args[0].d, args[1].i);
                else ret.i = ((intptr_t (*)(void *, SEL, double, intptr_t))fn)(target, sel, args[0].d, args[1].i);
            }
        }
    }
    return ret;
}

/* =========================================================================
 * Upstream JSC C API Callable Object & Accessor Helpers
 * ========================================================================= */

typedef struct {
    JSObjectCallAsFunctionCallback callback;
    void *userData;
    void (*finalizer)(void *);
} JSCCallbackFnBox;

static JSClassRef g_jsCallbackFnClass = NULL;
static pthread_once_t g_jsCallbackFnOnce = PTHREAD_ONCE_INIT;

static JSValueRef jsc_callback_fn_call(JSContextRef ctx, JSObjectRef function, JSObjectRef thisObject,
                                       size_t argumentCount, const JSValueRef arguments[], JSValueRef *exception) {
    JSCCallbackFnBox *box = (JSCCallbackFnBox *)JSObjectGetPrivate(function);
    if (!box || !box->callback) return JSValueMakeUndefined(ctx);
    return box->callback(ctx, function, thisObject, argumentCount, arguments, exception);
}

static void jsc_callback_fn_finalize(JSObjectRef object) {
    JSCCallbackFnBox *box = (JSCCallbackFnBox *)JSObjectGetPrivate(object);
    if (!box) return;
    if (box->finalizer) box->finalizer(box->userData);
    free(box);
}

static void jsc_init_callback_fn_class(void) {
    JSClassDefinition def = kJSClassDefinitionEmpty;
    def.className = "Function";
    def.callAsFunction = jsc_callback_fn_call;
    def.finalize = jsc_callback_fn_finalize;
    g_jsCallbackFnClass = JSClassCreate(&def);
}

static JSClassRef jsc_get_callback_fn_class(void) {
    pthread_once(&g_jsCallbackFnOnce, jsc_init_callback_fn_class);
    return g_jsCallbackFnClass;
}

static JSObjectRef jsc_make_callback_function(JSContextRef ctx, const char *name,
                                              JSObjectCallAsFunctionCallback cb,
                                              void *userData, void (*finalizer)(void *)) {
    JSCCallbackFnBox *box = (JSCCallbackFnBox *)calloc(1, sizeof(*box));
    box->callback = cb;
    box->userData = userData;
    box->finalizer = finalizer;
    JSObjectRef fn = JSObjectMake(ctx, jsc_get_callback_fn_class(), box);
    JSObjectRef global = JSContextGetGlobalObject(ctx);
    JSStringRef fnStr = JSStringCreateWithUTF8CString("Function");
    JSValueRef fnCtor = JSObjectGetProperty(ctx, global, fnStr, NULL);
    JSStringRelease(fnStr);
    if (fnCtor && JSValueIsObject(ctx, fnCtor)) {
        JSStringRef protoStr = JSStringCreateWithUTF8CString("prototype");
        JSValueRef fnProto = JSObjectGetProperty(ctx, (JSObjectRef)(uintptr_t)fnCtor, protoStr, NULL);
        JSStringRelease(protoStr);
        if (fnProto && JSValueIsObject(ctx, fnProto)) {
            JSObjectSetPrototype(ctx, fn, fnProto);
        }
    }
    if (name) {
        JSStringRef nameKey = JSStringCreateWithUTF8CString("name");
        JSStringRef nameVal = JSStringCreateWithUTF8CString(name);
        JSObjectSetProperty(ctx, fn, nameKey, JSValueMakeString(ctx, nameVal),
                            kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontEnum, NULL);
        JSStringRelease(nameVal);
        JSStringRelease(nameKey);
    }
    return fn;
}

static void *jsc_function_get_user_data(JSObjectRef function) {
    JSCCallbackFnBox *box = (JSCCallbackFnBox *)JSObjectGetPrivate(function);
    return box ? box->userData : NULL;
}

static void jsc_define_accessor_property(JSContextRef ctx, JSObjectRef obj, const char *name,
                                         JSObjectRef getter, JSObjectRef setter) {
    JSObjectRef global = JSContextGetGlobalObject(ctx);
    JSStringRef objStr = JSStringCreateWithUTF8CString("Object");
    JSValueRef objCtor = JSObjectGetProperty(ctx, global, objStr, NULL);
    JSStringRelease(objStr);
    if (!objCtor || !JSValueIsObject(ctx, objCtor)) return;

    JSStringRef defStr = JSStringCreateWithUTF8CString("defineProperty");
    JSValueRef defFn = JSObjectGetProperty(ctx, (JSObjectRef)(uintptr_t)objCtor, defStr, NULL);
    JSStringRelease(defStr);
    if (!defFn || !JSValueIsObject(ctx, defFn)) return;

    JSObjectRef desc = JSObjectMake(ctx, NULL, NULL);
    JSStringRef enumKey = JSStringCreateWithUTF8CString("enumerable");
    JSStringRef confKey = JSStringCreateWithUTF8CString("configurable");
    JSObjectSetProperty(ctx, desc, enumKey, JSValueMakeBoolean(ctx, true), kJSPropertyAttributeNone, NULL);
    JSObjectSetProperty(ctx, desc, confKey, JSValueMakeBoolean(ctx, true), kJSPropertyAttributeNone, NULL);
    JSStringRelease(enumKey);
    JSStringRelease(confKey);

    if (getter) {
        JSStringRef getKey = JSStringCreateWithUTF8CString("get");
        JSObjectSetProperty(ctx, desc, getKey, getter, kJSPropertyAttributeNone, NULL);
        JSStringRelease(getKey);
    }
    if (setter) {
        JSStringRef setKey = JSStringCreateWithUTF8CString("set");
        JSObjectSetProperty(ctx, desc, setKey, setter, kJSPropertyAttributeNone, NULL);
        JSStringRelease(setKey);
    }

    JSStringRef nameStr = JSStringCreateWithUTF8CString(name);
    JSValueRef args[3] = { obj, JSValueMakeString(ctx, nameStr), desc };
    JSObjectCallAsFunction(ctx, (JSObjectRef)(uintptr_t)defFn, (JSObjectRef)(uintptr_t)objCtor, 3, args, NULL);
    JSStringRelease(nameStr);
}

/* =========================================================================
 * Block-to-JS Function Bridging
 * ========================================================================= */

typedef struct {
    void *retainedBlock;
    JSCSigInfo sig;
} JSCBlockBridgeData;

static void jsc_block_bridge_finalize(void *userData) {
    JSCBlockBridgeData *bd = (JSCBlockBridgeData *)userData;
    if (!bd) return;
    if (bd->retainedBlock) {
        CFBridgingRelease(bd->retainedBlock);
    }
    free(bd);
}

static JSValueRef jsc_block_bridge_call(JSContextRef ctxRef, JSObjectRef function, JSObjectRef thisObject,
                                        size_t argumentCount, const JSValueRef arguments[], JSValueRef *exception) {
    JSCBlockBridgeData *bd = (JSCBlockBridgeData *)jsc_function_get_user_data(function);
    if (!bd || !bd->retainedBlock) return JSValueMakeUndefined(ctxRef);

    JSContext *ctx = [JSContext contextWithJSGlobalContextRef:JSContextGetGlobalContext(ctxRef)];
    JSValue *calleeVal = [JSValue valueWithJSValueRef:function inContext:ctx];
    JSValue *thisVal = thisObject ? [JSValue valueWithJSValueRef:thisObject inContext:ctx] : ctx.globalObject;
    NSMutableArray *jsArgs = [NSMutableArray arrayWithCapacity:argumentCount];
    for (size_t i = 0; i < argumentCount; i++) {
        [jsArgs addObject:[JSValue valueWithJSValueRef:arguments[i] inContext:ctx]];
    }

    JSCCallFrame frame = {
        .context = ctx,
        .callee = calleeVal,
        .thisVal = thisVal,
        .arguments = jsArgs,
        .prev = t_jscCallStack
    };
    t_jscCallStack = &frame;

    NSMutableArray *retainPool = [NSMutableArray array];
    JSCArgSlot argSlots[8];
    memset(argSlots, 0, sizeof(argSlots));
    for (int i = 0; i < bd->sig.argCount && i < 8; i++) {
        JSValue *v = ((size_t)i < argumentCount) ? jsArgs[i] : [JSValue valueWithUndefinedInContext:ctx];
        argSlots[i] = jsc_marshal_js_arg(ctx, v, bd->sig.argKinds[i], retainPool);
    }

    struct JSCBlockLiteral *blk = (struct JSCBlockLiteral *)bd->retainedBlock;
    JSCArgSlot ret = jsc_invoke_fn(blk->invoke, blk, NULL, false, &bd->sig, argSlots);
    JSValueRef outRef = jsc_marshal_objc_return(ctx, bd->sig.retKind, ret);

    if (ctx.exception && exception) {
        *exception = ctx.exception.JSValueRef;
    }

    t_jscCallStack = frame.prev;
    (void)retainPool;
    return outRef;
}

static JSObjectRef jsc_make_block_function(JSContext *ctx, id blockObj) {
    id copied = [blockObj copy];
    JSCBlockBridgeData *bd = (JSCBlockBridgeData *)calloc(1, sizeof(*bd));
    bd->retainedBlock = (__bridge_retained void *)copied;
    const char *sigStr = jsc_block_signature(copied);
    if (!jsc_parse_signature(sigStr, 1, &bd->sig)) {
        bd->sig.retKind = JSC_ARG_OBJ;
        bd->sig.argCount = 0;
    }
    return jsc_make_callback_function(ctx.JSGlobalContextRef, "objcBlock",
                                      jsc_block_bridge_call, bd, jsc_block_bridge_finalize);
}

/* =========================================================================
 * JSExport Protocol Bridging
 * ========================================================================= */

static JSClassRef g_jsExportClass = NULL;
static pthread_once_t g_jsExportOnce = PTHREAD_ONCE_INIT;

static void jsc_export_finalize(JSObjectRef object) {
    void *priv = JSObjectGetPrivate(object);
    if (priv) {
        CFBridgingRelease(priv);
    }
}

static void jsc_init_export_class(void) {
    JSClassDefinition def = kJSClassDefinitionEmpty;
    def.className = "JSExportObject";
    def.finalize = jsc_export_finalize;
    g_jsExportClass = JSClassCreate(&def);
}

static JSClassRef jsc_get_export_class(void) {
    pthread_once(&g_jsExportOnce, jsc_init_export_class);
    return g_jsExportClass;
}

static BOOL jsc_class_conforms_to_jsexport(Class cls) {
    Protocol *jsExportProto = @protocol(JSExport);
    for (Class c = cls; c != Nil; c = class_getSuperclass(c)) {
        unsigned int pcount = 0;
        Protocol * __unsafe_unretained *protos = class_copyProtocolList(c, &pcount);
        for (unsigned int i = 0; i < pcount; i++) {
            if (protos[i] != jsExportProto && protocol_conformsToProtocol(protos[i], jsExportProto)) {
                free(protos);
                return YES;
            }
        }
        free(protos);
    }
    return NO;
}

typedef struct {
    SEL sel;
    JSCSigInfo sig;
} JSCMethodBridgeData;

static void jsc_method_bridge_finalize(void *userData) {
    free(userData);
}

static JSValueRef jsc_export_method_call(JSContextRef ctxRef, JSObjectRef function, JSObjectRef thisObject,
                                         size_t argumentCount, const JSValueRef arguments[], JSValueRef *exception) {
    JSCMethodBridgeData *md = (JSCMethodBridgeData *)jsc_function_get_user_data(function);
    if (!md || !thisObject) return JSValueMakeUndefined(ctxRef);

    void *priv = JSObjectGetPrivate(thisObject);
    if (!priv) return JSValueMakeUndefined(ctxRef);
    id target = (__bridge id)priv;

    JSContext *ctx = [JSContext contextWithJSGlobalContextRef:JSContextGetGlobalContext(ctxRef)];
    JSValue *calleeVal = [JSValue valueWithJSValueRef:function inContext:ctx];
    JSValue *thisVal = [JSValue valueWithJSValueRef:thisObject inContext:ctx];
    NSMutableArray *jsArgs = [NSMutableArray arrayWithCapacity:argumentCount];
    for (size_t i = 0; i < argumentCount; i++) {
        [jsArgs addObject:[JSValue valueWithJSValueRef:arguments[i] inContext:ctx]];
    }

    JSCCallFrame frame = {
        .context = ctx,
        .callee = calleeVal,
        .thisVal = thisVal,
        .arguments = jsArgs,
        .prev = t_jscCallStack
    };
    t_jscCallStack = &frame;

    NSMutableArray *retainPool = [NSMutableArray array];
    JSCArgSlot argSlots[8];
    memset(argSlots, 0, sizeof(argSlots));
    for (int i = 0; i < md->sig.argCount && i < 8; i++) {
        JSValue *v = ((size_t)i < argumentCount) ? jsArgs[i] : [JSValue valueWithUndefinedInContext:ctx];
        argSlots[i] = jsc_marshal_js_arg(ctx, v, md->sig.argKinds[i], retainPool);
    }

    JSCArgSlot ret = jsc_invoke_fn((void *)objc_msgSend, (__bridge void *)target, md->sel, true, &md->sig, argSlots);
    JSValueRef outRef = jsc_marshal_objc_return(ctx, md->sig.retKind, ret);

    if (ctx.exception && exception) {
        *exception = ctx.exception.JSValueRef;
    }

    t_jscCallStack = frame.prev;
    (void)retainPool;
    return outRef;
}

static NSString *jsc_selector_to_js_name(SEL sel) {
    const char *s = sel_getName(sel);
    if (!s) return @"";
    NSMutableString *out = [NSMutableString string];
    BOOL capNext = NO;
    for (const char *p = s; *p; p++) {
        if (*p == ':') {
            capNext = YES;
        } else {
            char ch = *p;
            if (capNext && ch >= 'a' && ch <= 'z') {
                ch = (char)(ch - 'a' + 'A');
            }
            capNext = NO;
            [out appendFormat:@"%c", ch];
        }
    }
    return out;
}

static JSObjectRef jsc_make_export_object(JSContext *ctx, id obj) {
    JSContextRef cref = ctx.JSGlobalContextRef;
    JSObjectRef jsObj = JSObjectMake(cref, jsc_get_export_class(), (__bridge_retained void *)obj);
    Protocol *jsExportProto = @protocol(JSExport);
    NSMutableSet *boundProps = [NSMutableSet set];
    NSMutableDictionary *jsExportAsMap = [NSMutableDictionary dictionary];

    for (Class c = object_getClass(obj); c != Nil; c = class_getSuperclass(c)) {
        unsigned int pcount = 0;
        Protocol * __unsafe_unretained *protos = class_copyProtocolList(c, &pcount);
        for (unsigned int pi = 0; pi < pcount; pi++) {
            Protocol *proto = protos[pi];
            if (proto == jsExportProto || !protocol_conformsToProtocol(proto, jsExportProto)) continue;

            /* 1. Scan optional methods for JSExportAs(__JS_EXPORT_AS__<name>:) aliases */
            unsigned int optCount = 0;
            struct objc_method_description *optMethods = protocol_copyMethodDescriptionList(proto, NO, YES, &optCount);
            for (unsigned int i = 0; i < optCount; i++) {
                NSString *selStr = NSStringFromSelector(optMethods[i].name);
                NSRange r = [selStr rangeOfString:@"__JS_EXPORT_AS__"];
                if (r.location != NSNotFound) {
                    NSString *baseSel = [selStr substringToIndex:r.location];
                    NSString *alias = [selStr substringFromIndex:r.location + r.length];
                    if ([alias hasSuffix:@":"]) alias = [alias substringToIndex:alias.length - 1];
                    jsExportAsMap[baseSel] = alias;
                }
            }
            free(optMethods);

            /* 2. Properties */
            unsigned int propCount = 0;
            objc_property_t *props = protocol_copyPropertyList(proto, &propCount);
            for (unsigned int i = 0; i < propCount; i++) {
                const char *propNameC = property_getName(props[i]);
                if (!propNameC) continue;
                NSString *propName = [NSString stringWithUTF8String:propNameC];
                const char *attrs = property_getAttributes(props[i]);
                BOOL isReadOnly = (attrs && strstr(attrs, ",R") != NULL);

                SEL getterSel = NSSelectorFromString(propName);
                Method gm = class_getInstanceMethod(object_getClass(obj), getterSel);
                JSObjectRef getterFn = NULL;
                if (gm) {
                    JSCMethodBridgeData *gmd = (JSCMethodBridgeData *)calloc(1, sizeof(*gmd));
                    gmd->sel = getterSel;
                    jsc_parse_signature(method_getTypeEncoding(gm), 2, &gmd->sig);
                    getterFn = jsc_make_callback_function(cref, propNameC,
                                                          jsc_export_method_call, gmd,
                                                          jsc_method_bridge_finalize);
                    [boundProps addObject:NSStringFromSelector(getterSel)];
                }

                JSObjectRef setterFn = NULL;
                if (!isReadOnly) {
                    NSString *cap = [[propName substringToIndex:1].uppercaseString
                                     stringByAppendingString:[propName substringFromIndex:1]];
                    NSString *setterName = [NSString stringWithFormat:@"set%@:", cap];
                    SEL setterSel = NSSelectorFromString(setterName);
                    Method sm = class_getInstanceMethod(object_getClass(obj), setterSel);
                    if (sm) {
                        JSCMethodBridgeData *smd = (JSCMethodBridgeData *)calloc(1, sizeof(*smd));
                        smd->sel = setterSel;
                        jsc_parse_signature(method_getTypeEncoding(sm), 2, &smd->sig);
                        setterFn = jsc_make_callback_function(cref, setterName.UTF8String,
                                                              jsc_export_method_call, smd,
                                                              jsc_method_bridge_finalize);
                        [boundProps addObject:setterName];
                    }
                }

                if (getterFn || setterFn) {
                    jsc_define_accessor_property(cref, jsObj, propNameC, getterFn, setterFn);
                }
            }
            free(props);

            /* 3. Required instance methods */
            unsigned int mcount = 0;
            struct objc_method_description *methods = protocol_copyMethodDescriptionList(proto, YES, YES, &mcount);
            for (unsigned int i = 0; i < mcount; i++) {
                SEL sel = methods[i].name;
                NSString *selStr = NSStringFromSelector(sel);
                if ([boundProps containsObject:selStr]) continue;
                Method m = class_getInstanceMethod(object_getClass(obj), sel);
                const char *enc = m ? method_getTypeEncoding(m) : methods[i].types;
                if (!enc) continue;

                NSString *jsName = jsExportAsMap[selStr] ?: jsc_selector_to_js_name(sel);
                JSCMethodBridgeData *md = (JSCMethodBridgeData *)calloc(1, sizeof(*md));
                md->sel = sel;
                jsc_parse_signature(enc, 2, &md->sig);
                JSObjectRef fn = jsc_make_callback_function(cref, jsName.UTF8String,
                                                            jsc_export_method_call, md,
                                                            jsc_method_bridge_finalize);
                JSStringRef nameRef = JSStringCreateWithUTF8CString(jsName.UTF8String);
                JSObjectSetProperty(cref, jsObj, nameRef, fn, kJSPropertyAttributeNone, NULL);
                JSStringRelease(nameRef);
            }
            free(methods);
        }
        free(protos);
    }

    return jsObj;
}

/* =========================================================================
 * JSVirtualMachine
 * ========================================================================= */

@implementation JSVirtualMachine

- (instancetype)init {
    self = [super init];
    if (self) {
        _group = JSContextGroupCreate();
        _managedRefs = [NSMutableDictionary dictionary];
        pthread_mutex_init(&_lock, NULL);
    }
    return self;
}

- (void)dealloc {
    if (_group) JSContextGroupRelease(_group);
    pthread_mutex_destroy(&_lock);
}

- (JSContextGroupRef)group {
    return _group;
}

- (void)addManagedReference:(id)object withOwner:(id)owner {
    if (!object || !owner) return;
    pthread_mutex_lock(&_lock);
    NSValue *key = [NSValue valueWithPointer:(__bridge const void *)owner];
    NSMutableArray *list = _managedRefs[key];
    if (!list) {
        list = [NSMutableArray array];
        _managedRefs[key] = list;
    }
    [list addObject:object];
    pthread_mutex_unlock(&_lock);
}

- (void)removeManagedReference:(id)object withOwner:(id)owner {
    if (!object || !owner) return;
    pthread_mutex_lock(&_lock);
    NSValue *key = [NSValue valueWithPointer:(__bridge const void *)owner];
    NSMutableArray *list = _managedRefs[key];
    if (list) {
        [list removeObjectIdenticalTo:object];
        if (list.count == 0) [_managedRefs removeObjectForKey:key];
    }
    pthread_mutex_unlock(&_lock);
}

@end

/* =========================================================================
 * JSContext
 * ========================================================================= */

@implementation JSContext

- (instancetype)init {
    return [self initWithVirtualMachine:[[JSVirtualMachine alloc] init]];
}

- (instancetype)initWithVirtualMachine:(JSVirtualMachine *)virtualMachine {
    self = [super init];
    if (self) {
        _virtualMachine = virtualMachine ?: [[JSVirtualMachine alloc] init];
        _ctx = JSGlobalContextCreateInGroup(_virtualMachine.group, NULL);
        _exceptionHandler = [^(JSContext *context, JSValue *exception) {
            context.exception = exception;
        } copy];
        jsc_register_context(_ctx, self);
    }
    return self;
}

- (instancetype)initWithJSGlobalContextRef:(JSGlobalContextRef)jsGlobalContextRef {
    if (!jsGlobalContextRef) return nil;
    self = [super init];
    if (self) {
        _ctx = JSGlobalContextRetain(jsGlobalContextRef);
        _virtualMachine = [[JSVirtualMachine alloc] init];
        _exceptionHandler = [^(JSContext *context, JSValue *exception) {
            context.exception = exception;
        } copy];
        jsc_register_context(_ctx, self);
    }
    return self;
}

+ (JSContext *)contextWithJSGlobalContextRef:(JSGlobalContextRef)jsGlobalContextRef {
    if (!jsGlobalContextRef) return nil;
    JSContext *existing = jsc_lookup_context(jsGlobalContextRef);
    if (existing) return existing;
    return [[JSContext alloc] initWithJSGlobalContextRef:jsGlobalContextRef];
}

- (void)dealloc {
    if (_ctx) {
        jsc_unregister_context(_ctx, self);
        JSGlobalContextRelease(_ctx);
        _ctx = NULL;
    }
}

- (JSGlobalContextRef)JSGlobalContextRef {
    return _ctx;
}

- (JSVirtualMachine *)virtualMachine {
    return _virtualMachine;
}

- (JSValue *)globalObject {
    JSObjectRef g = JSContextGetGlobalObject(_ctx);
    return [JSValue valueWithJSValueRef:g inContext:self];
}

- (JSValue *)exception {
    return _exception;
}

- (void)setException:(JSValue *)exception {
    _exception = exception;
}

- (void (^)(JSContext *, JSValue *))exceptionHandler {
    return _exceptionHandler;
}

- (void)setExceptionHandler:(void (^)(JSContext *, JSValue *))exceptionHandler {
    _exceptionHandler = [exceptionHandler copy];
}

- (NSString *)name {
    return _name;
}

- (void)setName:(NSString *)name {
    _name = [name copy];
    JSStringRef s = name ? JSStringCreateWithUTF8CString(name.UTF8String) : NULL;
    JSGlobalContextSetName(_ctx, s);
    if (s) JSStringRelease(s);
}

- (BOOL)isInspectable {
    return _inspectable;
}

- (void)setInspectable:(BOOL)inspectable {
    _inspectable = inspectable;
}

- (void)_notifyExceptionRef:(JSValueRef)excRef {
    if (!excRef) return;
    JSValue *excVal = [JSValue valueWithJSValueRef:excRef inContext:self];
    if (_exceptionHandler) {
        _exceptionHandler(self, excVal);
    } else {
        _exception = excVal;
    }
}

- (JSValue *)evaluateScript:(NSString *)script {
    return [self evaluateScript:script withSourceURL:nil];
}

- (JSValue *)evaluateScript:(NSString *)script withSourceURL:(NSURL *)sourceURL {
    if (!script) return [JSValue valueWithUndefinedInContext:self];
    _exception = nil;
    JSStringRef scriptRef = JSStringCreateWithUTF8CString(script.UTF8String);
    JSStringRef urlRef = sourceURL.absoluteString
        ? JSStringCreateWithUTF8CString(sourceURL.absoluteString.UTF8String)
        : NULL;
    JSValueRef exc = NULL;
    JSValueRef res = JSEvaluateScript(_ctx, scriptRef, NULL, urlRef, 1, &exc);
    JSStringRelease(scriptRef);
    if (urlRef) JSStringRelease(urlRef);
    if (exc) {
        [self _notifyExceptionRef:exc];
        return [JSValue valueWithUndefinedInContext:self];
    }
    return [JSValue valueWithJSValueRef:res inContext:self];
}

+ (JSContext *)currentContext {
    return t_jscCallStack ? t_jscCallStack->context : nil;
}

+ (JSValue *)currentCallee {
    return t_jscCallStack ? t_jscCallStack->callee : nil;
}

+ (JSValue *)currentThis {
    return t_jscCallStack ? t_jscCallStack->thisVal : nil;
}

+ (NSArray *)currentArguments {
    return t_jscCallStack ? t_jscCallStack->arguments : nil;
}

- (JSValue *)objectForKeyedSubscript:(id)key {
    return [self.globalObject objectForKeyedSubscript:key];
}

- (void)setObject:(id)object forKeyedSubscript:(NSObject<NSCopying> *)key {
    [self.globalObject setObject:object forKeyedSubscript:key];
}

@end

/* =========================================================================
 * JSValue
 * ========================================================================= */

@implementation JSValue

- (instancetype)initWithJSValueRef:(JSValueRef)value inContext:(JSContext *)context {
    if (!context) return nil;
    self = [super init];
    if (self) {
        _context = context;
        _value = value ? value : JSValueMakeUndefined(context.JSGlobalContextRef);
        JSValueProtect(_context.JSGlobalContextRef, _value);
    }
    return self;
}

- (void)dealloc {
    if (_context && _value) {
        JSValueUnprotect(_context.JSGlobalContextRef, _value);
    }
}

- (JSContext *)context {
    return _context;
}

- (JSValueRef)JSValueRef {
    return _value;
}

+ (JSValue *)valueWithJSValueRef:(JSValueRef)value inContext:(JSContext *)context {
    if (!context) return nil;
    return [[JSValue alloc] initWithJSValueRef:value inContext:context];
}

+ (JSValue *)valueWithUndefinedInContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSValueMakeUndefined(context.JSGlobalContextRef) inContext:context];
}

+ (JSValue *)valueWithNullInContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSValueMakeNull(context.JSGlobalContextRef) inContext:context];
}

+ (JSValue *)valueWithBool:(BOOL)value inContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSValueMakeBoolean(context.JSGlobalContextRef, value ? true : false) inContext:context];
}

+ (JSValue *)valueWithDouble:(double)value inContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSValueMakeNumber(context.JSGlobalContextRef, value) inContext:context];
}

+ (JSValue *)valueWithInt32:(int32_t)value inContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSValueMakeNumber(context.JSGlobalContextRef, (double)value) inContext:context];
}

+ (JSValue *)valueWithUInt32:(uint32_t)value inContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSValueMakeNumber(context.JSGlobalContextRef, (double)value) inContext:context];
}

+ (JSValue *)valueWithNewObjectInContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSObjectMake(context.JSGlobalContextRef, NULL, NULL) inContext:context];
}

+ (JSValue *)valueWithNewArrayInContext:(JSContext *)context {
    if (!context) return nil;
    return [self valueWithJSValueRef:JSObjectMakeArray(context.JSGlobalContextRef, 0, NULL, NULL) inContext:context];
}

+ (JSValue *)valueWithNewRegularExpressionFromPattern:(NSString *)pattern flags:(NSString *)flags inContext:(JSContext *)context {
    if (!context) return nil;
    JSContextRef cref = context.JSGlobalContextRef;
    JSStringRef pStr = JSStringCreateWithUTF8CString((pattern ?: @"").UTF8String);
    JSStringRef fStr = JSStringCreateWithUTF8CString((flags ?: @"").UTF8String);
    JSValueRef args[2] = { JSValueMakeString(cref, pStr), JSValueMakeString(cref, fStr) };
    JSStringRelease(pStr);
    JSStringRelease(fStr);
    JSValueRef exc = NULL;
    JSObjectRef re = JSObjectMakeRegExp(cref, 2, args, &exc);
    if (exc) {
        [context _notifyExceptionRef:exc];
        return [self valueWithUndefinedInContext:context];
    }
    return [self valueWithJSValueRef:re inContext:context];
}

+ (JSValue *)valueWithNewErrorFromMessage:(NSString *)message inContext:(JSContext *)context {
    if (!context) return nil;
    JSContextRef cref = context.JSGlobalContextRef;
    JSStringRef mStr = JSStringCreateWithUTF8CString((message ?: @"").UTF8String);
    JSValueRef arg = JSValueMakeString(cref, mStr);
    JSStringRelease(mStr);
    JSValueRef exc = NULL;
    JSObjectRef err = JSObjectMakeError(cref, 1, &arg, &exc);
    if (exc) {
        [context _notifyExceptionRef:exc];
        return [self valueWithUndefinedInContext:context];
    }
    return [self valueWithJSValueRef:err inContext:context];
}

+ (JSValue *)valueWithNewSymbolFromDescription:(NSString *)description inContext:(JSContext *)context {
    if (!context) return nil;
    JSStringRef dStr = description ? JSStringCreateWithUTF8CString(description.UTF8String) : NULL;
    JSValueRef sym = JSValueMakeSymbol(context.JSGlobalContextRef, dStr);
    if (dStr) JSStringRelease(dStr);
    return [self valueWithJSValueRef:sym inContext:context];
}

+ (JSValue *)valueWithObject:(id)value inContext:(JSContext *)context {
    if (!context) return nil;
    JSContextRef cref = context.JSGlobalContextRef;
    if (!value) {
        return [self valueWithUndefinedInContext:context];
    }
    if (value == (id)[NSNull null]) {
        return [self valueWithNullInContext:context];
    }
    if ([value isKindOfClass:[JSValue class]]) {
        return (JSValue *)value;
    }
    if ([value isKindOfClass:[NSString class]]) {
        JSStringRef s = JSStringCreateWithUTF8CString(((NSString *)value).UTF8String);
        JSValueRef v = JSValueMakeString(cref, s);
        JSStringRelease(s);
        return [self valueWithJSValueRef:v inContext:context];
    }
    if ([value isKindOfClass:[NSNumber class]]) {
        NSNumber *num = (NSNumber *)value;
        if (CFGetTypeID((__bridge CFTypeRef)num) == CFBooleanGetTypeID() ||
            strcmp(num.objCType, @encode(BOOL)) == 0) {
            return [self valueWithBool:num.boolValue inContext:context];
        }
        return [self valueWithDouble:num.doubleValue inContext:context];
    }
    if ([value isKindOfClass:[NSDate class]]) {
        double ms = [(NSDate *)value timeIntervalSince1970] * 1000.0;
        JSValueRef arg = JSValueMakeNumber(cref, ms);
        JSObjectRef d = JSObjectMakeDate(cref, 1, &arg, NULL);
        return [self valueWithJSValueRef:d inContext:context];
    }
    if ([value isKindOfClass:[NSArray class]]) {
        NSArray *arr = (NSArray *)value;
        NSUInteger n = arr.count;
        JSValueRef *elems = n > 0 ? (JSValueRef *)malloc(n * sizeof(JSValueRef)) : NULL;
        for (NSUInteger i = 0; i < n; i++) {
            elems[i] = [self valueWithObject:arr[i] inContext:context].JSValueRef;
        }
        JSObjectRef jsArr = JSObjectMakeArray(cref, n, elems, NULL);
        free(elems);
        return [self valueWithJSValueRef:jsArr inContext:context];
    }
    if ([value isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)value;
        JSObjectRef jsObj = JSObjectMake(cref, NULL, NULL);
        for (id k in dict) {
            NSString *ks = [k isKindOfClass:[NSString class]] ? k : [k description];
            JSStringRef kref = JSStringCreateWithUTF8CString(ks.UTF8String);
            JSValue *val = [self valueWithObject:dict[k] inContext:context];
            JSObjectSetProperty(cref, jsObj, kref, val.JSValueRef, kJSPropertyAttributeNone, NULL);
            JSStringRelease(kref);
        }
        return [self valueWithJSValueRef:jsObj inContext:context];
    }
    if (jsc_is_block(value)) {
        JSObjectRef fn = jsc_make_block_function(context, value);
        return [self valueWithJSValueRef:fn inContext:context];
    }
    if (jsc_class_conforms_to_jsexport(object_getClass(value))) {
        JSObjectRef expObj = jsc_make_export_object(context, value);
        return [self valueWithJSValueRef:expObj inContext:context];
    }
    return [self valueWithUndefinedInContext:context];
}

/* --- Predicates --- */

- (BOOL)isUndefined { return JSValueIsUndefined(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isNull      { return JSValueIsNull(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isBoolean   { return JSValueIsBoolean(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isNumber    { return JSValueIsNumber(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isString    { return JSValueIsString(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isObject    { return JSValueIsObject(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isArray     { return JSValueIsArray(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isDate      { return JSValueIsDate(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isSymbol    { return JSValueIsSymbol(_context.JSGlobalContextRef, _value) ? YES : NO; }
- (BOOL)isBigInt    { return JSValueIsBigInt(_context.JSGlobalContextRef, _value) ? YES : NO; }

- (BOOL)isInstanceOf:(id)value {
    JSValue *ctor = [JSValue valueWithObject:value inContext:_context];
    if (!ctor || !ctor.isObject) return NO;
    JSValueRef exc = NULL;
    bool r = JSValueIsInstanceOfConstructor(_context.JSGlobalContextRef, _value,
                                            (JSObjectRef)(uintptr_t)ctor.JSValueRef, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return r ? YES : NO;
}

- (BOOL)isEqualToObject:(id)value {
    JSValue *other = [JSValue valueWithObject:value inContext:_context];
    return JSValueIsStrictEqual(_context.JSGlobalContextRef, _value, other.JSValueRef) ? YES : NO;
}

- (BOOL)isEqualWithTypeCoercionToObject:(id)value {
    JSValue *other = [JSValue valueWithObject:value inContext:_context];
    JSValueRef exc = NULL;
    bool r = JSValueIsEqual(_context.JSGlobalContextRef, _value, other.JSValueRef, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return r ? YES : NO;
}

/* --- Conversions --- */

- (BOOL)toBool {
    return JSValueToBoolean(_context.JSGlobalContextRef, _value) ? YES : NO;
}

- (double)toDouble {
    JSValueRef exc = NULL;
    double d = JSValueToNumber(_context.JSGlobalContextRef, _value, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return d;
}

- (int32_t)toInt32 {
    JSValueRef exc = NULL;
    int32_t v = JSValueToInt32(_context.JSGlobalContextRef, _value, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return v;
}

- (uint32_t)toUInt32 {
    JSValueRef exc = NULL;
    uint32_t v = JSValueToUInt32(_context.JSGlobalContextRef, _value, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return v;
}

- (int64_t)toInt64 {
    JSValueRef exc = NULL;
    int64_t v = JSValueToInt64(_context.JSGlobalContextRef, _value, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return v;
}

- (uint64_t)toUInt64 {
    JSValueRef exc = NULL;
    uint64_t v = JSValueToUInt64(_context.JSGlobalContextRef, _value, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return v;
}

- (NSNumber *)toNumber {
    if (self.isBoolean) return @([self toBool]);
    return @([self toDouble]);
}

- (NSString *)toString {
    JSValueRef exc = NULL;
    JSStringRef s = JSValueToStringCopy(_context.JSGlobalContextRef, _value, &exc);
    if (exc) {
        [_context _notifyExceptionRef:exc];
        if (s) JSStringRelease(s);
        return nil;
    }
    if (!s) return @"";
    size_t maxSz = JSStringGetMaximumUTF8CStringSize(s);
    char *buf = (char *)malloc(maxSz);
    JSStringGetUTF8CString(s, buf, maxSz);
    NSString *ns = [NSString stringWithUTF8String:buf];
    free(buf);
    JSStringRelease(s);
    return ns;
}

- (NSDate *)toDate {
    if (!self.isDate) return nil;
    double ms = [self toDouble];
    return [NSDate dateWithTimeIntervalSince1970:ms / 1000.0];
}

- (NSArray *)toArray {
    if (!self.isObject) return nil;
    JSValue *lenVal = [self valueForProperty:@"length"];
    uint32_t len = [lenVal toUInt32];
    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:len];
    for (uint32_t i = 0; i < len; i++) {
        JSValue *elem = [self valueAtIndex:i];
        id obj = [elem toObject];
        [arr addObject:obj ?: [NSNull null]];
    }
    return arr;
}

- (NSDictionary *)toDictionary {
    if (!self.isObject) return nil;
    JSContextRef cref = _context.JSGlobalContextRef;
    JSObjectRef objRef = (JSObjectRef)(uintptr_t)_value;
    JSPropertyNameArrayRef names = JSObjectCopyPropertyNames(cref, objRef);
    size_t count = JSPropertyNameArrayGetCount(names);
    NSMutableDictionary *dict = [NSMutableDictionary dictionaryWithCapacity:count];
    for (size_t i = 0; i < count; i++) {
        JSStringRef nameRef = JSPropertyNameArrayGetNameAtIndex(names, i);
        size_t maxSz = JSStringGetMaximumUTF8CStringSize(nameRef);
        char *buf = (char *)malloc(maxSz);
        JSStringGetUTF8CString(nameRef, buf, maxSz);
        NSString *key = [NSString stringWithUTF8String:buf];
        free(buf);
        JSValue *val = [self valueForProperty:key];
        id obj = [val toObject];
        dict[key] = obj ?: [NSNull null];
    }
    JSPropertyNameArrayRelease(names);
    return dict;
}

- (id)toObject {
    JSType t = JSValueGetType(_context.JSGlobalContextRef, _value);
    switch (t) {
        case kJSTypeUndefined: return nil;
        case kJSTypeNull:      return [NSNull null];
        case kJSTypeBoolean:   return @([self toBool]);
        case kJSTypeNumber:    return @([self toDouble]);
        case kJSTypeString:    return [self toString];
        case kJSTypeObject: {
            JSObjectRef objRef = (JSObjectRef)(uintptr_t)_value;
            if (JSValueIsObjectOfClass(_context.JSGlobalContextRef, _value, jsc_get_export_class())) {
                void *priv = JSObjectGetPrivate(objRef);
                return priv ? (__bridge id)priv : nil;
            }
            if (self.isArray) return [self toArray];
            if (self.isDate) return [self toDate];
            return [self toDictionary];
        }
        default:
            return nil;
    }
}

- (id)toObjectOfClass:(Class)expectedClass {
    id obj = [self toObject];
    return [obj isKindOfClass:expectedClass] ? obj : nil;
}

- (NSString *)description {
    return [self toString] ?: @"";
}

/* --- Property & Index Access --- */

static JSStringRef jsc_prop_to_jsstring(id property) {
    NSString *s = [property isKindOfClass:[NSString class]] ? property : [property description];
    return JSStringCreateWithUTF8CString((s ?: @"").UTF8String);
}

- (JSValue *)valueForProperty:(JSValueProperty)property {
    if (!self.isObject) return [JSValue valueWithUndefinedInContext:_context];
    JSStringRef nameRef = jsc_prop_to_jsstring(property);
    JSValueRef exc = NULL;
    JSValueRef v = JSObjectGetProperty(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value, nameRef, &exc);
    JSStringRelease(nameRef);
    if (exc) [_context _notifyExceptionRef:exc];
    return [JSValue valueWithJSValueRef:v inContext:_context];
}

- (void)setValue:(id)value forProperty:(JSValueProperty)property {
    if (!self.isObject) return;
    JSStringRef nameRef = jsc_prop_to_jsstring(property);
    JSValue *v = [JSValue valueWithObject:value inContext:_context];
    JSValueRef exc = NULL;
    JSObjectSetProperty(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value, nameRef,
                        v.JSValueRef, kJSPropertyAttributeNone, &exc);
    JSStringRelease(nameRef);
    if (exc) [_context _notifyExceptionRef:exc];
}

- (BOOL)deleteProperty:(JSValueProperty)property {
    if (!self.isObject) return NO;
    JSStringRef nameRef = jsc_prop_to_jsstring(property);
    JSValueRef exc = NULL;
    bool r = JSObjectDeleteProperty(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value, nameRef, &exc);
    JSStringRelease(nameRef);
    if (exc) [_context _notifyExceptionRef:exc];
    return r ? YES : NO;
}

- (BOOL)hasProperty:(JSValueProperty)property {
    if (!self.isObject) return NO;
    JSStringRef nameRef = jsc_prop_to_jsstring(property);
    bool r = JSObjectHasProperty(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value, nameRef);
    JSStringRelease(nameRef);
    return r ? YES : NO;
}

- (void)defineProperty:(JSValueProperty)property descriptor:(id)descriptor {
    if (!self.isObject) return;
    JSValue *objCtor = [_context.globalObject valueForProperty:@"Object"];
    [objCtor invokeMethod:@"defineProperty" withArguments:@[self, property ?: @"", descriptor ?: @{}]];
}

- (JSValue *)valueAtIndex:(NSUInteger)index {
    if (!self.isObject) return [JSValue valueWithUndefinedInContext:_context];
    JSValueRef exc = NULL;
    JSValueRef v = JSObjectGetPropertyAtIndex(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value,
                                              (unsigned)index, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
    return [JSValue valueWithJSValueRef:v inContext:_context];
}

- (void)setValue:(id)value atIndex:(NSUInteger)index {
    if (!self.isObject) return;
    JSValue *v = [JSValue valueWithObject:value inContext:_context];
    JSValueRef exc = NULL;
    JSObjectSetPropertyAtIndex(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value,
                               (unsigned)index, v.JSValueRef, &exc);
    if (exc) [_context _notifyExceptionRef:exc];
}

- (JSValue *)objectForKeyedSubscript:(id)key {
    return [self valueForProperty:key];
}

- (JSValue *)objectAtIndexedSubscript:(NSUInteger)index {
    return [self valueAtIndex:index];
}

- (void)setObject:(id)object forKeyedSubscript:(id)key {
    [self setValue:object forProperty:key];
}

- (void)setObject:(id)object atIndexedSubscript:(NSUInteger)index {
    [self setValue:object atIndex:index];
}

/* --- Calls & Constructors --- */

- (JSValue *)callWithArguments:(NSArray *)arguments {
    if (!self.isObject) return [JSValue valueWithUndefinedInContext:_context];
    NSUInteger n = arguments.count;
    JSValueRef *args = n > 0 ? (JSValueRef *)malloc(n * sizeof(JSValueRef)) : NULL;
    for (NSUInteger i = 0; i < n; i++) {
        args[i] = [JSValue valueWithObject:arguments[i] inContext:_context].JSValueRef;
    }
    JSValueRef exc = NULL;
    JSValueRef res = JSObjectCallAsFunction(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value,
                                            NULL, n, args, &exc);
    free(args);
    if (exc) {
        [_context _notifyExceptionRef:exc];
        return [JSValue valueWithUndefinedInContext:_context];
    }
    return [JSValue valueWithJSValueRef:res inContext:_context];
}

- (JSValue *)constructWithArguments:(NSArray *)arguments {
    if (!self.isObject) return [JSValue valueWithUndefinedInContext:_context];
    NSUInteger n = arguments.count;
    JSValueRef *args = n > 0 ? (JSValueRef *)malloc(n * sizeof(JSValueRef)) : NULL;
    for (NSUInteger i = 0; i < n; i++) {
        args[i] = [JSValue valueWithObject:arguments[i] inContext:_context].JSValueRef;
    }
    JSValueRef exc = NULL;
    JSObjectRef res = JSObjectCallAsConstructor(_context.JSGlobalContextRef, (JSObjectRef)(uintptr_t)_value,
                                                n, args, &exc);
    free(args);
    if (exc) {
        [_context _notifyExceptionRef:exc];
        return [JSValue valueWithUndefinedInContext:_context];
    }
    return [JSValue valueWithJSValueRef:res inContext:_context];
}

- (JSValue *)invokeMethod:(NSString *)method withArguments:(NSArray *)arguments {
    if (!self.isObject || !method) return [JSValue valueWithUndefinedInContext:_context];
    JSValue *fn = [self valueForProperty:method];
    if (!fn || !fn.isObject) return [JSValue valueWithUndefinedInContext:_context];
    NSUInteger n = arguments.count;
    JSValueRef *args = n > 0 ? (JSValueRef *)malloc(n * sizeof(JSValueRef)) : NULL;
    for (NSUInteger i = 0; i < n; i++) {
        args[i] = [JSValue valueWithObject:arguments[i] inContext:_context].JSValueRef;
    }
    JSValueRef exc = NULL;
    JSValueRef res = JSObjectCallAsFunction(_context.JSGlobalContextRef,
                                            (JSObjectRef)(uintptr_t)fn.JSValueRef,
                                            (JSObjectRef)(uintptr_t)_value,
                                            n, args, &exc);
    free(args);
    if (exc) {
        [_context _notifyExceptionRef:exc];
        return [JSValue valueWithUndefinedInContext:_context];
    }
    return [JSValue valueWithJSValueRef:res inContext:_context];
}

@end

/* =========================================================================
 * JSManagedValue
 * ========================================================================= */

@implementation JSManagedValue {
    JSValue *_value;
}

+ (JSManagedValue *)managedValueWithValue:(JSValue *)value {
    return [[JSManagedValue alloc] initWithValue:value];
}

+ (JSManagedValue *)managedValueWithValue:(JSValue *)value andOwner:(id)owner {
    JSManagedValue *mv = [[JSManagedValue alloc] initWithValue:value];
    if (owner && value.context.virtualMachine) {
        [value.context.virtualMachine addManagedReference:mv withOwner:owner];
    }
    return mv;
}

- (instancetype)initWithValue:(JSValue *)value {
    self = [super init];
    if (self) {
        _value = value;
    }
    return self;
}

- (JSValue *)value {
    return _value;
}

@end
