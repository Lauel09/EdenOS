/* SPDX-License-Identifier: MPL-2.0 */
/* SecTransform dataflow engine: registration, custom transforms, attribute
   actions, groups and connections, external representation. */
#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

extern void *__Block_copy(const void *);
extern void __Block_release(const void *);

#define XF_MAGIC 0x5ec0c003u
#define GRP_MAGIC 0x5ec0c004u

typedef struct __SecTransform Xf;
typedef struct __SecGroup Grp;

struct __SecTransform {
    SecRuntimeBase base;
    uint32_t magic;
    CFStringRef name;
    CFStringRef typeName;
    CFMutableDictionaryRef values;
    CFMutableDictionaryRef attrActions;
    CFMutableDictionaryRef validators;
    SecTransformDataBlock dataAction;
    SecTransformActionBlock canExecute;
    SecTransformActionBlock starting;
    SecTransformActionBlock finalize;
    CFMutableArrayRef destinations;
    Xf *source;
    CFStringRef sourceAttr;
    CFStringRef destAttr;
    CFReadStreamRef readStream;
    CFTypeRef output;
    Boolean executed;
};

struct __SecGroup {
    SecRuntimeBase base;
    uint32_t magic;
    CFMutableArrayRef transforms;
};

static CFTypeID xfTypeID = 0, grpTypeID = 0;
static pthread_once_t xfOnce = PTHREAD_ONCE_INIT;
static CFMutableDictionaryRef factories;
static pthread_mutex_t factoryLock = PTHREAD_MUTEX_INITIALIZER;

static void xf_release_blocks(CFMutableDictionaryRef d) {
    if (!d) return;
    CFIndex n = CFDictionaryGetCount(d);
    const void **vs = malloc(sizeof(void *) * (size_t)(n ? n : 1));
    if (vs) {
        CFDictionaryGetKeysAndValues(d, NULL, vs);
        for (CFIndex i = 0; i < n; i++) _Block_release(vs[i]);
        free(vs);
    }
    CFDictionaryRemoveAllValues(d);
}

static void xf_finalize(CFTypeRef cf) {
    Xf *x = (Xf *)cf;
    if (x->name) CFRelease(x->name);
    if (x->typeName) CFRelease(x->typeName);
    if (x->values) CFRelease(x->values);
    if (x->attrActions) { xf_release_blocks(x->attrActions); CFRelease(x->attrActions); }
    if (x->validators) { xf_release_blocks(x->validators); CFRelease(x->validators); }
    if (x->dataAction) _Block_release(x->dataAction);
    if (x->canExecute) _Block_release(x->canExecute);
    if (x->starting) _Block_release(x->starting);
    if (x->finalize) _Block_release(x->finalize);
    if (x->destinations) CFRelease(x->destinations);
    if (x->sourceAttr) CFRelease(x->sourceAttr);
    if (x->destAttr) CFRelease(x->destAttr);
    if (x->readStream) CFRelease(x->readStream);
    if (x->output) CFRelease(x->output);
}

static void grp_finalize(CFTypeRef cf) {
    Grp *g = (Grp *)cf;
    if (g->transforms) CFRelease(g->transforms);
}

