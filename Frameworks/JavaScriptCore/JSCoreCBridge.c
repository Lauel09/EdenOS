/* SPDX-License-Identifier: MPL-2.0 */
#include "JSCInternal.h"
#include "quickjs.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Internal Data Structures
 * ========================================================================= */

#define JSC_VALUE_BOX_MAGIC 0x4A535642u /* 'JSVB' */

struct OpaqueJSString {
    _Atomic uint32_t refCount;
    size_t length;      /* UTF-16 code units */
    JSChar *chars;      /* UTF-16 buffer (null-terminated) */
    char *utf8;         /* UTF-8 cache (null-terminated) */
    size_t utf8Len;
};

struct OpaqueJSClass {
    _Atomic uint32_t refCount;
    JSClassDefinition def;
    char *classNameCopy;
    JSStaticValue *staticValuesCopy;
    size_t staticValuesCount;
    JSStaticFunction *staticFunctionsCopy;
    size_t staticFunctionsCount;
};

struct OpaqueJSPropertyNameArray {
    _Atomic uint32_t refCount;
    JSStringRef *names;
    size_t count;
    size_t capacity;
};

struct OpaqueJSPropertyNameAccumulator {
    struct OpaqueJSPropertyNameArray *arr;
};

struct OpaqueJSContextGroup {
    _Atomic uint32_t refCount;
    JSRuntime *rt;
    JSClassID plainClassID;
    JSClassID exoticClassID;
    JSClassID funcClassID;
};

typedef struct JSCValueBox {
    uint32_t magic;
    struct OpaqueJSContext *ctx;
    JSValue val;
    uint32_t protectCount;
    bool isGlobalObject;
    struct JSCObjectOpaque *finalizingOpaque;
    struct JSCValueBox *next;
    struct JSCValueBox *prev;
} JSCValueBox;

typedef struct JSCObjectOpaque {
    struct OpaqueJSContext *ctx;
    struct OpaqueJSClass *jsClass;
    void *privateData;
    JSValue backingObj; /* JS_UNDEFINED unless exotic */
    JSObjectCallAsFunctionCallback funcCb;
    JSObjectCallAsConstructorCallback ctorCb;
    void *userData;
    JSCUserDataFinalizer userDataFinalizer;
} JSCObjectOpaque;

struct OpaqueJSContext {
    _Atomic uint32_t refCount;
    struct OpaqueJSContextGroup *group;
    JSContext *qctx;
    JSStringRef name;
    JSCValueBox *boxesHead;
    JSCValueBox *globalBox;
    int evalDepth;
};

typedef struct JSCArrayBufferDeallocCtx {
    JSTypedArrayBytesDeallocator deallocator;
    void *deallocatorContext;
} JSCArrayBufferDeallocCtx;

/* =========================================================================
 * UTF-8 <-> UTF-16 Helpers
 * ========================================================================= */

