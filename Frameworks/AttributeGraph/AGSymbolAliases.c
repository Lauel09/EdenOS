/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Apple AttributeGraph C ABI symbol aliases forwarding to the MIT
 * OpenAttributeGraph C++20 engine (OAGGraph* / OAGSubgraph*).
 */

#include <OpenAttributeGraph/OAGGraph.h>
#include <OpenAttributeGraph/OAGSubgraph.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <string.h>

/*
 * On EdenOS CoreFoundation, _CFRuntimeCreateInstance sets CFRuntimeBase._cfisa
 * to _CFRuntimeGetClassWithTypeID(typeID) (a CFRuntimeClass*, not an ObjC Class)
 * for custom CFRuntimeClass types. Swift imports OAGGraphRef / OAGSubgraphRef /
 * OAGGraphContextRef as OAG_BRIDGED_TYPE(id) and invokes objc_retain / objc_release
 * on them. Install a lightweight NSObject subclass forwarding retain/release to
 * _CFNonObjCRetain / _CFNonObjCRelease (bypassing __CFIsObjCObject to avoid
 * CFRetain <-> objc_retain recursion) whenever _cfisa is NULL or equals the
 * CFRuntimeClass pointer (no-op on macOS where CoreFoundation sets __NSCFType).
 */
typedef CFTypeRef (*oag_cf_non_objc_retain_fn)(CFTypeRef);
typedef void (*oag_cf_non_objc_release_fn)(CFTypeRef);
typedef CFIndex (*oag_cf_non_objc_rc_fn)(CFTypeRef);

static oag_cf_non_objc_retain_fn g_non_objc_retain = NULL;
static oag_cf_non_objc_release_fn g_non_objc_release = NULL;
static oag_cf_non_objc_rc_fn g_non_objc_rc = NULL;

static id oag_cf_bridge_retain(id self, SEL _cmd) {
    (void)_cmd;
    if (g_non_objc_retain != NULL) {
        return (id)g_non_objc_retain((CFTypeRef)self);
    }
    return (id)CFRetain((CFTypeRef)self);
}

static void oag_cf_bridge_release(id self, SEL _cmd) {
    (void)_cmd;
    if (g_non_objc_release != NULL) {
        g_non_objc_release((CFTypeRef)self);
        return;
    }
    CFRelease((CFTypeRef)self);
}

static unsigned long oag_cf_bridge_retain_count(id self, SEL _cmd) {
    (void)_cmd;
    if (g_non_objc_rc != NULL) {
        return (unsigned long)g_non_objc_rc((CFTypeRef)self);
    }
    return 1;
}

static unsigned int oag_cf_bridge_cf_type_id(id self, SEL _cmd) {
    (void)_cmd;
    uint32_t cfinfo = 0;
    memcpy(&cfinfo, ((const uint8_t *)self) + sizeof(uintptr_t), sizeof(cfinfo));
    return (unsigned int)((cfinfo >> 8) & 0x03FFU);
}

static Class oag_cf_bridge_class(void) {
    static Class cls = Nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        g_non_objc_retain = (oag_cf_non_objc_retain_fn)dlsym(RTLD_DEFAULT, "_CFNonObjCRetain");
        g_non_objc_release = (oag_cf_non_objc_release_fn)dlsym(RTLD_DEFAULT, "_CFNonObjCRelease");
        g_non_objc_rc = (oag_cf_non_objc_rc_fn)dlsym(RTLD_DEFAULT, "_CFNonObjCGetRetainCount");
        Class root = objc_getClass("NSObject");
        if (root == Nil) {
            return;
        }
        Class c = objc_allocateClassPair(root, "_OAGCFBridgedObject", 0);
        if (c != Nil) {
            class_addMethod(c, sel_registerName("retain"), (IMP)oag_cf_bridge_retain, "@@:");
            class_addMethod(c, sel_registerName("release"), (IMP)oag_cf_bridge_release, "v@:");
            class_addMethod(c, sel_registerName("retainCount"), (IMP)oag_cf_bridge_retain_count, "Q@:");
            class_addMethod(c, sel_registerName("_cfTypeID"), (IMP)oag_cf_bridge_cf_type_id, "I@:");
            objc_registerClassPair(c);
            cls = c;
        }
    });
    return cls;
}