static void xf_register_types(void) {
    static const SecRuntimeClass xfClass = {0, "SecTransform", NULL, NULL, xf_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass grpClass = {0, "SecGroupTransform", NULL, NULL, grp_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    xfTypeID = _CFRuntimeRegisterClass(&xfClass);
    grpTypeID = _CFRuntimeRegisterClass(&grpClass);
    factories = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void xf_ensure(void) { pthread_once(&xfOnce, xf_register_types); }

CFTypeID SecTransformGetTypeID(void) { xf_ensure(); return xfTypeID; }
CFTypeID SecGroupTransformGetTypeID(void) { xf_ensure(); return grpTypeID; }

const CFStringRef kSecTransformErrorDomain = CFSTR("com.apple.security.transforms.error");
const CFStringRef kSecTransformPreviousErrorKey = CFSTR("previousError");
const CFStringRef kSecTransformAbortOriginatorKey = CFSTR("abortOriginator");
const CFStringRef kSecTransformInputAttributeName = CFSTR("INPUT");
const CFStringRef kSecTransformOutputAttributeName = CFSTR("OUTPUT");
const CFStringRef kSecTransformDebugAttributeName = CFSTR("DEBUG");
const CFStringRef kSecTransformTransformName = CFSTR("NAME");
const CFStringRef kSecTransformAbortAttributeName = CFSTR("ABORT");
const CFStringRef kSecTransformActionCanExecute = CFSTR("CanExecute");
const CFStringRef kSecTransformActionStartingExecution = CFSTR("StartingExecution");
const CFStringRef kSecTransformActionFinalize = CFSTR("Finalize");
const CFStringRef kSecTransformActionExternalizeExtraData = CFSTR("ExternalizeExtraData");
const CFStringRef kSecTransformActionProcessData = CFSTR("ProcessData");
const CFStringRef kSecTransformActionInternalizeExtraData = CFSTR("InternalizeExtraData");
const CFStringRef kSecTransformActionAttributeNotification = CFSTR("AttributeNotification");
const CFStringRef kSecTransformActionAttributeValidation = CFSTR("AttributeValidation");

static CFErrorRef xf_error(CFIndex code, CFStringRef desc) {
    CFMutableDictionaryRef info = NULL;
    if (desc) {
        info = CFDictionaryCreateMutable(kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(info, kCFErrorDescriptionKey, desc);
    }
    CFErrorRef err = CFErrorCreate(kCFAllocatorDefault, kSecTransformErrorDomain, code, info);
    if (info) CFRelease(info);
    return err;
}

static Boolean is_xf(CFTypeRef o) { return o && CFGetTypeID(o) == xfTypeID && ((Xf *)o)->magic == XF_MAGIC; }
static Boolean is_grp(CFTypeRef o) { return o && CFGetTypeID(o) == grpTypeID && ((Grp *)o)->magic == GRP_MAGIC; }
static Boolean is_transform_or_group(CFTypeRef o) { return is_xf(o) || is_grp(o); }

static Xf *xf_new(CFStringRef name) {
    Xf *x = (Xf *)_CFRuntimeCreateInstance(kCFAllocatorDefault, xfTypeID, sizeof(Xf) - sizeof(SecRuntimeBase), NULL);
    if (!x) return NULL;
    x->magic = XF_MAGIC;
    x->typeName = name ? CFStringCreateCopy(kCFAllocatorDefault, name) : CFStringCreateCopy(kCFAllocatorDefault, CFSTR(""));
    x->name = CFStringCreateCopy(kCFAllocatorDefault, CFSTR(""));
    x->values = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    x->attrActions = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, NULL);
    x->validators = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, NULL);
    x->destinations = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    return x;
}

static Grp *grp_new(void) {
    Grp *g = (Grp *)_CFRuntimeCreateInstance(kCFAllocatorDefault, grpTypeID, sizeof(Grp) - sizeof(SecRuntimeBase), NULL);
    if (!g) return NULL;
    g->magic = GRP_MAGIC;
    g->transforms = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    return g;
}

Boolean SecTransformRegister(CFStringRef uniqueName, SecTransformCreateFP createFP, CFErrorRef *error) {
    xf_ensure();
    if (error) *error = NULL;
    if (!uniqueName || !createFP) {
        if (error) *error = xf_error(kSecTransformInvalidArgument, NULL);
        return false;
    }
    pthread_mutex_lock(&factoryLock);
    Boolean exists = CFDictionaryContainsKey(factories, uniqueName) ? true : false;
    if (!exists) {
        SecTransformCreateFP fp = createFP;
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)&fp, sizeof fp);
        if (d) { CFDictionarySetValue(factories, uniqueName, d); CFRelease(d); }
    }
    pthread_mutex_unlock(&factoryLock);
    if (exists) {
        if (error) *error = xf_error(kSecTransformErrorNameAlreadyRegistered, uniqueName);
        return false;
    }
    return true;
}