static size_t utf8_to_utf16(const char *src, size_t srcLen, JSChar **outBuf) {
    size_t cap = srcLen + 1;
    JSChar *dst = (JSChar *)malloc(cap * sizeof(JSChar));
    if (!dst) {
        *outBuf = NULL;
        return 0;
    }
    size_t outLen = 0;
    size_t i = 0;
    while (i < srcLen) {
        unsigned char c = (unsigned char)src[i];
        uint32_t cp = 0;
        if (c < 0x80) {
            cp = c;
            i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < srcLen) {
            cp = ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(src[i + 1] & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < srcLen) {
            cp = ((uint32_t)(c & 0x0F) << 12) |
                 ((uint32_t)(src[i + 1] & 0x3F) << 6) |
                 (uint32_t)(src[i + 2] & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < srcLen) {
            cp = ((uint32_t)(c & 0x07) << 18) |
                 ((uint32_t)(src[i + 1] & 0x3F) << 12) |
                 ((uint32_t)(src[i + 2] & 0x3F) << 6) |
                 (uint32_t)(src[i + 3] & 0x3F);
            i += 4;
        } else {
            cp = 0xFFFD;
            i += 1;
        }
        if (outLen + 2 >= cap) {
            cap = cap * 2 + 4;
            JSChar *ndst = (JSChar *)realloc(dst, cap * sizeof(JSChar));
            if (!ndst) {
                free(dst);
                *outBuf = NULL;
                return 0;
            }
            dst = ndst;
        }
        if (cp <= 0xFFFF) {
            dst[outLen++] = (JSChar)cp;
        } else {
            cp -= 0x10000;
            dst[outLen++] = (JSChar)(0xD800 + (cp >> 10));
            dst[outLen++] = (JSChar)(0xDC00 + (cp & 0x3FF));
        }
    }
    dst[outLen] = 0;
    *outBuf = dst;
    return outLen;
}

static size_t utf16_to_utf8(const JSChar *src, size_t srcLen, char **outBuf) {
    size_t cap = srcLen * 3 + 1;
    char *dst = (char *)malloc(cap);
    if (!dst) {
        *outBuf = NULL;
        return 0;
    }
    size_t outLen = 0;
    for (size_t i = 0; i < srcLen; i++) {
        uint32_t cp = src[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < srcLen) {
            uint32_t lo = src[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                i++;
            }
        }
        if (outLen + 5 >= cap) {
            cap = cap * 2 + 8;
            char *ndst = (char *)realloc(dst, cap);
            if (!ndst) {
                free(dst);
                *outBuf = NULL;
                return 0;
            }
            dst = ndst;
        }
        if (cp < 0x80) {
            dst[outLen++] = (char)cp;
        } else if (cp < 0x800) {
            dst[outLen++] = (char)(0xC0 | (cp >> 6));
            dst[outLen++] = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            dst[outLen++] = (char)(0xE0 | (cp >> 12));
            dst[outLen++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[outLen++] = (char)(0x80 | (cp & 0x3F));
        } else {
            dst[outLen++] = (char)(0xF0 | (cp >> 18));
            dst[outLen++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            dst[outLen++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[outLen++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    dst[outLen] = '\0';
    *outBuf = dst;
    return outLen;
}

/* =========================================================================
 * Value Boxing & Exception Helpers
 * ========================================================================= */

static struct OpaqueJSContext *jsc_ctx(JSContextRef ctx) {
    return (struct OpaqueJSContext *)(uintptr_t)ctx;
}

static JSCValueBox *jsc_box_from_ref(JSValueRef ref) {
    if (!ref) return NULL;
    JSCValueBox *b = (JSCValueBox *)(uintptr_t)ref;
    if (b->magic != JSC_VALUE_BOX_MAGIC) return NULL;
    return b;
}

static JSValue jsc_unwrap(JSValueRef ref) {
    JSCValueBox *b = jsc_box_from_ref(ref);
    if (!b) return JS_UNDEFINED;
    return b->val;
}

/* Takes ownership of qval (caller transfers 1 ref). */
static JSValueRef jsc_box_take(struct OpaqueJSContext *c, JSValue qval) {
    if (!c) return NULL;
    JSCValueBox *b = (JSCValueBox *)calloc(1, sizeof(JSCValueBox));
    if (!b) {
        JS_FreeValue(c->qctx, qval);
        return NULL;
    }
    b->magic = JSC_VALUE_BOX_MAGIC;
    b->ctx = c;
    b->val = qval;
    b->protectCount = 0;
    b->isGlobalObject = false;
    b->next = c->boxesHead;
    if (c->boxesHead) c->boxesHead->prev = b;
    c->boxesHead = b;
    return (JSValueRef)b;
}

static JSValueRef jsc_box_dup(struct OpaqueJSContext *c, JSValueConst qval) {
    if (!c) return NULL;
    return jsc_box_take(c, JS_DupValue(c->qctx, qval));
}

static void jsc_capture_exception(struct OpaqueJSContext *c, JSValueRef *exception) {
    JSValue exc = JS_GetException(c->qctx);
    if (exception) {
        *exception = jsc_box_take(c, exc);
    } else {
        JS_FreeValue(c->qctx, exc);
    }
}

void _JSCDrainMicrotasks(JSContextRef ctx) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !c->group || !c->group->rt) return;
    JSContext *jobCtx = NULL;
    int rc;
    int guard = 0;
    while ((rc = JS_ExecutePendingJob(c->group->rt, &jobCtx)) > 0 && guard++ < 100000) {
        /* keep draining */
    }
}

static JSCObjectOpaque *jsc_get_opaque_from_val(struct OpaqueJSContextGroup *g, JSValueConst val) {
    if (!g || !JS_IsObject(val)) return NULL;
    void *p = JS_GetOpaque(val, g->plainClassID);
    if (p) return (JSCObjectOpaque *)p;
    p = JS_GetOpaque(val, g->exoticClassID);
    if (p) return (JSCObjectOpaque *)p;
    p = JS_GetOpaque(val, g->funcClassID);
    if (p) return (JSCObjectOpaque *)p;
    return NULL;
}

static JSCObjectOpaque *jsc_get_opaque(JSObjectRef obj) {
    JSCValueBox *b = jsc_box_from_ref(obj);
    if (!b) return NULL;
    if (b->finalizingOpaque) return b->finalizingOpaque;
    if (!b->ctx || !b->ctx->group) return NULL;
    return jsc_get_opaque_from_val(b->ctx->group, b->val);
}

/* =========================================================================
 * Strings (JSStringRef)
 * ========================================================================= */

JSStringRef JSStringCreateWithCharacters(const JSChar *chars, size_t numChars) {
    struct OpaqueJSString *s = (struct OpaqueJSString *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    atomic_init(&s->refCount, 1);
    s->length = numChars;
    s->chars = (JSChar *)malloc((numChars + 1) * sizeof(JSChar));
    if (!s->chars) {
        free(s);
        return NULL;
    }
    if (numChars > 0 && chars) {
        memcpy(s->chars, chars, numChars * sizeof(JSChar));
    }
    s->chars[numChars] = 0;
    s->utf8Len = utf16_to_utf8(s->chars, s->length, &s->utf8);
    return s;
}

JSStringRef JSStringCreateWithUTF8CString(const char *string) {
    if (!string) string = "";
    struct OpaqueJSString *s = (struct OpaqueJSString *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    atomic_init(&s->refCount, 1);
    size_t len = strlen(string);
    s->utf8 = (char *)malloc(len + 1);
    if (!s->utf8) {
        free(s);
        return NULL;
    }
    memcpy(s->utf8, string, len + 1);
    s->utf8Len = len;
    s->length = utf8_to_utf16(string, len, &s->chars);
    return s;
}

JSStringRef JSStringRetain(JSStringRef string) {
    if (!string) return NULL;
    atomic_fetch_add(&string->refCount, 1);
    return string;
}

void JSStringRelease(JSStringRef string) {
    if (!string) return;
    if (atomic_fetch_sub(&string->refCount, 1) == 1) {
        free(string->chars);
        free(string->utf8);
        free(string);
    }
}

size_t JSStringGetLength(JSStringRef string) {
    return string ? string->length : 0;
}

const JSChar *JSStringGetCharactersPtr(JSStringRef string) {
    return string ? string->chars : NULL;
}

size_t JSStringGetMaximumUTF8CStringSize(JSStringRef string) {
    if (!string) return 0;
    return string->length * 3 + 1;
}

size_t JSStringGetUTF8CString(JSStringRef string, char *buffer, size_t bufferSize) {
    if (!string || !buffer || bufferSize == 0) return 0;
    size_t toCopy = string->utf8Len;
    if (toCopy >= bufferSize) toCopy = bufferSize - 1;
    memcpy(buffer, string->utf8, toCopy);
    buffer[toCopy] = '\0';
    return toCopy + 1;
}

bool JSStringIsEqual(JSStringRef a, JSStringRef b) {
    if (a == b) return true;
    if (!a || !b) return false;
    if (a->length != b->length) return false;
    return memcmp(a->chars, b->chars, a->length * sizeof(JSChar)) == 0;
}

bool JSStringIsEqualToUTF8CString(JSStringRef a, const char *b) {
    if (!a || !b) return false;
    return strcmp(a->utf8, b) == 0;
}

static JSStringRef jsc_string_from_qjs(JSContext *qctx, JSValueConst val) {
    size_t len = 0;
    const uint16_t *u16 = JS_ToCStringLenUTF16(qctx, &len, val);
    if (!u16) return JSStringCreateWithUTF8CString("");
    JSStringRef s = JSStringCreateWithCharacters(u16, len);
    JS_FreeCStringUTF16(qctx, u16);
    return s;
}

/* =========================================================================
 * Property Name Arrays
 * ========================================================================= */

static struct OpaqueJSPropertyNameArray *jsc_prop_array_create(void) {
    struct OpaqueJSPropertyNameArray *arr = (struct OpaqueJSPropertyNameArray *)calloc(1, sizeof(*arr));
    if (!arr) return NULL;
    atomic_init(&arr->refCount, 1);
    return arr;
}

static void jsc_prop_array_add(struct OpaqueJSPropertyNameArray *arr, JSStringRef name) {
    if (!arr || !name) return;
    for (size_t i = 0; i < arr->count; i++) {
        if (JSStringIsEqual(arr->names[i], name)) return;
    }
    if (arr->count >= arr->capacity) {
        size_t ncap = arr->capacity ? arr->capacity * 2 : 16;
        JSStringRef *nn = (JSStringRef *)realloc(arr->names, ncap * sizeof(JSStringRef));
        if (!nn) return;
        arr->names = nn;
        arr->capacity = ncap;
    }
    arr->names[arr->count++] = JSStringRetain(name);
}

JSPropertyNameArrayRef JSPropertyNameArrayRetain(JSPropertyNameArrayRef array) {
    if (!array) return NULL;
    atomic_fetch_add(&array->refCount, 1);
    return array;
}

void JSPropertyNameArrayRelease(JSPropertyNameArrayRef array) {
    if (!array) return;
    if (atomic_fetch_sub(&array->refCount, 1) == 1) {
        for (size_t i = 0; i < array->count; i++) {
            JSStringRelease(array->names[i]);
        }
        free(array->names);
        free(array);
    }
}

size_t JSPropertyNameArrayGetCount(JSPropertyNameArrayRef array) {
    return array ? array->count : 0;
}

JSStringRef JSPropertyNameArrayGetNameAtIndex(JSPropertyNameArrayRef array, size_t index) {
    if (!array || index >= array->count) return NULL;
    return array->names[index];
}

void JSPropertyNameAccumulatorAddName(JSPropertyNameAccumulatorRef accumulator, JSStringRef propertyName) {
    if (!accumulator || !accumulator->arr || !propertyName) return;
    jsc_prop_array_add(accumulator->arr, propertyName);
}

/* =========================================================================
 * Custom JSClass Support & QuickJS Class Callbacks
 * ========================================================================= */

const JSClassDefinition kJSClassDefinitionEmpty = { 0 };

JSClassRef JSClassCreate(const JSClassDefinition *definition) {
    struct OpaqueJSClass *cls = (struct OpaqueJSClass *)calloc(1, sizeof(*cls));
    if (!cls) return NULL;
    atomic_init(&cls->refCount, 1);
    if (definition) {
        cls->def = *definition;
        if (definition->className) {
            cls->classNameCopy = strdup(definition->className);
            cls->def.className = cls->classNameCopy;
        }
        if (definition->parentClass) {
            JSClassRetain(definition->parentClass);
        }
        if (definition->staticValues) {
            size_t n = 0;
            while (definition->staticValues[n].name != NULL) n++;
            if (n > 0) {
                cls->staticValuesCopy = (JSStaticValue *)calloc(n + 1, sizeof(JSStaticValue));
                for (size_t i = 0; i < n; i++) {
                    cls->staticValuesCopy[i] = definition->staticValues[i];
                    cls->staticValuesCopy[i].name = strdup(definition->staticValues[i].name);
                }
                cls->staticValuesCount = n;
                cls->def.staticValues = cls->staticValuesCopy;
            }
        }
        if (definition->staticFunctions) {
            size_t n = 0;
            while (definition->staticFunctions[n].name != NULL) n++;
            if (n > 0) {
                cls->staticFunctionsCopy = (JSStaticFunction *)calloc(n + 1, sizeof(JSStaticFunction));
                for (size_t i = 0; i < n; i++) {
                    cls->staticFunctionsCopy[i] = definition->staticFunctions[i];
                    cls->staticFunctionsCopy[i].name = strdup(definition->staticFunctions[i].name);
                }
                cls->staticFunctionsCount = n;
                cls->def.staticFunctions = cls->staticFunctionsCopy;
            }
        }
    }
    return cls;
}

JSClassRef JSClassRetain(JSClassRef jsClass) {
    if (!jsClass) return NULL;
    atomic_fetch_add(&jsClass->refCount, 1);
    return jsClass;
}

void JSClassRelease(JSClassRef jsClass) {
    if (!jsClass) return;
    if (atomic_fetch_sub(&jsClass->refCount, 1) == 1) {
        if (jsClass->def.parentClass) {
            JSClassRelease(jsClass->def.parentClass);
        }
        free(jsClass->classNameCopy);
        if (jsClass->staticValuesCopy) {
            for (size_t i = 0; i < jsClass->staticValuesCount; i++) {
                free((void *)jsClass->staticValuesCopy[i].name);
            }
            free(jsClass->staticValuesCopy);
        }
        if (jsClass->staticFunctionsCopy) {
            for (size_t i = 0; i < jsClass->staticFunctionsCount; i++) {
                free((void *)jsClass->staticFunctionsCopy[i].name);
            }
            free(jsClass->staticFunctionsCopy);
        }
        free(jsClass);
    }
}

static void jsc_qjs_finalizer(JSRuntime *rt, JSValueConst val) {
    JSClassID cid = 0;
    JSCObjectOpaque *op = (JSCObjectOpaque *)JS_GetAnyOpaque(val, &cid);
    if (!op) return;

    if (op->jsClass) {
        JSCValueBox tmpBox;
        memset(&tmpBox, 0, sizeof(tmpBox));
        tmpBox.magic = JSC_VALUE_BOX_MAGIC;
        tmpBox.ctx = op->ctx;
        tmpBox.val = (JSValue)val;
        tmpBox.finalizingOpaque = op;

        for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
            if (cls->def.finalize) {
                cls->def.finalize((JSObjectRef)&tmpBox);
            }
        }
        JSClassRelease(op->jsClass);
    }
    if (op->userDataFinalizer && op->userData) {
        op->userDataFinalizer(op->userData);
    }
    if (!JS_IsUndefined(op->backingObj)) {
        JS_FreeValueRT(rt, op->backingObj);
    }
    free(op);
}

static void jsc_qjs_gc_mark(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func) {
    JSClassID cid = 0;
    JSCObjectOpaque *op = (JSCObjectOpaque *)JS_GetAnyOpaque(val, &cid);
    if (!op) return;
    if (!JS_IsUndefined(op->backingObj)) {
        JS_MarkValue(rt, op->backingObj, mark_func);
    }
}

static JSValue jsc_qjs_call(JSContext *qctx, JSValueConst func_obj, JSValueConst this_val,
                            int argc, JSValueConst *argv, int flags) {
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return JS_UNDEFINED;
    JSCObjectOpaque *op = jsc_get_opaque_from_val(c->group, func_obj);
    if (!op) return JS_UNDEFINED;

    JSObjectRef funcRef = (JSObjectRef)jsc_box_dup(c, func_obj);
    JSValueRef *argRefs = NULL;
    if (argc > 0) {
        argRefs = (JSValueRef *)malloc((size_t)argc * sizeof(JSValueRef));
        for (int i = 0; i < argc; i++) {
            argRefs[i] = jsc_box_dup(c, argv[i]);
        }
    }
    JSValueRef exc = NULL;
    JSValue result = JS_UNDEFINED;

    if ((flags & JS_CALL_FLAG_CONSTRUCTOR) != 0) {
        JSObjectCallAsConstructorCallback ctorCb = op->ctorCb;
        if (!ctorCb && op->jsClass) {
            for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
                if (cls->def.callAsConstructor) {
                    ctorCb = cls->def.callAsConstructor;
                    break;
                }
            }
        }
        if (ctorCb) {
            JSObjectRef resObj = ctorCb(c, funcRef, (size_t)argc, argRefs, &exc);
            if (exc) {
                result = JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
            } else if (resObj) {
                result = JS_DupValue(qctx, jsc_unwrap(resObj));
            }
        }
    } else {
        JSObjectCallAsFunctionCallback funcCb = op->funcCb;
        if (!funcCb && op->jsClass) {
            for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
                if (cls->def.callAsFunction) {
                    funcCb = cls->def.callAsFunction;
                    break;
                }
            }
        }
        if (funcCb) {
            JSObjectRef thisRef = JS_IsObject(this_val)
                ? (JSObjectRef)jsc_box_dup(c, this_val)
                : JSContextGetGlobalObject(c);
            JSValueRef resVal = funcCb(c, funcRef, thisRef, (size_t)argc, argRefs, &exc);
            if (exc) {
                result = JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
            } else if (resVal) {
                result = JS_DupValue(qctx, jsc_unwrap(resVal));
            }
        }
    }

    free(argRefs);
    return result;
}

static JSValue jsc_static_getter_trampoline(JSContext *qctx, JSValueConst this_val,
                                            int argc, JSValueConst *argv, int magic,
                                            JSValueConst *func_data) {
    (void)argc; (void)argv; (void)magic;
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return JS_UNDEFINED;
    int64_t ptrVal = 0;
    JS_ToBigInt64(qctx, &ptrVal, func_data[0]);
    const JSStaticValue *sv = (const JSStaticValue *)(uintptr_t)ptrVal;
    if (!sv || !sv->getProperty) return JS_UNDEFINED;
    JSObjectRef thisRef = (JSObjectRef)jsc_box_dup(c, this_val);
    JSStringRef propName = JSStringCreateWithUTF8CString(sv->name);
    JSValueRef exc = NULL;
    JSValueRef res = sv->getProperty(c, thisRef, propName, &exc);
    JSStringRelease(propName);
    if (exc) return JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
    return res ? JS_DupValue(qctx, jsc_unwrap(res)) : JS_UNDEFINED;
}

static JSValue jsc_static_setter_trampoline(JSContext *qctx, JSValueConst this_val,
                                            int argc, JSValueConst *argv, int magic,
                                            JSValueConst *func_data) {
    (void)magic;
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return JS_UNDEFINED;
    int64_t ptrVal = 0;
    JS_ToBigInt64(qctx, &ptrVal, func_data[0]);
    const JSStaticValue *sv = (const JSStaticValue *)(uintptr_t)ptrVal;
    if (!sv || !sv->setProperty) return JS_UNDEFINED;
    JSObjectRef thisRef = (JSObjectRef)jsc_box_dup(c, this_val);
    JSStringRef propName = JSStringCreateWithUTF8CString(sv->name);
    JSValueRef valRef = (argc > 0) ? jsc_box_dup(c, argv[0]) : JSValueMakeUndefined(c);
    JSValueRef exc = NULL;
    sv->setProperty(c, thisRef, propName, valRef, &exc);
    JSStringRelease(propName);
    if (exc) return JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
    return JS_UNDEFINED;
}

static JSValue jsc_static_func_trampoline(JSContext *qctx, JSValueConst this_val,
                                          int argc, JSValueConst *argv, int magic,
                                          JSValueConst *func_data) {
    (void)magic;
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return JS_UNDEFINED;
    int64_t ptrVal = 0;
    JS_ToBigInt64(qctx, &ptrVal, func_data[0]);
    const JSStaticFunction *sf = (const JSStaticFunction *)(uintptr_t)ptrVal;
    if (!sf || !sf->callAsFunction) return JS_UNDEFINED;
    JSObjectRef thisRef = JS_IsObject(this_val)
        ? (JSObjectRef)jsc_box_dup(c, this_val)
        : JSContextGetGlobalObject(c);
    JSValueRef *argRefs = NULL;
    if (argc > 0) {
        argRefs = (JSValueRef *)malloc((size_t)argc * sizeof(JSValueRef));
        for (int i = 0; i < argc; i++) {
            argRefs[i] = jsc_box_dup(c, argv[i]);
        }
    }
    JSValueRef exc = NULL;
    JSValueRef res = sf->callAsFunction(c, NULL, thisRef, (size_t)argc, argRefs, &exc);
    free(argRefs);
    if (exc) return JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
    return res ? JS_DupValue(qctx, jsc_unwrap(res)) : JS_UNDEFINED;
}

static void jsc_install_static_members(struct OpaqueJSContext *c, JSValue obj, struct OpaqueJSClass *cls) {
    if (!cls) return;
    if (cls->def.parentClass) {
        jsc_install_static_members(c, obj, cls->def.parentClass);
    }
    for (size_t i = 0; i < cls->staticValuesCount; i++) {
        const JSStaticValue *sv = &cls->staticValuesCopy[i];
        JSAtom atom = JS_NewAtom(c->qctx, sv->name);
        JSValue ptrData = JS_NewBigInt64(c->qctx, (int64_t)(uintptr_t)sv);
        JSValue getter = sv->getProperty
            ? JS_NewCFunctionData(c->qctx, jsc_static_getter_trampoline, 0, 0, 1, &ptrData)
            : JS_UNDEFINED;
        JSValue setter = (sv->setProperty && !(sv->attributes & kJSPropertyAttributeReadOnly))
            ? JS_NewCFunctionData(c->qctx, jsc_static_setter_trampoline, 1, 0, 1, &ptrData)
            : JS_UNDEFINED;
        JS_FreeValue(c->qctx, ptrData);
        int flags = 0;
        if (!(sv->attributes & kJSPropertyAttributeDontEnum)) flags |= JS_PROP_ENUMERABLE;
        if (!(sv->attributes & kJSPropertyAttributeDontDelete)) flags |= JS_PROP_CONFIGURABLE;
        JS_DefinePropertyGetSet(c->qctx, obj, atom, getter, setter, flags);
        JS_FreeAtom(c->qctx, atom);
    }
    for (size_t i = 0; i < cls->staticFunctionsCount; i++) {
        const JSStaticFunction *sf = &cls->staticFunctionsCopy[i];
        JSAtom atom = JS_NewAtom(c->qctx, sf->name);
        JSValue ptrData = JS_NewBigInt64(c->qctx, (int64_t)(uintptr_t)sf);
        JSValue fn = JS_NewCFunctionData(c->qctx, jsc_static_func_trampoline, 0, 0, 1, &ptrData);
        JS_FreeValue(c->qctx, ptrData);
        int flags = 0;
        if (!(sf->attributes & kJSPropertyAttributeReadOnly)) flags |= JS_PROP_WRITABLE;
        if (!(sf->attributes & kJSPropertyAttributeDontEnum)) flags |= JS_PROP_ENUMERABLE;
        if (!(sf->attributes & kJSPropertyAttributeDontDelete)) flags |= JS_PROP_CONFIGURABLE;
        JS_DefinePropertyValue(c->qctx, obj, atom, fn, flags);
        JS_FreeAtom(c->qctx, atom);
    }
}

static JSValue jsc_exotic_get_property(JSContext *qctx, JSValueConst obj, JSAtom atom, JSValueConst receiver) {
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return JS_UNDEFINED;
    JSCObjectOpaque *op = jsc_get_opaque_from_val(c->group, obj);
    if (!op) return JS_UNDEFINED;

    const char *cname = JS_AtomToCString(qctx, atom);
    if (cname) {
        JSStringRef propName = JSStringCreateWithUTF8CString(cname);
        JSObjectRef objRef = (JSObjectRef)jsc_box_dup(c, obj);
        for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
            if (cls->def.getProperty) {
                JSValueRef exc = NULL;
                JSValueRef val = cls->def.getProperty(c, objRef, propName, &exc);
                if (exc) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
                }
                if (val) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return JS_DupValue(qctx, jsc_unwrap(val));
                }
            }
            for (size_t i = 0; i < cls->staticValuesCount; i++) {
                if (strcmp(cls->staticValuesCopy[i].name, cname) == 0 && cls->staticValuesCopy[i].getProperty) {
                    JSValueRef exc = NULL;
                    JSValueRef val = cls->staticValuesCopy[i].getProperty(c, objRef, propName, &exc);
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    if (exc) return JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
                    return val ? JS_DupValue(qctx, jsc_unwrap(val)) : JS_UNDEFINED;
                }
            }
            for (size_t i = 0; i < cls->staticFunctionsCount; i++) {
                if (strcmp(cls->staticFunctionsCopy[i].name, cname) == 0 && cls->staticFunctionsCopy[i].callAsFunction) {
                    JSValue ptrData = JS_NewBigInt64(qctx, (int64_t)(uintptr_t)&cls->staticFunctionsCopy[i]);
                    JSValue fn = JS_NewCFunctionData(qctx, jsc_static_func_trampoline, 0, 0, 1, &ptrData);
                    JS_FreeValue(qctx, ptrData);
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return fn;
                }
            }
        }
        JSStringRelease(propName);
        JS_FreeCString(qctx, cname);
    }

    if (!JS_IsUndefined(op->backingObj)) {
        int has = JS_HasProperty(qctx, op->backingObj, atom);
        if (has > 0) {
            return JS_GetProperty(qctx, op->backingObj, atom);
        }
    }

    JSValue proto = JS_GetPrototype(qctx, obj);
    if (JS_IsObject(proto)) {
        JSValue r = JS_GetProperty(qctx, proto, atom);
        JS_FreeValue(qctx, proto);
        return r;
    }
    JS_FreeValue(qctx, proto);
    return JS_UNDEFINED;
}

static int jsc_exotic_set_property(JSContext *qctx, JSValueConst obj, JSAtom atom,
                                   JSValueConst value, JSValueConst receiver, int flags) {
    (void)receiver; (void)flags;
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return 0;
    JSCObjectOpaque *op = jsc_get_opaque_from_val(c->group, obj);
    if (!op) return 0;

    const char *cname = JS_AtomToCString(qctx, atom);
    if (cname) {
        JSStringRef propName = JSStringCreateWithUTF8CString(cname);
        JSObjectRef objRef = (JSObjectRef)jsc_box_dup(c, obj);
        JSValueRef valRef = jsc_box_dup(c, value);
        for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
            if (cls->def.setProperty) {
                JSValueRef exc = NULL;
                bool handled = cls->def.setProperty(c, objRef, propName, valRef, &exc);
                if (exc) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
                    return -1;
                }
                if (handled) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return 1;
                }
            }
            for (size_t i = 0; i < cls->staticValuesCount; i++) {
                if (strcmp(cls->staticValuesCopy[i].name, cname) == 0) {
                    if (cls->staticValuesCopy[i].attributes & kJSPropertyAttributeReadOnly) {
                        JSStringRelease(propName);
                        JS_FreeCString(qctx, cname);
                        return 0;
                    }
                    if (cls->staticValuesCopy[i].setProperty) {
                        JSValueRef exc = NULL;
                        bool handled = cls->staticValuesCopy[i].setProperty(c, objRef, propName, valRef, &exc);
                        JSStringRelease(propName);
                        JS_FreeCString(qctx, cname);
                        if (exc) {
                            JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
                            return -1;
                        }
                        return handled ? 1 : 0;
                    }
                }
            }
        }
        JSStringRelease(propName);
        JS_FreeCString(qctx, cname);
    }

    if (!JS_IsUndefined(op->backingObj)) {
        return JS_SetProperty(qctx, op->backingObj, atom, JS_DupValue(qctx, value));
    }
    return 0;
}

