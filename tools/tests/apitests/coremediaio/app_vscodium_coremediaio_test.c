/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Differential parity probe for APP-VSCODIUM-COREMEDIAIO-1
 * (CoreMediaIO.framework). Must compile cleanly against both host macOS
 * SDK and EdenOS sysroot.
 */

#include <CoreMediaIO/CMIOHardware.h>
#include <dispatch/dispatch.h>
#include <stddef.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static OSStatus cmio_test_listener(CMIOObjectID objectID, UInt32 numberAddresses,
                                   const CMIOObjectPropertyAddress addresses[], void *clientData) {
    (void)objectID;
    (void)numberAddresses;
    (void)addresses;
    (void)clientData;
    return kCMIOHardwareNoError;
}

int main(void) {
    /* 1. ABI layout and sizes */
    check("abi_layout", sizeof(CMIOObjectPropertyAddress) == 12 &&
                            offsetof(CMIOObjectPropertyAddress, mSelector) == 0 &&
                            offsetof(CMIOObjectPropertyAddress, mScope) == 4 &&
                            offsetof(CMIOObjectPropertyAddress, mElement) == 8 &&
                            sizeof(CMIOObjectID) == 4 && sizeof(CMIOClassID) == 4);

    /* 2. CoreMediaIO constants & FourCCs */
    check("constants", kCMIOObjectSystemObject == 1 && kCMIOObjectUnknown == 0 &&
                           kCMIOSystemObjectClassID == 'asys' && kCMIOHardwareNoError == 0 &&
                           kCMIOHardwareBadObjectError == '!obj' &&
                           kCMIOHardwareUnknownPropertyError == 'who?' &&
                           kCMIOHardwareBadPropertySizeError == '!siz' &&
                           kCMIOHardwareIllegalOperationError == 'nope' &&
                           kCMIOObjectPropertyScopeGlobal == 'glob' &&
                           kCMIOObjectPropertyElementMain == 0 &&
                           kCMIOHardwarePropertyDevices == 'dev#' &&
                           kCMIOHardwarePropertyAllowScreenCaptureDevices == 'yes ' &&
                           kCMIOHardwarePropertyProcessIsMaster == 'mast');

    /* 3. System object class property (warm up DAL on first call) */
    CMIOObjectPropertyAddress class_addr = {
        kCMIOObjectPropertyClass, kCMIOObjectPropertyScopeGlobal, kCMIOObjectPropertyElementMain};
    (void)CMIOObjectHasProperty(kCMIOObjectSystemObject, &class_addr);
    Boolean settable = true;
    UInt32 size = 0;
    UInt32 used = 0;
    CMIOClassID cls_id = 0;
    OSStatus st_set = CMIOObjectIsPropertySettable(kCMIOObjectSystemObject, &class_addr, &settable);
    OSStatus st_sz =
        CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &class_addr, 0, NULL, &size);
    OSStatus st_get = CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &class_addr, 0, NULL,
                                                sizeof(cls_id), &used, &cls_id);
    check("system_class", st_set == kCMIOHardwareNoError && !settable &&
                              st_sz == kCMIOHardwareNoError && size == sizeof(CMIOClassID) &&
                              st_get == kCMIOHardwareNoError && used == sizeof(CMIOClassID) &&
                              cls_id == kCMIOSystemObjectClassID);

    /* 4. System object owner property */
    CMIOObjectPropertyAddress owner_addr = {
        kCMIOObjectPropertyOwner, kCMIOObjectPropertyScopeGlobal, kCMIOObjectPropertyElementMain};
    Boolean has_owner = CMIOObjectHasProperty(kCMIOObjectSystemObject, &owner_addr);
    CMIOObjectID owner_id = 0xdeadbeefU;
    settable = true;
    size = 0;
    used = 0;
    st_set = CMIOObjectIsPropertySettable(kCMIOObjectSystemObject, &owner_addr, &settable);
    st_sz = CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &owner_addr, 0, NULL, &size);
    st_get = CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &owner_addr, 0, NULL,
                                       sizeof(owner_id), &used, &owner_id);
    check("system_owner", has_owner && st_set == kCMIOHardwareNoError && !settable &&
                              st_sz == kCMIOHardwareNoError && size == sizeof(CMIOObjectID) &&
                              st_get == kCMIOHardwareNoError && used == sizeof(CMIOObjectID) &&
                              owner_id == kCMIOObjectUnknown);

    /* 5. System object owned objects */
    CMIOObjectPropertyAddress owned_addr = {kCMIOObjectPropertyOwnedObjects,
                                            kCMIOObjectPropertyScopeGlobal,
                                            kCMIOObjectPropertyElementMain};
    Boolean has_owned = CMIOObjectHasProperty(kCMIOObjectSystemObject, &owned_addr);
    settable = true;
    size = 999;
    used = 999;
    st_set = CMIOObjectIsPropertySettable(kCMIOObjectSystemObject, &owned_addr, &settable);
    st_sz = CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &owned_addr, 0, NULL, &size);
    CMIOObjectID owned_buf[16];
    UInt32 req = (size <= sizeof(owned_buf)) ? size : (UInt32)sizeof(owned_buf);
    st_get = CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &owned_addr, 0, NULL, req, &used,
                                       owned_buf);
    check("system_owned_objects", has_owned && st_set == kCMIOHardwareNoError && !settable &&
                                      st_sz == kCMIOHardwareNoError &&
                                      (size % sizeof(CMIOObjectID) == 0) &&
                                      st_get == kCMIOHardwareNoError && used <= req);

    /* 6. System object ProcessIsMaster */
    CMIOObjectPropertyAddress master_addr = {kCMIOHardwarePropertyProcessIsMaster,
                                             kCMIOObjectPropertyScopeGlobal,
                                             kCMIOObjectPropertyElementMain};
    Boolean has_master = CMIOObjectHasProperty(kCMIOObjectSystemObject, &master_addr);
    UInt32 is_master = 0;
    settable = true;
    size = 0;
    used = 0;
    st_set = CMIOObjectIsPropertySettable(kCMIOObjectSystemObject, &master_addr, &settable);
    st_sz = CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &master_addr, 0, NULL, &size);
    st_get = CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &master_addr, 0, NULL,
                                       sizeof(is_master), &used, &is_master);
    check("system_process_is_master", has_master && st_set == kCMIOHardwareNoError && !settable &&
                                          st_sz == kCMIOHardwareNoError && size == sizeof(UInt32) &&
                                          st_get == kCMIOHardwareNoError && is_master == 1);

    /* 7. System object AllowScreenCaptureDevices */
    CMIOObjectPropertyAddress asc_addr = {kCMIOHardwarePropertyAllowScreenCaptureDevices,
                                          kCMIOObjectPropertyScopeGlobal,
                                          kCMIOObjectPropertyElementMain};
    Boolean has_asc = CMIOObjectHasProperty(kCMIOObjectSystemObject, &asc_addr);
    UInt32 allow_sc = 99;
    settable = false;
    size = 0;
    used = 0;
    st_set = CMIOObjectIsPropertySettable(kCMIOObjectSystemObject, &asc_addr, &settable);
    st_sz = CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &asc_addr, 0, NULL, &size);
    st_get = CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &asc_addr, 0, NULL,
                                       sizeof(allow_sc), &used, &allow_sc);
    check("system_allow_screen_capture",
          has_asc && st_set == kCMIOHardwareNoError && settable && st_sz == kCMIOHardwareNoError &&
              size == sizeof(UInt32) && st_get == kCMIOHardwareNoError &&
              (allow_sc == 0 || allow_sc == 1));

    /* 8. System object Devices query */
    CMIOObjectPropertyAddress dev_addr = {kCMIOHardwarePropertyDevices,
                                          kCMIOObjectPropertyScopeGlobal,
                                          kCMIOObjectPropertyElementMain};
    size = 0;
    used = 0;
    st_sz = CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &dev_addr, 0, NULL, &size);
    int devices_ok = 0;
    if (st_sz == kCMIOHardwareNoError && (size % sizeof(CMIOObjectID) == 0)) {
        CMIOObjectID dev_buf[16];
        UInt32 dreq = (size <= sizeof(dev_buf)) ? size : (UInt32)sizeof(dev_buf);
        st_get = CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &dev_addr, 0, NULL, dreq, &used,
                                           dev_buf);
        devices_ok = (st_get == kCMIOHardwareNoError && used <= dreq);
    } else if (st_sz == kCMIOHardwareUnspecifiedError ||
               st_sz == kCMIOHardwareUnknownPropertyError) {
        devices_ok = 1;
    }
    check("system_devices_query", devices_ok);

    /* 9. Bad object IDs return kCMIOHardwareBadObjectError */
    UInt32 dummy = 0;
    check("bad_object_zero",
          !CMIOObjectHasProperty(kCMIOObjectUnknown, &class_addr) &&
              CMIOObjectIsPropertySettable(kCMIOObjectUnknown, &class_addr, &settable) ==
                  kCMIOHardwareBadObjectError &&
              CMIOObjectGetPropertyDataSize(kCMIOObjectUnknown, &class_addr, 0, NULL, &size) ==
                  kCMIOHardwareBadObjectError &&
              CMIOObjectGetPropertyData(kCMIOObjectUnknown, &class_addr, 0, NULL, sizeof(dummy),
                                        &used, &dummy) == kCMIOHardwareBadObjectError &&
              CMIOObjectSetPropertyData(kCMIOObjectUnknown, &class_addr, 0, NULL, sizeof(dummy),
                                        &dummy) == kCMIOHardwareBadObjectError);

    check("bad_object_invalid",
          !CMIOObjectHasProperty(999999U, &class_addr) &&
              CMIOObjectIsPropertySettable(999999U, &class_addr, &settable) ==
                  kCMIOHardwareBadObjectError &&
              CMIOObjectGetPropertyDataSize(999999U, &class_addr, 0, NULL, &size) ==
                  kCMIOHardwareBadObjectError &&
              CMIOObjectGetPropertyData(999999U, &class_addr, 0, NULL, sizeof(dummy), &used,
                                        &dummy) == kCMIOHardwareBadObjectError &&
              CMIOObjectSetPropertyData(999999U, &class_addr, 0, NULL, sizeof(dummy), &dummy) ==
                  kCMIOHardwareBadObjectError);

    /* 10. Unknown property returns kCMIOHardwareUnknownPropertyError */
    CMIOObjectPropertyAddress unk_addr = {'zzzz', kCMIOObjectPropertyScopeGlobal,
                                          kCMIOObjectPropertyElementMain};
    check("unknown_property",
          !CMIOObjectHasProperty(kCMIOObjectSystemObject, &unk_addr) &&
              CMIOObjectIsPropertySettable(kCMIOObjectSystemObject, &unk_addr, &settable) ==
                  kCMIOHardwareUnknownPropertyError &&
              CMIOObjectGetPropertyDataSize(kCMIOObjectSystemObject, &unk_addr, 0, NULL, &size) ==
                  kCMIOHardwareUnknownPropertyError &&
              CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &unk_addr, 0, NULL, sizeof(dummy),
                                        &used, &dummy) == kCMIOHardwareUnknownPropertyError &&
              CMIOObjectSetPropertyData(kCMIOObjectSystemObject, &unk_addr, 0, NULL, sizeof(dummy),
                                        &dummy) == kCMIOHardwareUnknownPropertyError);

    /* 11. Undersized buffer returns kCMIOHardwareBadPropertySizeError */
    used = 99;
    st_get =
        CMIOObjectGetPropertyData(kCMIOObjectSystemObject, &class_addr, 0, NULL, 2, &used, &dummy);
    check("bad_property_size", st_get == kCMIOHardwareBadPropertySizeError);

    /* 12. Setting read-only property returns kCMIOHardwareIllegalOperationError */
    OSStatus st_ro = CMIOObjectSetPropertyData(kCMIOObjectSystemObject, &class_addr, 0, NULL,
                                               sizeof(dummy), &dummy);
    check("set_readonly_error", st_ro == kCMIOHardwareIllegalOperationError);

    /* 13. Property listener proc add/remove */
    OSStatus st_la = CMIOObjectAddPropertyListener(kCMIOObjectSystemObject, &owned_addr,
                                                   cmio_test_listener, NULL);
    OSStatus st_lr = CMIOObjectRemovePropertyListener(kCMIOObjectSystemObject, &owned_addr,
                                                      cmio_test_listener, NULL);
    OSStatus st_la_bad =
        CMIOObjectAddPropertyListener(kCMIOObjectUnknown, &owned_addr, cmio_test_listener, NULL);
    check("listener_proc", st_la == kCMIOHardwareNoError && st_lr == kCMIOHardwareNoError &&
                               st_la_bad == kCMIOHardwareBadObjectError);

    /* 14. Property listener block add/remove */
    dispatch_queue_t q = dispatch_queue_create("org.edenos.cmio.parity", DISPATCH_QUEUE_SERIAL);
    CMIOObjectPropertyListenerBlock blk = ^(UInt32 n, const CMIOObjectPropertyAddress addrs[]) {
        (void)n;
        (void)addrs;
    };
    OSStatus st_lba =
        CMIOObjectAddPropertyListenerBlock(kCMIOObjectSystemObject, &owned_addr, q, blk);
    OSStatus st_lbr =
        CMIOObjectRemovePropertyListenerBlock(kCMIOObjectSystemObject, &owned_addr, q, blk);
    OSStatus st_lba_bad =
        CMIOObjectAddPropertyListenerBlock(kCMIOObjectUnknown, &owned_addr, q, blk);
    OSStatus st_lbr_bad =
        CMIOObjectRemovePropertyListenerBlock(kCMIOObjectUnknown, &owned_addr, q, blk);
    dispatch_release(q);
    check("listener_block", st_lba == kCMIOHardwareNoError && st_lbr == kCMIOHardwareNoError &&
                                st_lba_bad == kCMIOHardwareBadObjectError &&
                                st_lbr_bad == kCMIOHardwareBadObjectError);

    /* 15. CMIOObjectShow symbol linkage */
    void (*show_fn)(CMIOObjectID) = &CMIOObjectShow;
    check("object_show_symbol", show_fn != NULL);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-COREMEDIAIO-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