SecTransformRef SecTransformCreate(CFStringRef name, CFErrorRef *error) {
    xf_ensure();
    if (error) *error = NULL;
    if (!name) {
        if (error) *error = xf_error(kSecTransformInvalidArgument, NULL);
        return NULL;
    }
    SecTransformCreateFP fp = NULL;
    pthread_mutex_lock(&factoryLock);
    CFDataRef d = (CFDataRef)CFDictionaryGetValue(factories, name);
    if (d && CFDataGetLength(d) == (CFIndex)sizeof fp) CFDataGetBytes(d, CFRangeMake(0, sizeof fp), (UInt8 *)&fp);
    pthread_mutex_unlock(&factoryLock);
    if (!fp) {
        if (error) *error = xf_error(kSecTransformTransformIsNotRegistered, name);
        return NULL;
    }
    Xf *x = xf_new(name);
    if (!x) {
        if (error) *error = xf_error(kSecTransformErrorNotInitializedCorrectly, NULL);
        return NULL;
    }
    SecTransformInstanceBlock inst = fp(name, (SecTransformRef)x, (SecTransformImplementationRef)x);
    if (inst) {
        CFErrorRef e = inst();
        _Block_release(inst);
        if (e) {
            if (error) *error = e;
            else CFRelease(e);
            CFRelease(x);
            return NULL;
        }
    }
    return (SecTransformRef)x;
}

SecGroupTransformRef SecTransformCreateGroupTransform(void) {
    xf_ensure();
    return (SecGroupTransformRef)grp_new();
}

static void grp_add(Grp *g, CFTypeRef o) {
    if (!o) return;
    if (CFArrayContainsValue(g->transforms, CFRangeMake(0, CFArrayGetCount(g->transforms)), o)) return;
    CFArrayAppendValue(g->transforms, o);
}

SecGroupTransformRef SecTransformConnectTransforms(SecTransformRef sourceTransformRef, CFStringRef sourceAttribute,
                                                   SecTransformRef destinationTransformRef, CFStringRef destinationAttribute,
                                                   SecGroupTransformRef group, CFErrorRef *error) {
    xf_ensure();
    if (error) *error = NULL;
    if (!sourceTransformRef || !destinationTransformRef) {
        if (error) *error = xf_error(kSecTransformErrorMissingParameter, NULL);
        return NULL;
    }
    if (!is_xf((CFTypeRef)sourceTransformRef) || !is_xf((CFTypeRef)destinationTransformRef)) {
        if (error) *error = xf_error(kSecTransformErrorInvalidConnection, NULL);
        return NULL;
    }
    if (group && !is_grp((CFTypeRef)group)) {
        if (error) *error = xf_error(kSecTransformErrorInvalidConnection, NULL);
        return NULL;
    }
    Grp *g = (Grp *)group;
    if (!g) {
        g = grp_new();
        if (!g) {
            if (error) *error = xf_error(kSecTransformErrorNotInitializedCorrectly, NULL);
            return NULL;
        }
    }
    Xf *src = (Xf *)sourceTransformRef;
    Xf *dst = (Xf *)destinationTransformRef;
    grp_add(g, src);
    /* Host: a source attribute the source transform does not have makes
     * the connect a no-op that still returns the group (B102 golden:
     * find-last is the source, the destination is never added). */
    bool srcAttrOk = !sourceAttribute || CFEqual(sourceAttribute, kSecTransformOutputAttributeName) ||
        (src->values && CFDictionaryContainsKey(src->values, sourceAttribute)) ||
        (src->validators && CFDictionaryContainsKey(src->validators, sourceAttribute)) ||
        (src->attrActions && CFDictionaryContainsKey(src->attrActions, sourceAttribute));
    if (!srcAttrOk) return (SecGroupTransformRef)g;
    grp_add(g, dst);
    if (dst->source) CFRelease(dst->source);
    dst->source = (Xf *)CFRetain(src);
    if (dst->sourceAttr) CFRelease(dst->sourceAttr);
    if (dst->destAttr) CFRelease(dst->destAttr);
    dst->sourceAttr = sourceAttribute ? CFStringCreateCopy(kCFAllocatorDefault, sourceAttribute) : NULL;
    dst->destAttr = destinationAttribute ? CFStringCreateCopy(kCFAllocatorDefault, destinationAttribute) : NULL;
    CFArrayAppendValue(src->destinations, dst);
    return (SecGroupTransformRef)g;
}