static int jsc_exotic_has_property(JSContext *qctx, JSValueConst obj, JSAtom atom) {
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return 0;
    JSCObjectOpaque *op = jsc_get_opaque_from_val(c->group, obj);
    if (!op) return 0;

    const char *cname = JS_AtomToCString(qctx, atom);
    if (cname) {
        JSStringRef propName = JSStringCreateWithUTF8CString(cname);
        JSObjectRef objRef = (JSObjectRef)jsc_box_dup(c, obj);
        for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
            if (cls->def.hasProperty) {
                if (cls->def.hasProperty(c, objRef, propName)) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return 1;
                }
            } else if (cls->def.getProperty) {
                JSValueRef exc = NULL;
                JSValueRef v = cls->def.getProperty(c, objRef, propName, &exc);
                if (v) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return 1;
                }
            }
            for (size_t i = 0; i < cls->staticValuesCount; i++) {
                if (strcmp(cls->staticValuesCopy[i].name, cname) == 0) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return 1;
                }
            }
            for (size_t i = 0; i < cls->staticFunctionsCount; i++) {
                if (strcmp(cls->staticFunctionsCopy[i].name, cname) == 0) {
                    JSStringRelease(propName);
                    JS_FreeCString(qctx, cname);
                    return 1;
                }
            }
        }
        JSStringRelease(propName);
        JS_FreeCString(qctx, cname);
    }

    if (!JS_IsUndefined(op->backingObj) && JS_HasProperty(qctx, op->backingObj, atom) > 0) {
        return 1;
    }
    JSValue proto = JS_GetPrototype(qctx, obj);
    int res = JS_IsObject(proto) ? JS_HasProperty(qctx, proto, atom) : 0;
    JS_FreeValue(qctx, proto);
    return res;
}