void _oag_ensure_cf_isa(void *cf_obj, const void *cf_runtime_class) {
    if (cf_obj == NULL) {
        return;
    }
    void **isa_slot = (void **)cf_obj;
    if (*isa_slot == NULL || (cf_runtime_class != NULL && *isa_slot == cf_runtime_class)) {
        Class bridged = oag_cf_bridge_class();
        if (bridged != Nil) {
            *isa_slot = (void *)bridged;
        }
    }
}

/* Replacement for DebugServer/interpose.c without DYLD_INTERPOSE or macOS-private os_variant_has_internal_diagnostics */
bool oag_variant_has_internal_diagnostics(const char *subsystem) {
    if (subsystem == NULL) {
        return false;
    }
    return strcmp(subsystem, "org.OpenSwiftUIProject.OpenAttributeGraph") == 0 ||
           strcmp(subsystem, "com.apple.AttributeGraph") == 0;
}

OAG_EXPORT OAGGraphRef AGGraphCreate(void) { return OAGGraphCreate(); }
OAG_EXPORT OAGGraphRef AGGraphCreateShared(OAGGraphRef graph) { return OAGGraphCreateShared(graph); }
OAG_EXPORT CFTypeID AGGraphGetTypeID(void) { return OAGGraphGetTypeID(); }
OAG_EXPORT void AGGraphStartProfiling(OAGGraphRef graph) { OAGGraphStartProfiling(graph); }
OAG_EXPORT void AGGraphStopProfiling(OAGGraphRef graph) { OAGGraphStopProfiling(graph); }
OAG_EXPORT void AGGraphResetProfile(OAGGraphRef graph) { OAGGraphResetProfile(graph); }
OAG_EXPORT const void *AGGraphGetContext(OAGGraphRef graph) { return OAGGraphGetContext(graph); }
OAG_EXPORT void AGGraphSetContext(OAGGraphRef graph, const void *context) { OAGGraphSetContext(graph, context); }
OAG_EXPORT OAGGraphContextRef AGGraphGetGraphContext(OAGGraphRef graph) { return OAGGraphGetGraphContext(graph); }
OAG_EXPORT void AGGraphInvalidate(OAGGraphRef graph) { OAGGraphInvalidate(graph); }
OAG_EXPORT void AGGraphInvalidateAllValues(OAGGraphRef graph) { OAGGraphInvalidateAllValues(graph); }
OAG_EXPORT uint64_t AGGraphGetCounter(OAGGraphRef graph, OAGGraphCounterQueryType query) { return OAGGraphGetCounter(graph, query); }
OAG_EXPORT void AGGraphSetUpdate(const void *value) { OAGGraphSetUpdate(value); }
OAG_EXPORT const void *AGGraphClearUpdate(void) { return OAGGraphClearUpdate(); }
OAG_EXPORT void AGGraphSetNeedsUpdate(OAGGraphRef graph) { OAGGraphSetNeedsUpdate(graph); }
OAG_EXPORT bool AGGraphAnyInputsChanged(const OAGAttribute *excluded_inputs, size_t count) { return OAGGraphAnyInputsChanged(excluded_inputs, count); }
OAG_EXPORT bool AGGraphBeginDeferringSubgraphInvalidation(OAGGraphRef graph) { return OAGGraphBeginDeferringSubgraphInvalidation(graph); }
OAG_EXPORT void AGGraphEndDeferringSubgraphInvalidation(OAGGraphRef graph, bool was_deferring) { OAGGraphEndDeferringSubgraphInvalidation(graph, was_deferring); }