Boolean SecTransformSetAttribute(SecTransformRef transformRef, CFStringRef attributeName, CFTypeRef value, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_xf((CFTypeRef)transformRef) || !attributeName) {
        if (error) *error = xf_error(kSecTransformInvalidArgument, NULL);
        return false;
    }
    Xf *x = (Xf *)transformRef;
    if (x->executed) {
        if (error) *error = xf_error(kSecTransformTransformIsExecuting, NULL);
        return false;
    }
    CFStringRef name = attributeName;
    CFTypeRef v = value;
    CFTypeRef validator = CFDictionaryGetValue(x->validators, name);
    if (validator) {
        SecTransformAttributeActionBlock blk = (SecTransformAttributeActionBlock)validator;
        CFTypeRef r = blk((SecTransformAttributeRef)name, v);
        if (r != v) { v = r; if (!v) return false; }
    }
    CFTypeRef action = CFDictionaryGetValue(x->attrActions, name);
    if (action) {
        SecTransformAttributeActionBlock blk = (SecTransformAttributeActionBlock)action;
        CFTypeRef r = blk((SecTransformAttributeRef)name, v);
        if (r) v = r;
    }
    if (v) CFDictionarySetValue(x->values, name, v);
    else CFDictionaryRemoveValue(x->values, name);
    if (CFEqual(name, kSecTransformTransformName) && v && CFGetTypeID(v) == CFStringGetTypeID()) {
        CFStringRef nn = CFStringCreateCopy(kCFAllocatorDefault, (CFStringRef)v);
        if (nn) { if (x->name) CFRelease(x->name); x->name = nn; }
    }
    CFTypeRef abort = CFDictionaryGetValue(x->values, kSecTransformAbortAttributeName);
    if (abort && CFGetTypeID(abort) == CFErrorGetTypeID()) {
        if (error) *error = (CFErrorRef)CFRetain(abort);
        return false;
    }
    return true;
}

CFTypeRef SecTransformGetAttribute(SecTransformRef transformRef, CFStringRef attributeName) {
    if (!is_xf((CFTypeRef)transformRef) || !attributeName) return NULL;
    Xf *x = (Xf *)transformRef;
    if (x->executed && (CFEqual(attributeName, kSecTransformInputAttributeName) ||
                        CFEqual(attributeName, kSecTransformOutputAttributeName))) {
        return xf_error(kSecTransformTransformIsExecuting, NULL);
    }
    if (CFEqual(attributeName, kSecTransformOutputAttributeName)) {
        if (!x->output) return NULL;
        if (CFGetTypeID(x->output) == CFDataGetTypeID()) {
            CFDataRef o = (CFDataRef)x->output;
            return (CFTypeRef)CFDataCreate(kCFAllocatorDefault, CFDataGetBytePtr(o), CFDataGetLength(o));
        }
        return CFRetain(x->output);
    }
    if (CFEqual(attributeName, kSecTransformTransformName)) return x->name;
    return CFDictionaryGetValue(x->values, attributeName);
}