static int jsc_exotic_delete_property(JSContext *qctx, JSValueConst obj, JSAtom atom) {
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) return 0;
    JSCObjectOpaque *op = jsc_get_opaque_from_val(c->group, obj);
    if (!op) return 0;

    const char *cname = JS_AtomToCString(qctx, atom);
    if (cname) {
        JSStringRef propName = JSStringCreateWithUTF8CString(cname);
        JSObjectRef objRef = (JSObjectRef)jsc_box_dup(c, obj);
        for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
            if (cls->def.deleteProperty) {
                JSValueRef exc = NULL;
                bool del = cls->def.deleteProperty(c, objRef, propName, &exc);
                JSStringRelease(propName);
                JS_FreeCString(qctx, cname);
                if (exc) {
                    JS_Throw(qctx, JS_DupValue(qctx, jsc_unwrap(exc)));
                    return -1;
                }
                if (del) return 1;
            }
        }
        JSStringRelease(propName);
        JS_FreeCString(qctx, cname);
    }
    if (!JS_IsUndefined(op->backingObj)) {
        return JS_DeleteProperty(qctx, op->backingObj, atom, 0);
    }
    return 1;
}

static int jsc_exotic_get_own_property_names(JSContext *qctx, JSPropertyEnum **ptab,
                                             uint32_t *plen, JSValueConst obj) {
    struct OpaqueJSContext *c = (struct OpaqueJSContext *)JS_GetContextOpaque(qctx);
    if (!c) {
        *ptab = NULL;
        *plen = 0;
        return 0;
    }
    JSCObjectOpaque *op = jsc_get_opaque_from_val(c->group, obj);
    if (!op) {
        *ptab = NULL;
        *plen = 0;
        return 0;
    }

    struct OpaqueJSPropertyNameArray *arr = jsc_prop_array_create();
    struct OpaqueJSPropertyNameAccumulator acc = { .arr = arr };
    JSObjectRef objRef = (JSObjectRef)jsc_box_dup(c, obj);

    for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
        if (cls->def.getPropertyNames) {
            cls->def.getPropertyNames(c, objRef, &acc);
        }
        for (size_t i = 0; i < cls->staticValuesCount; i++) {
            if (!(cls->staticValuesCopy[i].attributes & kJSPropertyAttributeDontEnum)) {
                JSStringRef s = JSStringCreateWithUTF8CString(cls->staticValuesCopy[i].name);
                jsc_prop_array_add(arr, s);
                JSStringRelease(s);
            }
        }
        for (size_t i = 0; i < cls->staticFunctionsCount; i++) {
            if (!(cls->staticFunctionsCopy[i].attributes & kJSPropertyAttributeDontEnum)) {
                JSStringRef s = JSStringCreateWithUTF8CString(cls->staticFunctionsCopy[i].name);
                jsc_prop_array_add(arr, s);
                JSStringRelease(s);
            }
        }
    }

    if (!JS_IsUndefined(op->backingObj)) {
        JSPropertyEnum *btab = NULL;
        uint32_t blen = 0;
        if (JS_GetOwnPropertyNames(qctx, &btab, &blen, op->backingObj, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0) {
            for (uint32_t i = 0; i < blen; i++) {
                const char *bn = JS_AtomToCString(qctx, btab[i].atom);
                if (bn) {
                    JSStringRef s = JSStringCreateWithUTF8CString(bn);
                    jsc_prop_array_add(arr, s);
                    JSStringRelease(s);
                    JS_FreeCString(qctx, bn);
                }
                JS_FreeAtom(qctx, btab[i].atom);
            }
            js_free(qctx, btab);
        }
    }

    JSPropertyEnum *tab = NULL;
    if (arr->count > 0) {
        tab = (JSPropertyEnum *)js_malloc(qctx, arr->count * sizeof(JSPropertyEnum));
        if (!tab) {
            JSPropertyNameArrayRelease(arr);
            return -1;
        }
        for (size_t i = 0; i < arr->count; i++) {
            tab[i].is_enumerable = true;
            tab[i].atom = JS_NewAtom(qctx, arr->names[i]->utf8);
        }
    }
    *ptab = tab;
    *plen = (uint32_t)arr->count;
    JSPropertyNameArrayRelease(arr);
    return 0;
}

static JSClassExoticMethods g_exotic_methods = {
    .get_own_property = NULL,
    .get_own_property_names = jsc_exotic_get_own_property_names,
    .delete_property = jsc_exotic_delete_property,
    .define_own_property = NULL,
    .has_property = jsc_exotic_has_property,
    .get_property = jsc_exotic_get_property,
    .set_property = jsc_exotic_set_property,
};

/* =========================================================================
 * Context Groups & Global Contexts
 * ========================================================================= */

JSContextGroupRef JSContextGroupCreate(void) {
    struct OpaqueJSContextGroup *g = (struct OpaqueJSContextGroup *)calloc(1, sizeof(*g));
    if (!g) return NULL;
    atomic_init(&g->refCount, 1);
    g->rt = JS_NewRuntime();
    if (!g->rt) {
        free(g);
        return NULL;
    }

    JS_NewClassID(g->rt, &g->plainClassID);
    JSClassDef plainDef = {
        .class_name = "JSCPlainObject",
        .finalizer = jsc_qjs_finalizer,
        .gc_mark = jsc_qjs_gc_mark,
        .call = NULL,
        .exotic = NULL,
    };
    JS_NewClass(g->rt, g->plainClassID, &plainDef);

    JS_NewClassID(g->rt, &g->exoticClassID);
    JSClassDef exoticDef = {
        .class_name = "JSCExoticObject",
        .finalizer = jsc_qjs_finalizer,
        .gc_mark = jsc_qjs_gc_mark,
        .call = jsc_qjs_call,
        .exotic = &g_exotic_methods,
    };
    JS_NewClass(g->rt, g->exoticClassID, &exoticDef);

    JS_NewClassID(g->rt, &g->funcClassID);
    JSClassDef funcDef = {
        .class_name = "JSCFunctionObject",
        .finalizer = jsc_qjs_finalizer,
        .gc_mark = jsc_qjs_gc_mark,
        .call = jsc_qjs_call,
        .exotic = NULL,
    };
    JS_NewClass(g->rt, g->funcClassID, &funcDef);

    return g;
}

JSContextGroupRef JSContextGroupRetain(JSContextGroupRef group) {
    if (!group) return NULL;
    struct OpaqueJSContextGroup *g = (struct OpaqueJSContextGroup *)(uintptr_t)group;
    atomic_fetch_add(&g->refCount, 1);
    return group;
}

void JSContextGroupRelease(JSContextGroupRef group) {
    if (!group) return;
    struct OpaqueJSContextGroup *g = (struct OpaqueJSContextGroup *)(uintptr_t)group;
    if (atomic_fetch_sub(&g->refCount, 1) == 1) {
        if (g->rt) JS_FreeRuntime(g->rt);
        free(g);
    }
}

JSGlobalContextRef JSGlobalContextCreateInGroup(JSContextGroupRef group, JSClassRef globalObjectClass) {
    struct OpaqueJSContextGroup *g = NULL;
    if (group) {
        JSContextGroupRetain(group);
        g = (struct OpaqueJSContextGroup *)(uintptr_t)group;
    } else {
        g = (struct OpaqueJSContextGroup *)(uintptr_t)JSContextGroupCreate();
    }
    if (!g) return NULL;

    struct OpaqueJSContext *c = (struct OpaqueJSContext *)calloc(1, sizeof(*c));
    if (!c) {
        JSContextGroupRelease(g);
        return NULL;
    }
    atomic_init(&c->refCount, 1);
    c->group = g;
    c->qctx = JS_NewContext(g->rt);
    if (!c->qctx) {
        free(c);
        JSContextGroupRelease(g);
        return NULL;
    }
    JS_SetContextOpaque(c->qctx, c);

    JSValue globalObj = JS_GetGlobalObject(c->qctx);
    JSCValueBox *gbox = (JSCValueBox *)(uintptr_t)jsc_box_take(c, globalObj);
    gbox->isGlobalObject = true;
    c->globalBox = gbox;

    if (globalObjectClass) {
        jsc_install_static_members(c, globalObj, globalObjectClass);
        if (globalObjectClass->def.initialize) {
            globalObjectClass->def.initialize(c, (JSObjectRef)gbox);
        }
    }

    return c;
}

JSGlobalContextRef JSGlobalContextCreate(JSClassRef globalObjectClass) {
    return JSGlobalContextCreateInGroup(NULL, globalObjectClass);
}

JSGlobalContextRef JSGlobalContextRetain(JSGlobalContextRef ctx) {
    if (!ctx) return NULL;
    atomic_fetch_add(&ctx->refCount, 1);
    return ctx;
}

void JSGlobalContextRelease(JSGlobalContextRef ctx) {
    if (!ctx) return;
    if (atomic_fetch_sub(&ctx->refCount, 1) == 1) {
        if (ctx->name) JSStringRelease(ctx->name);
        JSCValueBox *b = ctx->boxesHead;
        while (b) {
            JSCValueBox *next = b->next;
            JS_FreeValue(ctx->qctx, b->val);
            b->magic = 0;
            free(b);
            b = next;
        }
        ctx->boxesHead = NULL;
        ctx->globalBox = NULL;
        JS_FreeContext(ctx->qctx);
        JSContextGroupRelease(ctx->group);
        free(ctx);
    }
}

JSObjectRef JSContextGetGlobalObject(JSContextRef ctx) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    return c ? (JSObjectRef)c->globalBox : NULL;
}

JSContextGroupRef JSContextGetGroup(JSContextRef ctx) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    return c ? c->group : NULL;
}

JSGlobalContextRef JSContextGetGlobalContext(JSContextRef ctx) {
    return jsc_ctx(ctx);
}

JSStringRef JSGlobalContextCopyName(JSGlobalContextRef ctx) {
    if (!ctx || !ctx->name) return NULL;
    return JSStringRetain(ctx->name);
}

void JSGlobalContextSetName(JSGlobalContextRef ctx, JSStringRef name) {
    if (!ctx) return;
    if (ctx->name) JSStringRelease(ctx->name);
    ctx->name = name ? JSStringRetain(name) : NULL;
}

/* =========================================================================
 * Script Evaluation, Syntax Check & GC
 * ========================================================================= */