OAG_EXPORT CFTypeID AGSubgraphGetTypeID(void) { return OAGSubgraphGetTypeID(); }
OAG_EXPORT OAGSubgraphRef AGSubgraphCreate(OAGGraphRef graph) { return OAGSubgraphCreate(graph); }
OAG_EXPORT OAGSubgraphRef AGSubgraphCreate2(OAGGraphRef graph, OAGAttribute attribute) { return OAGSubgraphCreate2(graph, attribute); }
OAG_EXPORT OAGSubgraphRef AGSubgraphGetCurrent(void) { return OAGSubgraphGetCurrent(); }
OAG_EXPORT void AGSubgraphSetCurrent(OAGSubgraphRef subgraph) { OAGSubgraphSetCurrent(subgraph); }
OAG_EXPORT OAGGraphContextRef AGSubgraphGetCurrentGraphContext(void) { return OAGSubgraphGetCurrentGraphContext(); }
OAG_EXPORT void AGSubgraphInvalidate(OAGSubgraphRef subgraph) { OAGSubgraphInvalidate(subgraph); }
OAG_EXPORT bool AGSubgraphIsValid(OAGSubgraphRef subgraph) { return OAGSubgraphIsValid(subgraph); }
OAG_EXPORT OAGGraphRef AGSubgraphGetGraph(OAGSubgraphRef subgraph) { return OAGSubgraphGetGraph(subgraph); }
OAG_EXPORT void AGSubgraphAddChild(OAGSubgraphRef parent, OAGSubgraphRef child) { OAGSubgraphAddChild(parent, child); }
OAG_EXPORT void AGSubgraphAddChild2(OAGSubgraphRef parent, OAGSubgraphRef child, uint8_t tag) { OAGSubgraphAddChild2(parent, child, tag); }
OAG_EXPORT void AGSubgraphRemoveChild(OAGSubgraphRef parent, OAGSubgraphRef child) { OAGSubgraphRemoveChild(parent, child); }
OAG_EXPORT OAGSubgraphRef AGSubgraphGetChild(OAGSubgraphRef subgraph, uint32_t index, uint8_t *tag_out) { return OAGSubgraphGetChild(subgraph, index, tag_out); }
OAG_EXPORT uint32_t AGSubgraphGetChildCount(OAGSubgraphRef subgraph) { return OAGSubgraphGetChildCount(subgraph); }
OAG_EXPORT OAGSubgraphRef AGSubgraphGetParent(OAGSubgraphRef subgraph, int64_t index) { return OAGSubgraphGetParent(subgraph, index); }
OAG_EXPORT uint64_t AGSubgraphGetParentCount(OAGSubgraphRef subgraph) { return OAGSubgraphGetParentCount(subgraph); }
OAG_EXPORT bool AGSubgraphIsAncestor(OAGSubgraphRef subgraph, OAGSubgraphRef other) { return OAGSubgraphIsAncestor(subgraph, other); }
OAG_EXPORT void AGSubgraphUpdate(OAGSubgraphRef subgraph, OAGAttributeFlags flags) { OAGSubgraphUpdate(subgraph, flags); }
OAG_EXPORT bool AGSubgraphIsDirty(OAGSubgraphRef subgraph, OAGAttributeFlags flags) { return OAGSubgraphIsDirty(subgraph, flags); }
OAG_EXPORT void AGSubgraphRemoveObserver(OAGSubgraphRef subgraph, OAGObserverID observerID) { OAGSubgraphRemoveObserver(subgraph, observerID); }
OAG_EXPORT bool AGSubgraphShouldRecordTree(void) { return OAGSubgraphShouldRecordTree(); }
OAG_EXPORT void AGSubgraphSetShouldRecordTree(void) { OAGSubgraphSetShouldRecordTree(); }
OAG_EXPORT void AGSubgraphBeginTreeElement(OAGAttribute attribute, OAGTypeID type, uint32_t flags) { OAGSubgraphBeginTreeElement(attribute, type, flags); }
OAG_EXPORT void AGSubgraphAddTreeValue(OAGAttribute attribute, OAGTypeID type, const char *key, uint32_t flags) { OAGSubgraphAddTreeValue(attribute, type, key, flags); }
OAG_EXPORT void AGSubgraphEndTreeElement(OAGAttribute attribute) { OAGSubgraphEndTreeElement(attribute); }