static CFTypeRef xf_run_one(Xf *x, CFErrorRef *error) {
    if (x->executed) {
        if (error) *error = xf_error(kSecTransformTransformIsExecuting, NULL);
        return NULL;
    }
    if (x->readStream) {
        Boolean weOpened = false;
        CFStreamStatus st = CFReadStreamGetStatus(x->readStream);
        if (st == kCFStreamStatusNotOpen) {
            if (!CFReadStreamOpen(x->readStream)) {
                CFErrorRef serr = CFReadStreamCopyError(x->readStream);
                if (error) *error = serr ? serr : xf_error(kSecTransformErrorInvalidInput, NULL);
                else if (serr) CFRelease(serr);
                return NULL;
            }
            weOpened = true;
        }
        CFMutableDataRef acc = CFDataCreateMutable(kCFAllocatorDefault, 0);
        if (!acc) {
            if (weOpened) CFReadStreamClose(x->readStream);
            if (error) *error = xf_error(kSecTransformErrorNotInitializedCorrectly, NULL);
            return NULL;
        }
        uint8_t buf[16384];
        for (;;) {
            CFIndex n = CFReadStreamRead(x->readStream, buf, (CFIndex)sizeof(buf));
            if (n > 0) {
                CFDataAppendBytes(acc, buf, n);
            } else if (n == 0) {
                break;
            } else {
                CFErrorRef serr = CFReadStreamCopyError(x->readStream);
                CFRelease(acc);
                if (weOpened) CFReadStreamClose(x->readStream);
                if (error) *error = serr ? serr : xf_error(kSecTransformErrorInvalidInput, NULL);
                else if (serr) CFRelease(serr);
                return NULL;
            }
        }
        if (weOpened) CFReadStreamClose(x->readStream);
        if (x->output) CFRelease(x->output);
        x->output = acc;
        x->executed = true;
        return CFRetain(acc);
    }
    CFTypeRef input = NULL;
    CFStringRef inName = kSecTransformInputAttributeName;
    if (x->source) {
        /* A group runs its members in order; a source that already ran is
           reused instead of running twice (host: second group execute is
           the one that fails with TransformIsExecuting). */
        CFTypeRef srcOut;
        if (x->source->executed) srcOut = x->source->output ? CFRetain(x->source->output) : NULL;
        else srcOut = xf_run_one(x->source, error);
        if (!srcOut && error && *error) return NULL;
        input = srcOut;
        /* The connected value is what the INPUT attribute holds while the
           action blocks run. */
        if (input) CFDictionarySetValue(x->values, inName, input);
    } else {
        input = CFDictionaryGetValue(x->values, inName);
        if (input) CFRetain(input);
    }
    if (x->canExecute) {
        CFTypeRef r = x->canExecute();
        if (r && CFGetTypeID(r) == CFErrorGetTypeID()) {
            if (error) *error = (CFErrorRef)r; else CFRelease(r);
            if (input) CFRelease(input);
            return NULL;
        }
        if (r) CFRelease(r);
    }
    if (x->starting) {
        CFTypeRef r = x->starting();
        if (r) CFRelease(r);
    }
    CFTypeRef out = NULL;
    if (x->dataAction) {
        out = x->dataAction(input);
        /* A process action reports failure by returning a CFError; the
           execute call then yields NULL, not the error object. */
        if (out && CFGetTypeID(out) == CFErrorGetTypeID()) {
            if (error) *error = (CFErrorRef)out; else CFRelease(out);
            out = NULL;
        } else {
            /* End of stream: the host engine calls the process action once
               more with NULL once the input is consumed. */
            CFTypeRef eos = x->dataAction(NULL);
            if (eos) CFRelease(eos);
        }
    } else {
        out = input ? CFRetain(input) : NULL;
    }
    if (input) CFRelease(input);
    if (x->finalize) {
        CFTypeRef r = x->finalize();
        if (r) CFRelease(r);
    }
    if (x->output) CFRelease(x->output);
    x->output = out;
    x->executed = true;
    return out ? CFRetain(out) : NULL;
}

CFTypeRef SecTransformExecute(SecTransformRef transformRef, CFErrorRef *error) {
    if (error) *error = NULL;
    if (is_grp((CFTypeRef)transformRef)) {
        Grp *g = (Grp *)transformRef;
        CFIndex count = CFArrayGetCount(g->transforms);
        Boolean anyPending = false;
        for (CFIndex i = 0; i < count; i++) {
            Xf *x = (Xf *)CFArrayGetValueAtIndex(g->transforms, i);
            if (is_xf((CFTypeRef)x) && !x->executed) {
                anyPending = true;
                break;
            }
        }
        if (count > 0 && !anyPending) {
            if (error) *error = xf_error(kSecTransformTransformIsExecuting, NULL);
            return NULL;
        }
        Xf *sink = NULL;
        for (CFIndex i = 0; i < count; i++) {
            Xf *x = (Xf *)CFArrayGetValueAtIndex(g->transforms, i);
            if (!is_xf((CFTypeRef)x)) continue;
            if (!x->executed) {
                CFTypeRef r = xf_run_one(x, error);
                if (r) CFRelease(r);
                if (error && *error) return NULL;
            }
            if (CFArrayGetCount(x->destinations) == 0) sink = x;
        }
        if (!sink && count > 0) {
            Xf *tail = (Xf *)CFArrayGetValueAtIndex(g->transforms, count - 1);
            if (is_xf((CFTypeRef)tail)) sink = tail;
        }
        return (sink && sink->output) ? CFRetain(sink->output) : NULL;
    }
    if (!is_xf((CFTypeRef)transformRef)) {
        if (error) *error = xf_error(kSecTransformInvalidArgument, NULL);
        return NULL;
    }
    return xf_run_one((Xf *)transformRef, error);
}