JSValueRef JSEvaluateScript(JSContextRef ctx, JSStringRef script, JSObjectRef thisObject,
                            JSStringRef sourceURL, int startingLineNumber, JSValueRef *exception) {
    (void)startingLineNumber;
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !script) return NULL;
    const char *filename = (sourceURL && sourceURL->utf8) ? sourceURL->utf8 : "<eval>";

    c->evalDepth++;
    JSValue res;
    if (thisObject) {
        res = JS_EvalThis(c->qctx, jsc_unwrap(thisObject), script->utf8, script->utf8Len,
                          filename, JS_EVAL_TYPE_GLOBAL);
    } else {
        res = JS_Eval(c->qctx, script->utf8, script->utf8Len, filename, JS_EVAL_TYPE_GLOBAL);
    }
    c->evalDepth--;

    if (JS_IsException(res)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }

    if (c->evalDepth == 0) {
        _JSCDrainMicrotasks(ctx);
    }

    return jsc_box_take(c, res);
}

bool JSCheckScriptSyntax(JSContextRef ctx, JSStringRef script, JSStringRef sourceURL,
                         int startingLineNumber, JSValueRef *exception) {
    (void)startingLineNumber;
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !script) return false;
    const char *filename = (sourceURL && sourceURL->utf8) ? sourceURL->utf8 : "<syntax>";
    JSValue res = JS_Eval(c->qctx, script->utf8, script->utf8Len, filename,
                          JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(res)) {
        jsc_capture_exception(c, exception);
        return false;
    }
    JS_FreeValue(c->qctx, res);
    return true;
}

void JSGarbageCollect(JSContextRef ctx) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return;
    /* Release unprotected boxes so unreachable QuickJS objects drop refcount to 0
     * and invoke custom JSClass finalizers deterministically. */
    JSCValueBox *b = c->boxesHead;
    while (b) {
        JSCValueBox *next = b->next;
        if (b->protectCount == 0 && !b->isGlobalObject) {
            if (b->prev) b->prev->next = b->next;
            else c->boxesHead = b->next;
            if (b->next) b->next->prev = b->prev;
            JS_FreeValue(c->qctx, b->val);
            b->magic = 0;
            free(b);
        }
        b = next;
    }
    JS_RunGC(c->group->rt);
}

/* =========================================================================
 * Values: Types, Predicates, Comparisons, Makers, Conversions, JSON
 * ========================================================================= */

JSType JSValueGetType(JSContextRef ctx, JSValueRef value) {
    (void)ctx;
    JSValue v = jsc_unwrap(value);
    if (JS_IsUndefined(v)) return kJSTypeUndefined;
    if (JS_IsNull(v)) return kJSTypeNull;
    if (JS_IsBool(v)) return kJSTypeBoolean;
    if (JS_IsNumber(v)) return kJSTypeNumber;
    if (JS_IsString(v)) return kJSTypeString;
    if (JS_IsSymbol(v)) return kJSTypeSymbol;
    if (JS_IsBigInt(v)) return kJSTypeBigInt;
    if (JS_IsObject(v)) return kJSTypeObject;
    return kJSTypeUndefined;
}

bool JSValueIsUndefined(JSContextRef ctx, JSValueRef value) { return JSValueGetType(ctx, value) == kJSTypeUndefined; }
bool JSValueIsNull(JSContextRef ctx, JSValueRef value)      { return JSValueGetType(ctx, value) == kJSTypeNull; }
bool JSValueIsBoolean(JSContextRef ctx, JSValueRef value)   { return JSValueGetType(ctx, value) == kJSTypeBoolean; }
bool JSValueIsNumber(JSContextRef ctx, JSValueRef value)    { return JSValueGetType(ctx, value) == kJSTypeNumber; }
bool JSValueIsString(JSContextRef ctx, JSValueRef value)    { return JSValueGetType(ctx, value) == kJSTypeString; }
bool JSValueIsSymbol(JSContextRef ctx, JSValueRef value)    { return JSValueGetType(ctx, value) == kJSTypeSymbol; }
bool JSValueIsBigInt(JSContextRef ctx, JSValueRef value)    { return JSValueGetType(ctx, value) == kJSTypeBigInt; }
bool JSValueIsObject(JSContextRef ctx, JSValueRef value)    { return JSValueGetType(ctx, value) == kJSTypeObject; }

bool JSValueIsObjectOfClass(JSContextRef ctx, JSValueRef value, JSClassRef jsClass) {
    (void)ctx;
    if (!value || !jsClass) return false;
    JSCObjectOpaque *op = jsc_get_opaque((JSObjectRef)(uintptr_t)value);
    if (!op || !op->jsClass) return false;
    for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
        if (cls == jsClass) return true;
    }
    return false;
}

bool JSValueIsArray(JSContextRef ctx, JSValueRef value) {
    (void)ctx;
    return JS_IsArray(jsc_unwrap(value));
}

bool JSValueIsDate(JSContextRef ctx, JSValueRef value) {
    (void)ctx;
    return JS_IsDate(jsc_unwrap(value));
}

bool JSValueIsEqual(JSContextRef ctx, JSValueRef a, JSValueRef b, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return false;
    int rc = JS_IsEqual(c->qctx, jsc_unwrap(a), jsc_unwrap(b));
    if (rc < 0) {
        jsc_capture_exception(c, exception);
        return false;
    }
    return rc != 0;
}

bool JSValueIsStrictEqual(JSContextRef ctx, JSValueRef a, JSValueRef b) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return false;
    return JS_IsStrictEqual(c->qctx, jsc_unwrap(a), jsc_unwrap(b));
}

bool JSValueIsInstanceOfConstructor(JSContextRef ctx, JSValueRef value, JSObjectRef constructor, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !constructor) return false;
    JSCObjectOpaque *op = jsc_get_opaque(constructor);
    if (op && op->jsClass) {
        for (struct OpaqueJSClass *cls = op->jsClass; cls != NULL; cls = cls->def.parentClass) {
            if (cls->def.hasInstance) {
                return cls->def.hasInstance(ctx, constructor, value, exception);
            }
        }
    }
    int rc = JS_IsInstanceOf(c->qctx, jsc_unwrap(value), jsc_unwrap(constructor));
    if (rc < 0) {
        jsc_capture_exception(c, exception);
        return false;
    }
    return rc != 0;
}

JSValueRef JSValueMakeUndefined(JSContextRef ctx) {
    return jsc_box_take(jsc_ctx(ctx), JS_UNDEFINED);
}

JSValueRef JSValueMakeNull(JSContextRef ctx) {
    return jsc_box_take(jsc_ctx(ctx), JS_NULL);
}

JSValueRef JSValueMakeBoolean(JSContextRef ctx, bool boolean) {
    return jsc_box_take(jsc_ctx(ctx), JS_NewBool(jsc_ctx(ctx)->qctx, boolean));
}

JSValueRef JSValueMakeNumber(JSContextRef ctx, double number) {
    return jsc_box_take(jsc_ctx(ctx), JS_NewFloat64(jsc_ctx(ctx)->qctx, number));
}

JSValueRef JSValueMakeString(JSContextRef ctx, JSStringRef string) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    if (!string) return jsc_box_take(c, JS_NewStringLen(c->qctx, "", 0));
    return jsc_box_take(c, JS_NewStringUTF16(c->qctx, string->chars, string->length));
}

JSValueRef JSValueMakeSymbol(JSContextRef ctx, JSStringRef description) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue global = JS_GetGlobalObject(c->qctx);
    JSValue symCtor = JS_GetPropertyStr(c->qctx, global, "Symbol");
    JSValue arg = description ? JS_NewStringUTF16(c->qctx, description->chars, description->length) : JS_UNDEFINED;
    JSValue sym = JS_Call(c->qctx, symCtor, JS_UNDEFINED, description ? 1 : 0, &arg);
    JS_FreeValue(c->qctx, arg);
    JS_FreeValue(c->qctx, symCtor);
    JS_FreeValue(c->qctx, global);
    if (JS_IsException(sym)) {
        JS_FreeValue(c->qctx, JS_GetException(c->qctx));
        return JSValueMakeUndefined(ctx);
    }
    return jsc_box_take(c, sym);
}

JSValueRef JSValueMakeFromJSONString(JSContextRef ctx, JSStringRef string) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !string) return NULL;
    JSValue v = JS_ParseJSON(c->qctx, string->utf8, string->utf8Len, "<json>");
    if (JS_IsException(v)) {
        JS_FreeValue(c->qctx, JS_GetException(c->qctx));
        return NULL;
    }
    return jsc_box_take(c, v);
}

JSStringRef JSValueCreateJSONString(JSContextRef ctx, JSValueRef value, unsigned indent, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    if (indent > 10) indent = 10;
    JSValue space = indent > 0 ? JS_NewInt32(c->qctx, (int32_t)indent) : JS_UNDEFINED;
    JSValue str = JS_JSONStringify(c->qctx, jsc_unwrap(value), JS_UNDEFINED, space);
    JS_FreeValue(c->qctx, space);
    if (JS_IsException(str)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    if (JS_IsUndefined(str)) {
        JS_FreeValue(c->qctx, str);
        return NULL;
    }
    JSStringRef out = jsc_string_from_qjs(c->qctx, str);
    JS_FreeValue(c->qctx, str);
    return out;
}

bool JSValueToBoolean(JSContextRef ctx, JSValueRef value) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return false;
    int r = JS_ToBool(c->qctx, jsc_unwrap(value));
    return r > 0;
}

double JSValueToNumber(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NAN;
    double d = NAN;
    if (JS_ToFloat64(c->qctx, &d, jsc_unwrap(value)) < 0) {
        jsc_capture_exception(c, exception);
        return NAN;
    }
    return d;
}

int32_t JSValueToInt32(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return 0;
    int32_t v = 0;
    if (JS_ToInt32(c->qctx, &v, jsc_unwrap(value)) < 0) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    return v;
}

uint32_t JSValueToUInt32(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return 0;
    uint32_t v = 0;
    if (JS_ToUint32(c->qctx, &v, jsc_unwrap(value)) < 0) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    return v;
}

int64_t JSValueToInt64(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return 0;
    int64_t v = 0;
    if (JS_ToInt64Ext(c->qctx, &v, jsc_unwrap(value)) < 0) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    return v;
}

uint64_t JSValueToUInt64(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    return (uint64_t)JSValueToInt64(ctx, value, exception);
}