void SecTransformExecuteAsync(SecTransformRef transformRef, dispatch_queue_t deliveryQueue, SecMessageBlock messageBlock) {
    (void)deliveryQueue;
    CFErrorRef error = NULL;
    CFTypeRef result = SecTransformExecute(transformRef, &error);
    if (messageBlock) messageBlock(result, error, true);
    if (result) CFRelease(result);
    if (error) CFRelease(error);
}

SecTransformRef SecTransformFindByName(SecGroupTransformRef transform, CFStringRef name) {
    if (!is_grp((CFTypeRef)transform) || !name) return NULL;
    Grp *g = (Grp *)transform;
    for (CFIndex i = 0; i < CFArrayGetCount(g->transforms); i++) {
        Xf *x = (Xf *)CFArrayGetValueAtIndex(g->transforms, i);
        if (is_xf((CFTypeRef)x) && x->name && CFEqual(x->name, name)) return (SecTransformRef)x;
    }
    return NULL;
}

CFDictionaryRef SecTransformCopyExternalRepresentation(SecTransformRef transformRef) {
    if (!is_xf((CFTypeRef)transformRef)) return NULL;
    Xf *x = (Xf *)transformRef;
    if (x->executed) return (CFDictionaryRef)xf_error(kSecTransformTransformIsExecuting, NULL);
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, CFSTR("name"), x->typeName);
    CFDictionarySetValue(d, CFSTR("attributes"), x->values);
    return d;
}

SecTransformRef SecTransformCreateFromExternalRepresentation(CFDictionaryRef externalRepresentation, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!externalRepresentation) {
        if (error) *error = xf_error(kSecTransformErrorInvalidInputDictionary, NULL);
        return NULL;
    }
    CFStringRef name = CFDictionaryGetValue(externalRepresentation, CFSTR("name"));
    if (!name || CFGetTypeID(name) != CFStringGetTypeID()) {
        if (error) *error = xf_error(kSecTransformErrorInvalidInputDictionary, NULL);
        return NULL;
    }
    SecTransformRef t = SecTransformCreate(name, error);
    if (!t) return NULL;
    CFDictionaryRef attrs = CFDictionaryGetValue(externalRepresentation, CFSTR("attributes"));
    if (attrs && CFGetTypeID(attrs) == CFDictionaryGetTypeID()) {
        CFIndex n = CFDictionaryGetCount(attrs);
        const void **ks = malloc(sizeof(void *) * (size_t)(n ? n : 1));
        const void **vs = malloc(sizeof(void *) * (size_t)(n ? n : 1));
        if (ks && vs) {
            CFDictionaryGetKeysAndValues(attrs, ks, vs);
            for (CFIndex i = 0; i < n; i++) {
                CFErrorRef e = NULL;
                if (!SecTransformSetAttribute(t, (CFStringRef)ks[i], vs[i], &e)) {
                    if (error && e) *error = e; else if (e) CFRelease(e);
                    free(ks);
                    free(vs);
                    CFRelease(t);
                    return NULL;
                }
            }
        }
        free(ks);
        free(vs);
    }
    return t;
}

CFErrorRef SecTransformSetAttributeAction(SecTransformImplementationRef ref, CFStringRef action, CFStringRef attribute, SecTransformAttributeActionBlock newAction) {
    if (!is_xf((CFTypeRef)ref) || !action) return xf_error(kSecTransformInvalidArgument, NULL);
    Xf *x = (Xf *)ref;
    if (!newAction) return NULL;
    void *copy = _Block_copy(newAction);
    if (!copy) return xf_error(kSecTransformInvalidArgument, NULL);
    if (CFEqual(action, kSecTransformActionAttributeNotification)) {
        if (attribute) {
            void *old = (void *)CFDictionaryGetValue(x->attrActions, attribute);
            CFDictionarySetValue(x->attrActions, attribute, copy);
            if (old) _Block_release(old);
        } else {
            _Block_release(copy);
        }
    } else if (CFEqual(action, kSecTransformActionAttributeValidation)) {
        if (attribute) {
            void *old = (void *)CFDictionaryGetValue(x->validators, attribute);
            CFDictionarySetValue(x->validators, attribute, copy);
            if (old) _Block_release(old);
        } else {
            _Block_release(copy);
        }
    } else {
        _Block_release(copy);
        return xf_error(kSecTransformInvalidOverride, action);
    }
    return NULL;
}

CFErrorRef SecTransformSetDataAction(SecTransformImplementationRef ref, CFStringRef action, SecTransformDataBlock newAction) {
    if (!is_xf((CFTypeRef)ref) || !action) return xf_error(kSecTransformInvalidArgument, NULL);
    Xf *x = (Xf *)ref;
    if (!newAction) return NULL;
    if (CFEqual(action, kSecTransformActionProcessData)) {
        if (x->dataAction) _Block_release(x->dataAction);
        x->dataAction = _Block_copy(newAction);
        return NULL;
    }
    return xf_error(kSecTransformInvalidOverride, action);
}

CFErrorRef SecTransformSetTransformAction(SecTransformImplementationRef ref, CFStringRef action, SecTransformActionBlock newAction) {
    if (!is_xf((CFTypeRef)ref) || !action) return xf_error(kSecTransformInvalidArgument, NULL);
    Xf *x = (Xf *)ref;
    if (!newAction) return NULL;
    void *copy = _Block_copy(newAction);
    if (CFEqual(action, kSecTransformActionCanExecute)) {
        if (x->canExecute) _Block_release(x->canExecute);
        x->canExecute = copy;
    } else if (CFEqual(action, kSecTransformActionStartingExecution)) {
        if (x->starting) _Block_release(x->starting);
        x->starting = copy;
    } else if (CFEqual(action, kSecTransformActionFinalize)) {
        if (x->finalize) _Block_release(x->finalize);
        x->finalize = copy;
    } else if (CFEqual(action, kSecTransformActionExternalizeExtraData)) {
        _Block_release(copy);
    } else {
        _Block_release(copy);
        return xf_error(kSecTransformInvalidOverride, action);
    }
    return NULL;
}

CFTypeRef SecTransformCustomSetAttribute(SecTransformImplementationRef ref, SecTransformMetaAttributeType type, CFStringRef attribute, CFTypeRef value) {
    if (!is_xf((CFTypeRef)ref) || !attribute) return NULL;
    Xf *x = (Xf *)ref;
    if (type == kSecTransformMetaAttributeValue) {
        CFTypeRef old = CFDictionaryGetValue(x->values, attribute);
        if (value) CFDictionarySetValue(x->values, attribute, value);
        else CFDictionaryRemoveValue(x->values, attribute);
        return old;
    }
    if (type == kSecTransformMetaAttributeHasInboundConnection) {
        return x->source ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse;
    }
    if (type == kSecTransformMetaAttributeHasOutboundConnections) {
        return CFArrayGetCount(x->destinations) ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse;
    }
    return NULL;
}

CFTypeRef SecTransformCustomGetAttribute(SecTransformImplementationRef ref, SecTransformMetaAttributeType type, CFStringRef attribute) {
    if (!is_xf((CFTypeRef)ref) || !attribute) return NULL;
    Xf *x = (Xf *)ref;
    if (type == kSecTransformMetaAttributeValue) return CFDictionaryGetValue(x->values, attribute);
    if (type == kSecTransformMetaAttributeHasInboundConnection) return x->source ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse;
    if (type == kSecTransformMetaAttributeHasOutboundConnections) return CFArrayGetCount(x->destinations) ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse;
    return NULL;
}

CFTypeRef SecTranformCustomGetAttribute(SecTransformImplementationRef ref, SecTransformMetaAttributeType type, CFStringRef attribute) {
    return SecTransformCustomGetAttribute(ref, type, attribute);
}

CFTypeRef SecTransformPushbackAttribute(SecTransformImplementationRef ref, CFStringRef attribute, CFTypeRef value) {
    if (!is_xf((CFTypeRef)ref) || !attribute) return NULL;
    Xf *x = (Xf *)ref;
    if (value) CFDictionarySetValue(x->values, attribute, value);
    return value;
}

CFTypeRef SecTransformNoData(void) {
    static CFStringRef noData = NULL;
    if (!noData) noData = CFStringCreateWithCString(kCFAllocatorDefault, "SecTransformNoData", kCFStringEncodingUTF8);
    return noData;
}