JSStringRef JSValueToStringCopy(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue str = JS_ToString(c->qctx, jsc_unwrap(value));
    if (JS_IsException(str)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    JSStringRef out = jsc_string_from_qjs(c->qctx, str);
    JS_FreeValue(c->qctx, str);
    return out;
}

JSObjectRef JSValueToObject(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue v = jsc_unwrap(value);
    if (JS_IsObject(v)) return (JSObjectRef)jsc_box_dup(c, v);
    if (JS_IsNull(v) || JS_IsUndefined(v)) {
        JS_ThrowTypeError(c->qctx, "Cannot convert undefined or null to object");
        jsc_capture_exception(c, exception);
        return NULL;
    }
    JSValue global = JS_GetGlobalObject(c->qctx);
    JSValue objCtor = JS_GetPropertyStr(c->qctx, global, "Object");
    JSValue res = JS_Call(c->qctx, objCtor, JS_UNDEFINED, 1, &v);
    JS_FreeValue(c->qctx, objCtor);
    JS_FreeValue(c->qctx, global);
    if (JS_IsException(res)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, res);
}

void JSValueProtect(JSContextRef ctx, JSValueRef value) {
    (void)ctx;
    JSCValueBox *b = jsc_box_from_ref(value);
    if (b) b->protectCount++;
}

void JSValueUnprotect(JSContextRef ctx, JSValueRef value) {
    (void)ctx;
    JSCValueBox *b = jsc_box_from_ref(value);
    if (b && b->protectCount > 0) b->protectCount--;
}

/* =========================================================================
 * Objects, Functions, Constructors, Built-in Makers, Properties
 * ========================================================================= */

static bool jsc_class_needs_exotic(struct OpaqueJSClass *cls) {
    for (; cls != NULL; cls = cls->def.parentClass) {
        if (cls->def.getProperty || cls->def.setProperty || cls->def.hasProperty ||
            cls->def.deleteProperty || cls->def.getPropertyNames) {
            return true;
        }
    }
    return false;
}

static bool jsc_class_is_callable(struct OpaqueJSClass *cls, bool *isCtorOut) {
    bool callable = false;
    bool isCtor = false;
    for (; cls != NULL; cls = cls->def.parentClass) {
        if (cls->def.callAsFunction) callable = true;
        if (cls->def.callAsConstructor) {
            callable = true;
            isCtor = true;
        }
    }
    if (isCtorOut) *isCtorOut = isCtor;
    return callable;
}

static void jsc_run_initialize_chain(struct OpaqueJSContext *c, struct OpaqueJSClass *cls, JSObjectRef obj) {
    if (!cls) return;
    if (cls->def.parentClass) jsc_run_initialize_chain(c, cls->def.parentClass, obj);
    if (cls->def.initialize) cls->def.initialize(c, obj);
}

JSObjectRef JSObjectMake(JSContextRef ctx, JSClassRef jsClass, void *data) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;

    if (!jsClass) {
        return (JSObjectRef)jsc_box_take(c, JS_NewObject(c->qctx));
    }

    bool needsExotic = jsc_class_needs_exotic(jsClass);
    bool isCtor = false;
    bool isCallable = jsc_class_is_callable(jsClass, &isCtor);

    JSClassID cid = needsExotic ? c->group->exoticClassID
                  : (isCallable ? c->group->funcClassID : c->group->plainClassID);

    JSValue qobj = JS_NewObjectClass(c->qctx, (int)cid);
    if (JS_IsException(qobj)) {
        JS_FreeValue(c->qctx, JS_GetException(c->qctx));
        return NULL;
    }

    JSCObjectOpaque *op = (JSCObjectOpaque *)calloc(1, sizeof(*op));
    op->ctx = c;
    op->jsClass = JSClassRetain(jsClass);
    op->privateData = data;
    op->backingObj = needsExotic ? JS_NewObject(c->qctx) : JS_UNDEFINED;
    JS_SetOpaque(qobj, op);

    if (isCtor) {
        JS_SetConstructorBit(c->qctx, qobj, true);
    }
    if (!needsExotic) {
        jsc_install_static_members(c, qobj, jsClass);
    }

    JSObjectRef objRef = (JSObjectRef)jsc_box_take(c, qobj);
    jsc_run_initialize_chain(c, jsClass, objRef);
    return objRef;
}

JSObjectRef _JSCMakeCallbackFunctionWithUserData(
    JSContextRef ctx,
    const char *name,
    JSObjectCallAsFunctionCallback cb,
    void *userData,
    JSCUserDataFinalizer finalizer) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue qobj = JS_NewObjectClass(c->qctx, (int)c->group->funcClassID);
    JSCObjectOpaque *op = (JSCObjectOpaque *)calloc(1, sizeof(*op));
    op->ctx = c;
    op->funcCb = cb;
    op->backingObj = JS_UNDEFINED;
    op->userData = userData;
    op->userDataFinalizer = finalizer;
    JS_SetOpaque(qobj, op);

    JSValue global = JS_GetGlobalObject(c->qctx);
    JSValue fnCtor = JS_GetPropertyStr(c->qctx, global, "Function");
    JSValue fnProto = JS_GetPropertyStr(c->qctx, fnCtor, "prototype");
    JS_SetPrototype(c->qctx, qobj, fnProto);
    JS_FreeValue(c->qctx, fnProto);
    JS_FreeValue(c->qctx, fnCtor);
    JS_FreeValue(c->qctx, global);

    if (name) {
        JS_DefinePropertyValueStr(c->qctx, qobj, "name", JS_NewString(c->qctx, name), JS_PROP_CONFIGURABLE);
    }
    return (JSObjectRef)jsc_box_take(c, qobj);
}

void *_JSCFunctionGetUserData(JSObjectRef funcObj) {
    JSCObjectOpaque *op = jsc_get_opaque(funcObj);
    return op ? op->userData : NULL;
}

bool _JSCDefineAccessorProperty(JSContextRef ctx, JSObjectRef obj, const char *name,
                                JSObjectRef getter, JSObjectRef setter) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !obj || !name) return false;
    JSAtom atom = JS_NewAtom(c->qctx, name);
    JSValue g = getter ? JS_DupValue(c->qctx, jsc_unwrap(getter)) : JS_UNDEFINED;
    JSValue s = setter ? JS_DupValue(c->qctx, jsc_unwrap(setter)) : JS_UNDEFINED;
    int rc = JS_DefinePropertyGetSet(c->qctx, jsc_unwrap(obj), atom, g, s,
                                     JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
    JS_FreeAtom(c->qctx, atom);
    return rc >= 0;
}

JSClassRef _JSCObjectGetClass(JSObjectRef obj) {
    JSCObjectOpaque *op = jsc_get_opaque(obj);
    return op ? op->jsClass : NULL;
}

JSObjectRef JSObjectMakeFunctionWithCallback(JSContextRef ctx, JSStringRef name,
                                             JSObjectCallAsFunctionCallback callAsFunction) {
    return _JSCMakeCallbackFunctionWithUserData(ctx, name ? name->utf8 : NULL, callAsFunction, NULL, NULL);
}

JSObjectRef JSObjectMakeConstructor(JSContextRef ctx, JSClassRef jsClass,
                                    JSObjectCallAsConstructorCallback callAsConstructor) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue qobj = JS_NewObjectClass(c->qctx, (int)c->group->funcClassID);
    JSCObjectOpaque *op = (JSCObjectOpaque *)calloc(1, sizeof(*op));
    op->ctx = c;
    op->jsClass = jsClass ? JSClassRetain(jsClass) : NULL;
    op->ctorCb = callAsConstructor;
    op->backingObj = JS_UNDEFINED;
    JS_SetOpaque(qobj, op);
    JS_SetConstructorBit(c->qctx, qobj, true);
    JSValue proto = JS_NewObject(c->qctx);
    JS_DefinePropertyValueStr(c->qctx, qobj, "prototype", proto, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    return (JSObjectRef)jsc_box_take(c, qobj);
}

JSObjectRef JSObjectMakeArray(JSContextRef ctx, size_t argumentCount,
                              const JSValueRef arguments[], JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue arr = JS_NewArray(c->qctx);
    if (JS_IsException(arr)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    for (size_t i = 0; i < argumentCount; i++) {
        JS_DefinePropertyValueUint32(c->qctx, arr, (uint32_t)i,
                                     JS_DupValue(c->qctx, jsc_unwrap(arguments[i])),
                                     JS_PROP_C_W_E);
    }
    return (JSObjectRef)jsc_box_take(c, arr);
}

static JSObjectRef jsc_construct_builtin(struct OpaqueJSContext *c, const char *ctorName,
                                         size_t argc, const JSValueRef argv[], JSValueRef *exception) {
    JSValue global = JS_GetGlobalObject(c->qctx);
    JSValue ctor = JS_GetPropertyStr(c->qctx, global, ctorName);
    JS_FreeValue(c->qctx, global);
    JSValue *qargs = NULL;
    if (argc > 0) {
        qargs = (JSValue *)malloc(argc * sizeof(JSValue));
        for (size_t i = 0; i < argc; i++) qargs[i] = jsc_unwrap(argv[i]);
    }
    JSValue res = JS_CallConstructor(c->qctx, ctor, (int)argc, qargs);
    free(qargs);
    JS_FreeValue(c->qctx, ctor);
    if (JS_IsException(res)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, res);
}

JSObjectRef JSObjectMakeDate(JSContextRef ctx, size_t argumentCount,
                             const JSValueRef arguments[], JSValueRef *exception) {
    return jsc_construct_builtin(jsc_ctx(ctx), "Date", argumentCount, arguments, exception);
}

JSObjectRef JSObjectMakeError(JSContextRef ctx, size_t argumentCount,
                              const JSValueRef arguments[], JSValueRef *exception) {
    return jsc_construct_builtin(jsc_ctx(ctx), "Error", argumentCount, arguments, exception);
}

JSObjectRef JSObjectMakeRegExp(JSContextRef ctx, size_t argumentCount,
                               const JSValueRef arguments[], JSValueRef *exception) {
    return jsc_construct_builtin(jsc_ctx(ctx), "RegExp", argumentCount, arguments, exception);
}

JSObjectRef JSObjectMakeDeferredPromise(JSContextRef ctx, JSObjectRef *resolve,
                                        JSObjectRef *reject, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSValue funcs[2] = { JS_UNDEFINED, JS_UNDEFINED };
    JSValue promise = JS_NewPromiseCapability(c->qctx, funcs);
    if (JS_IsException(promise)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    if (resolve) *resolve = (JSObjectRef)jsc_box_take(c, funcs[0]);
    else JS_FreeValue(c->qctx, funcs[0]);
    if (reject) *reject = (JSObjectRef)jsc_box_take(c, funcs[1]);
    else JS_FreeValue(c->qctx, funcs[1]);
    return (JSObjectRef)jsc_box_take(c, promise);
}

JSObjectRef JSObjectMakeFunction(JSContextRef ctx, JSStringRef name, unsigned parameterCount,
                                 const JSStringRef parameterNames[], JSStringRef body,
                                 JSStringRef sourceURL, int startingLineNumber, JSValueRef *exception) {
    (void)sourceURL; (void)startingLineNumber;
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !body) return NULL;
    size_t total = parameterCount + 1;
    JSValue *qargs = (JSValue *)malloc(total * sizeof(JSValue));
    for (unsigned i = 0; i < parameterCount; i++) {
        qargs[i] = parameterNames[i]
            ? JS_NewStringUTF16(c->qctx, parameterNames[i]->chars, parameterNames[i]->length)
            : JS_NewString(c->qctx, "");
    }
    qargs[parameterCount] = JS_NewStringUTF16(c->qctx, body->chars, body->length);
    JSValue global = JS_GetGlobalObject(c->qctx);
    JSValue fnCtor = JS_GetPropertyStr(c->qctx, global, "Function");
    JS_FreeValue(c->qctx, global);
    JSValue fn = JS_CallConstructor(c->qctx, fnCtor, (int)total, qargs);
    JS_FreeValue(c->qctx, fnCtor);
    for (size_t i = 0; i < total; i++) JS_FreeValue(c->qctx, qargs[i]);
    free(qargs);
    if (JS_IsException(fn)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    if (name) {
        JS_DefinePropertyValueStr(c->qctx, fn, "name",
                                  JS_NewStringUTF16(c->qctx, name->chars, name->length),
                                  JS_PROP_CONFIGURABLE);
    }
    return (JSObjectRef)jsc_box_take(c, fn);
}

JSValueRef JSObjectGetPrototype(JSContextRef ctx, JSObjectRef object) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return JSValueMakeNull(ctx);
    JSValue p = JS_GetPrototype(c->qctx, jsc_unwrap(object));
    if (JS_IsException(p)) {
        JS_FreeValue(c->qctx, JS_GetException(c->qctx));
        return JSValueMakeNull(ctx);
    }
    return jsc_box_take(c, p);
}

void JSObjectSetPrototype(JSContextRef ctx, JSObjectRef object, JSValueRef value) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return;
    int rc = JS_SetPrototype(c->qctx, jsc_unwrap(object), jsc_unwrap(value));
    if (rc < 0) JS_FreeValue(c->qctx, JS_GetException(c->qctx));
}

bool JSObjectHasProperty(JSContextRef ctx, JSObjectRef object, JSStringRef propertyName) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object || !propertyName) return false;
    JSAtom atom = JS_NewAtom(c->qctx, propertyName->utf8);
    int rc = JS_HasProperty(c->qctx, jsc_unwrap(object), atom);
    JS_FreeAtom(c->qctx, atom);
    if (rc < 0) {
        JS_FreeValue(c->qctx, JS_GetException(c->qctx));
        return false;
    }
    return rc != 0;
}

JSValueRef JSObjectGetProperty(JSContextRef ctx, JSObjectRef object,
                               JSStringRef propertyName, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object || !propertyName) return JSValueMakeUndefined(ctx);
    JSAtom atom = JS_NewAtom(c->qctx, propertyName->utf8);
    JSValue v = JS_GetProperty(c->qctx, jsc_unwrap(object), atom);
    JS_FreeAtom(c->qctx, atom);
    if (JS_IsException(v)) {
        jsc_capture_exception(c, exception);
        return JSValueMakeUndefined(ctx);
    }
    return jsc_box_take(c, v);
}

void JSObjectSetProperty(JSContextRef ctx, JSObjectRef object, JSStringRef propertyName,
                         JSValueRef value, JSPropertyAttributes attributes, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object || !propertyName) return;
    JSAtom atom = JS_NewAtom(c->qctx, propertyName->utf8);
    int rc;
    if (attributes == kJSPropertyAttributeNone) {
        rc = JS_SetProperty(c->qctx, jsc_unwrap(object), atom, JS_DupValue(c->qctx, jsc_unwrap(value)));
    } else {
        int flags = JS_PROP_THROW;
        if (!(attributes & kJSPropertyAttributeReadOnly)) flags |= JS_PROP_WRITABLE;
        if (!(attributes & kJSPropertyAttributeDontEnum)) flags |= JS_PROP_ENUMERABLE;
        if (!(attributes & kJSPropertyAttributeDontDelete)) flags |= JS_PROP_CONFIGURABLE;
        rc = JS_DefinePropertyValue(c->qctx, jsc_unwrap(object), atom,
                                    JS_DupValue(c->qctx, jsc_unwrap(value)), flags);
    }
    JS_FreeAtom(c->qctx, atom);
    if (rc < 0) jsc_capture_exception(c, exception);
}

bool JSObjectDeleteProperty(JSContextRef ctx, JSObjectRef object,
                            JSStringRef propertyName, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object || !propertyName) return false;
    JSAtom atom = JS_NewAtom(c->qctx, propertyName->utf8);
    int rc = JS_DeleteProperty(c->qctx, jsc_unwrap(object), atom, 0);
    JS_FreeAtom(c->qctx, atom);
    if (rc < 0) {
        jsc_capture_exception(c, exception);
        return false;
    }
    return rc != 0;
}

bool JSObjectHasPropertyForKey(JSContextRef ctx, JSObjectRef object,
                               JSValueRef propertyKey, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return false;
    JSAtom atom = JS_ValueToAtom(c->qctx, jsc_unwrap(propertyKey));
    if (atom == JS_ATOM_NULL) {
        jsc_capture_exception(c, exception);
        return false;
    }
    int rc = JS_HasProperty(c->qctx, jsc_unwrap(object), atom);
    JS_FreeAtom(c->qctx, atom);
    if (rc < 0) {
        jsc_capture_exception(c, exception);
        return false;
    }
    return rc != 0;
}

JSValueRef JSObjectGetPropertyForKey(JSContextRef ctx, JSObjectRef object,
                                     JSValueRef propertyKey, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return JSValueMakeUndefined(ctx);
    JSAtom atom = JS_ValueToAtom(c->qctx, jsc_unwrap(propertyKey));
    if (atom == JS_ATOM_NULL) {
        jsc_capture_exception(c, exception);
        return JSValueMakeUndefined(ctx);
    }
    JSValue v = JS_GetProperty(c->qctx, jsc_unwrap(object), atom);
    JS_FreeAtom(c->qctx, atom);
    if (JS_IsException(v)) {
        jsc_capture_exception(c, exception);
        return JSValueMakeUndefined(ctx);
    }
    return jsc_box_take(c, v);
}

void JSObjectSetPropertyForKey(JSContextRef ctx, JSObjectRef object, JSValueRef propertyKey,
                               JSValueRef value, JSPropertyAttributes attributes, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return;
    JSAtom atom = JS_ValueToAtom(c->qctx, jsc_unwrap(propertyKey));
    if (atom == JS_ATOM_NULL) {
        jsc_capture_exception(c, exception);
        return;
    }
    int rc;
    if (attributes == kJSPropertyAttributeNone) {
        rc = JS_SetProperty(c->qctx, jsc_unwrap(object), atom, JS_DupValue(c->qctx, jsc_unwrap(value)));
    } else {
        int flags = JS_PROP_THROW;
        if (!(attributes & kJSPropertyAttributeReadOnly)) flags |= JS_PROP_WRITABLE;
        if (!(attributes & kJSPropertyAttributeDontEnum)) flags |= JS_PROP_ENUMERABLE;
        if (!(attributes & kJSPropertyAttributeDontDelete)) flags |= JS_PROP_CONFIGURABLE;
        rc = JS_DefinePropertyValue(c->qctx, jsc_unwrap(object), atom,
                                    JS_DupValue(c->qctx, jsc_unwrap(value)), flags);
    }
    JS_FreeAtom(c->qctx, atom);
    if (rc < 0) jsc_capture_exception(c, exception);
}

bool JSObjectDeletePropertyForKey(JSContextRef ctx, JSObjectRef object,
                                  JSValueRef propertyKey, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return false;
    JSAtom atom = JS_ValueToAtom(c->qctx, jsc_unwrap(propertyKey));
    if (atom == JS_ATOM_NULL) {
        jsc_capture_exception(c, exception);
        return false;
    }
    int rc = JS_DeleteProperty(c->qctx, jsc_unwrap(object), atom, 0);
    JS_FreeAtom(c->qctx, atom);
    if (rc < 0) {
        jsc_capture_exception(c, exception);
        return false;
    }
    return rc != 0;
}

JSValueRef JSObjectGetPropertyAtIndex(JSContextRef ctx, JSObjectRef object,
                                      unsigned propertyIndex, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return JSValueMakeUndefined(ctx);
    JSValue v = JS_GetPropertyUint32(c->qctx, jsc_unwrap(object), propertyIndex);
    if (JS_IsException(v)) {
        jsc_capture_exception(c, exception);
        return JSValueMakeUndefined(ctx);
    }
    return jsc_box_take(c, v);
}

void JSObjectSetPropertyAtIndex(JSContextRef ctx, JSObjectRef object, unsigned propertyIndex,
                                JSValueRef value, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return;
    int rc = JS_SetPropertyUint32(c->qctx, jsc_unwrap(object), propertyIndex,
                                  JS_DupValue(c->qctx, jsc_unwrap(value)));
    if (rc < 0) jsc_capture_exception(c, exception);
}

void *JSObjectGetPrivate(JSObjectRef object) {
    JSCObjectOpaque *op = jsc_get_opaque(object);
    return op ? op->privateData : NULL;
}

bool JSObjectSetPrivate(JSObjectRef object, void *data) {
    JSCObjectOpaque *op = jsc_get_opaque(object);
    if (!op) return false;
    op->privateData = data;
    return true;
}

bool JSObjectIsFunction(JSContextRef ctx, JSObjectRef object) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return false;
    return JS_IsFunction(c->qctx, jsc_unwrap(object));
}

JSValueRef JSObjectCallAsFunction(JSContextRef ctx, JSObjectRef object, JSObjectRef thisObject,
                                  size_t argumentCount, const JSValueRef arguments[], JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return NULL;
    JSValue *qargs = NULL;
    if (argumentCount > 0) {
        qargs = (JSValue *)malloc(argumentCount * sizeof(JSValue));
        for (size_t i = 0; i < argumentCount; i++) qargs[i] = jsc_unwrap(arguments[i]);
    }
    JSValue qthis = thisObject ? jsc_unwrap(thisObject) : JS_UNDEFINED;
    c->evalDepth++;
    JSValue res = JS_Call(c->qctx, jsc_unwrap(object), qthis, (int)argumentCount, qargs);
    c->evalDepth--;
    free(qargs);
    if (JS_IsException(res)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    if (c->evalDepth == 0) {
        _JSCDrainMicrotasks(ctx);
    }
    return jsc_box_take(c, res);
}

bool JSObjectIsConstructor(JSContextRef ctx, JSObjectRef object) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return false;
    return JS_IsConstructor(c->qctx, jsc_unwrap(object));
}