SecTransformRef SecTransformCreateReadTransformWithReadStream(CFReadStreamRef inputStream) {
    xf_ensure();
    if (!inputStream) return NULL;
    Xf *x = xf_new(CFSTR("ReadStream Transform"));
    if (!x) return NULL;
    x->readStream = (CFReadStreamRef)CFRetain(inputStream);
    return (SecTransformRef)x;
}

SecTransformRef SecTransformCreateValidatorForCFtype(CFTypeRef typeToValidate, CFErrorRef *error) {
    (void)typeToValidate;
    if (error) *error = xf_error(kSecTransformErrorInvalidAlgorithm, NULL);
    return NULL;
}

CFErrorRef SecTransformDisconnectTransforms(SecTransformRef sourceTransformRef, CFStringRef sourceAttributeName,
                                            SecTransformRef destinationTransformRef, CFStringRef destinationAttributeName) {
    (void)sourceAttributeName;
    (void)destinationAttributeName;
    if (!is_xf((CFTypeRef)sourceTransformRef) || !is_xf((CFTypeRef)destinationTransformRef)) {
        return xf_error(kSecTransformErrorInvalidConnection, NULL);
    }
    Xf *src = (Xf *)sourceTransformRef;
    Xf *dst = (Xf *)destinationTransformRef;
    if (dst->source != src) return xf_error(kSecTransformErrorInvalidOperation, NULL);
    for (CFIndex i = 0; i < CFArrayGetCount(src->destinations); i++) {
        if (CFArrayGetValueAtIndex(src->destinations, i) == (CFTypeRef)dst) {
            CFArrayRemoveValueAtIndex(src->destinations, i);
            break;
        }
    }
    CFRelease(dst->source);
    dst->source = NULL;
    if (dst->sourceAttr) { CFRelease(dst->sourceAttr); dst->sourceAttr = NULL; }
    if (dst->destAttr) { CFRelease(dst->destAttr); dst->destAttr = NULL; }
    return NULL;
}

CFErrorRef SecTransformConnectTransformsInternal(SecGroupTransformRef groupRef, SecTransformRef sourceTransformRef, CFStringRef sourceAttributeName,
                                                 SecTransformRef destinationTransformRef, CFStringRef destinationAttributeName) {
    CFErrorRef error = NULL;
    SecTransformConnectTransforms(sourceTransformRef, sourceAttributeName, destinationTransformRef, destinationAttributeName, groupRef, &error);
    return error;
}

SecTransformRef SecGroupTransformFindLastTransform(SecGroupTransformRef groupTransform) {
    if (!is_grp((CFTypeRef)groupTransform)) return NULL;
    Grp *g = (Grp *)groupTransform;
    CFIndex n = CFArrayGetCount(g->transforms);
    return n ? (SecTransformRef)CFArrayGetValueAtIndex(g->transforms, n - 1) : NULL;
}

SecTransformRef SecGroupTransformFindMonitor(SecGroupTransformRef groupTransform) {
    (void)groupTransform;
    return NULL;
}

bool SecGroupTransformHasMember(SecGroupTransformRef groupTransform, SecTransformRef transform) {
    if (!is_grp((CFTypeRef)groupTransform) || !transform) return false;
    Grp *g = (Grp *)groupTransform;
    return CFArrayContainsValue(g->transforms, CFRangeMake(0, CFArrayGetCount(g->transforms)), (CFTypeRef)transform) ? true : false;
}

CFStringRef SecTransformDotForDebugging(SecTransformRef transformRef) {
    if (!is_xf((CFTypeRef)transformRef)) return NULL;
    Xf *x = (Xf *)transformRef;
    CFMutableStringRef s = CFStringCreateMutable(kCFAllocatorDefault, 0);
    if (!s) return NULL;
    CFStringAppend(s, CFSTR("digraph SecTransform {\n"));
    CFStringAppendFormat(s, NULL, CFSTR("  n%p [label=\"%s\"];\n"), (void *)x, x->typeName ? "transform" : "transform");
    for (CFIndex i = 0; i < CFArrayGetCount(x->destinations); i++) {
        Xf *d = (Xf *)CFArrayGetValueAtIndex(x->destinations, i);
        CFStringAppendFormat(s, NULL, CFSTR("  n%p -> n%p;\n"), (void *)x, (void *)d);
    }
    CFStringAppend(s, CFSTR("}\n"));
    return s;
}