JSObjectRef JSObjectCallAsConstructor(JSContextRef ctx, JSObjectRef object,
                                      size_t argumentCount, const JSValueRef arguments[], JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return NULL;
    JSValue *qargs = NULL;
    if (argumentCount > 0) {
        qargs = (JSValue *)malloc(argumentCount * sizeof(JSValue));
        for (size_t i = 0; i < argumentCount; i++) qargs[i] = jsc_unwrap(arguments[i]);
    }
    c->evalDepth++;
    JSValue res = JS_CallConstructor(c->qctx, jsc_unwrap(object), (int)argumentCount, qargs);
    c->evalDepth--;
    free(qargs);
    if (JS_IsException(res)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    if (c->evalDepth == 0) {
        _JSCDrainMicrotasks(ctx);
    }
    return (JSObjectRef)jsc_box_take(c, res);
}

JSPropertyNameArrayRef JSObjectCopyPropertyNames(JSContextRef ctx, JSObjectRef object) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    struct OpaqueJSPropertyNameArray *arr = jsc_prop_array_create();
    if (!c || !object) return arr;
    JSPropertyEnum *tab = NULL;
    uint32_t len = 0;
    if (JS_GetOwnPropertyNames(c->qctx, &tab, &len, jsc_unwrap(object),
                               JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0) {
        for (uint32_t i = 0; i < len; i++) {
            const char *cname = JS_AtomToCString(c->qctx, tab[i].atom);
            if (cname) {
                JSStringRef s = JSStringCreateWithUTF8CString(cname);
                jsc_prop_array_add(arr, s);
                JSStringRelease(s);
                JS_FreeCString(c->qctx, cname);
            }
            JS_FreeAtom(c->qctx, tab[i].atom);
        }
        js_free(c->qctx, tab);
    }
    return arr;
}

/* =========================================================================
 * Typed Arrays & ArrayBuffers
 * ========================================================================= */

static int jsc_to_qjs_ta_type(JSTypedArrayType t) {
    switch (t) {
        case kJSTypedArrayTypeInt8Array:         return JS_TYPED_ARRAY_INT8;
        case kJSTypedArrayTypeInt16Array:        return JS_TYPED_ARRAY_INT16;
        case kJSTypedArrayTypeInt32Array:        return JS_TYPED_ARRAY_INT32;
        case kJSTypedArrayTypeUint8Array:        return JS_TYPED_ARRAY_UINT8;
        case kJSTypedArrayTypeUint8ClampedArray: return JS_TYPED_ARRAY_UINT8C;
        case kJSTypedArrayTypeUint16Array:       return JS_TYPED_ARRAY_UINT16;
        case kJSTypedArrayTypeUint32Array:       return JS_TYPED_ARRAY_UINT32;
        case kJSTypedArrayTypeFloat32Array:      return JS_TYPED_ARRAY_FLOAT32;
        case kJSTypedArrayTypeFloat64Array:      return JS_TYPED_ARRAY_FLOAT64;
        case kJSTypedArrayTypeBigInt64Array:     return JS_TYPED_ARRAY_BIG_INT64;
        case kJSTypedArrayTypeBigUint64Array:    return JS_TYPED_ARRAY_BIG_UINT64;
        default:                                 return -1;
    }
}

static JSTypedArrayType qjs_to_jsc_ta_type(int t) {
    switch (t) {
        case JS_TYPED_ARRAY_INT8:       return kJSTypedArrayTypeInt8Array;
        case JS_TYPED_ARRAY_INT16:      return kJSTypedArrayTypeInt16Array;
        case JS_TYPED_ARRAY_INT32:      return kJSTypedArrayTypeInt32Array;
        case JS_TYPED_ARRAY_UINT8:      return kJSTypedArrayTypeUint8Array;
        case JS_TYPED_ARRAY_UINT8C:     return kJSTypedArrayTypeUint8ClampedArray;
        case JS_TYPED_ARRAY_UINT16:     return kJSTypedArrayTypeUint16Array;
        case JS_TYPED_ARRAY_UINT32:     return kJSTypedArrayTypeUint32Array;
        case JS_TYPED_ARRAY_FLOAT32:    return kJSTypedArrayTypeFloat32Array;
        case JS_TYPED_ARRAY_FLOAT64:    return kJSTypedArrayTypeFloat64Array;
        case JS_TYPED_ARRAY_BIG_INT64:  return kJSTypedArrayTypeBigInt64Array;
        case JS_TYPED_ARRAY_BIG_UINT64: return kJSTypedArrayTypeBigUint64Array;
        default:                        return kJSTypedArrayTypeNone;
    }
}

static void *jsc_ab_realloc_trampoline(JSRuntime *rt, void *opaque, void *ptr, size_t size) {
    (void)rt;
    JSCArrayBufferDeallocCtx *dc = (JSCArrayBufferDeallocCtx *)opaque;
    if (size == 0) {
        if (dc) {
            if (dc->deallocator) dc->deallocator(ptr, dc->deallocatorContext);
            free(dc);
        }
        return NULL;
    }
    return NULL; /* External no-copy buffers are non-resizable */
}

JSTypedArrayType JSValueGetTypedArrayType(JSContextRef ctx, JSValueRef value, JSValueRef *exception) {
    (void)ctx; (void)exception;
    JSValue v = jsc_unwrap(value);
    if (!JS_IsObject(v)) return kJSTypedArrayTypeNone;
    if (JS_IsArrayBuffer(v)) return kJSTypedArrayTypeArrayBuffer;
    int qt = JS_GetTypedArrayType(v);
    if (qt < 0) return kJSTypedArrayTypeNone;
    return qjs_to_jsc_ta_type(qt);
}

JSObjectRef JSObjectMakeTypedArray(JSContextRef ctx, JSTypedArrayType arrayType,
                                   size_t length, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    int qt = jsc_to_qjs_ta_type(arrayType);
    if (qt < 0) return NULL;
    JSValue lenVal = JS_NewInt64(c->qctx, (int64_t)length);
    JSValue ta = JS_NewTypedArray(c->qctx, 1, &lenVal, (JSTypedArrayEnum)qt);
    JS_FreeValue(c->qctx, lenVal);
    if (JS_IsException(ta)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, ta);
}

JSObjectRef JSObjectMakeArrayBufferWithBytesNoCopy(JSContextRef ctx, void *bytes, size_t byteLength,
                                                   JSTypedArrayBytesDeallocator bytesDeallocator,
                                                   void *deallocatorContext, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c) return NULL;
    JSCArrayBufferDeallocCtx *dc = NULL;
    if (bytesDeallocator) {
        dc = (JSCArrayBufferDeallocCtx *)calloc(1, sizeof(*dc));
        dc->deallocator = bytesDeallocator;
        dc->deallocatorContext = deallocatorContext;
    }
    JSValue ab = JS_NewArrayBuffer(c->qctx, (uint8_t *)bytes, byteLength, 0,
                                   dc ? jsc_ab_realloc_trampoline : NULL, dc, false);
    if (JS_IsException(ab)) {
        free(dc);
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, ab);
}

JSObjectRef JSObjectMakeTypedArrayWithArrayBuffer(JSContextRef ctx, JSTypedArrayType arrayType,
                                                  JSObjectRef buffer, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !buffer) return NULL;
    int qt = jsc_to_qjs_ta_type(arrayType);
    if (qt < 0) return NULL;
    JSValue ab = jsc_unwrap(buffer);
    JSValue ta = JS_NewTypedArray(c->qctx, 1, &ab, (JSTypedArrayEnum)qt);
    if (JS_IsException(ta)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, ta);
}

JSObjectRef JSObjectMakeTypedArrayWithArrayBufferAndOffset(JSContextRef ctx, JSTypedArrayType arrayType,
                                                           JSObjectRef buffer, size_t byteOffset,
                                                           size_t length, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !buffer) return NULL;
    int qt = jsc_to_qjs_ta_type(arrayType);
    if (qt < 0) return NULL;
    JSValue args[3] = {
        jsc_unwrap(buffer),
        JS_NewInt64(c->qctx, (int64_t)byteOffset),
        JS_NewInt64(c->qctx, (int64_t)length)
    };
    JSValue ta = JS_NewTypedArray(c->qctx, 3, args, (JSTypedArrayEnum)qt);
    JS_FreeValue(c->qctx, args[1]);
    JS_FreeValue(c->qctx, args[2]);
    if (JS_IsException(ta)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, ta);
}

JSObjectRef JSObjectMakeTypedArrayWithBytesNoCopy(JSContextRef ctx, JSTypedArrayType arrayType,
                                                  void *bytes, size_t byteLength,
                                                  JSTypedArrayBytesDeallocator bytesDeallocator,
                                                  void *deallocatorContext, JSValueRef *exception) {
    JSObjectRef ab = JSObjectMakeArrayBufferWithBytesNoCopy(ctx, bytes, byteLength,
                                                            bytesDeallocator, deallocatorContext, exception);
    if (!ab) return NULL;
    return JSObjectMakeTypedArrayWithArrayBuffer(ctx, arrayType, ab, exception);
}

void *JSObjectGetTypedArrayBytesPtr(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return NULL;
    size_t byteOffset = 0, byteLength = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(c->qctx, jsc_unwrap(object), &byteOffset, &byteLength, &bpe);
    if (JS_IsException(ab)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    size_t abSize = 0;
    uint8_t *ptr = JS_GetArrayBuffer(c->qctx, &abSize, ab);
    JS_FreeValue(c->qctx, ab);
    if (!ptr) return NULL;
    return ptr + byteOffset;
}

size_t JSObjectGetTypedArrayLength(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return 0;
    size_t byteOffset = 0, byteLength = 0, bpe = 1;
    JSValue ab = JS_GetTypedArrayBuffer(c->qctx, jsc_unwrap(object), &byteOffset, &byteLength, &bpe);
    if (JS_IsException(ab)) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    JS_FreeValue(c->qctx, ab);
    return bpe ? (byteLength / bpe) : 0;
}

size_t JSObjectGetTypedArrayByteLength(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return 0;
    size_t byteOffset = 0, byteLength = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(c->qctx, jsc_unwrap(object), &byteOffset, &byteLength, &bpe);
    if (JS_IsException(ab)) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    JS_FreeValue(c->qctx, ab);
    return byteLength;
}

size_t JSObjectGetTypedArrayByteOffset(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return 0;
    size_t byteOffset = 0, byteLength = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(c->qctx, jsc_unwrap(object), &byteOffset, &byteLength, &bpe);
    if (JS_IsException(ab)) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    JS_FreeValue(c->qctx, ab);
    return byteOffset;
}

JSObjectRef JSObjectGetTypedArrayBuffer(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return NULL;
    size_t byteOffset = 0, byteLength = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(c->qctx, jsc_unwrap(object), &byteOffset, &byteLength, &bpe);
    if (JS_IsException(ab)) {
        jsc_capture_exception(c, exception);
        return NULL;
    }
    return (JSObjectRef)jsc_box_take(c, ab);
}

void *JSObjectGetArrayBufferBytesPtr(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return NULL;
    size_t sz = 0;
    uint8_t *ptr = JS_GetArrayBuffer(c->qctx, &sz, jsc_unwrap(object));
    if (!ptr && JS_HasException(c->qctx)) {
        jsc_capture_exception(c, exception);
    }
    return ptr;
}

size_t JSObjectGetArrayBufferByteLength(JSContextRef ctx, JSObjectRef object, JSValueRef *exception) {
    struct OpaqueJSContext *c = jsc_ctx(ctx);
    if (!c || !object) return 0;
    size_t sz = 0;
    uint8_t *ptr = JS_GetArrayBuffer(c->qctx, &sz, jsc_unwrap(object));
    if (!ptr && JS_HasException(c->qctx)) {
        jsc_capture_exception(c, exception);
        return 0;
    }
    return sz;
}
