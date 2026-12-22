/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/xattr.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: ok=%d\n", name, cond ? 1 : 0);
    fflush(stdout);
}

static OSErr test_ae_handler(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    (void)ev;
    (void)reply;
    (void)refcon;
    return noErr;
}

int main(int argc, char **argv) {
    int freedom_mode = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--freedom") == 0) {
            freedom_mode = 1;
        }
    }

    if (freedom_mode) {
        const char *bid = "com.googlecode.iterm2";
        AEAddressDesc target = {typeNull, NULL};
        OSErr rc = AECreateDesc(typeApplicationBundleID, bid, (Size)strlen(bid), &target);
        check("ae_freedom_target_create", rc == noErr);
        OSStatus st_allow = AEDeterminePermissionToAutomateTarget(&target, 'aevt', 'odoc', true);
        check("ae_freedom_perm_allowed", st_allow == noErr);
        OSStatus st_null = AEDeterminePermissionToAutomateTarget(NULL, 'aevt', 'odoc', false);
        check("ae_freedom_perm_null_param", st_null == paramErr);
        OSStatus st_bnull = CSBackupSetItemExcluded(NULL, true, false);
        check("cs_backup_null_url_param", st_bnull == paramErr);
        (void)AEDisposeDesc(&target);
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-CORESERVICES-AE-FREEDOM-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }

    /* 1. ABI sizes, offsets, and error constants */
    check("ae_abi_sizes",
          sizeof(AEDesc) == 12 && offsetof(AEDesc, dataHandle) == 4 && sizeof(AppleEvent) == 12 &&
              sizeof(AEAddressDesc) == 12 && sizeof(AERecord) == 12 && sizeof(AEEventClass) == 4 &&
              sizeof(AEEventID) == 4 && sizeof(AEReturnID) == 2 && sizeof(AETransactionID) == 4 &&
              sizeof(DescType) == 4 && sizeof(AEKeyword) == 4 && sizeof(AESendMode) == 4 &&
              sizeof(AESendPriority) == 2 && sizeof(AEEventHandlerUPP) == sizeof(void *) &&
              sizeof(AEStreamRef) == sizeof(void *) && sizeof(SRefCon) == sizeof(void *));

    check("ae_error_constants", errAEDescNotFound == -1701 && errAEWrongDataType == -1703 &&
                                    errAENotAEDesc == -1704 && errAEHandlerNotFound == -1717 &&
                                    procNotFound == -600 && paramErr == -50);

    /* 2. AECreateDesc / AEGetDescDataSize / AEGetDescData / AEDisposeDesc */
    const char payload[] = "EdenOS-AE-Payload";
    const Size payloadLen = (Size)(sizeof(payload) - 1);
    AEDesc desc = {typeNull, NULL};
    OSErr rc = AECreateDesc(typeUTF8Text, payload, payloadLen, &desc);
    check("ae_create_desc", rc == noErr && desc.descriptorType == typeUTF8Text);

    Size sz = AEGetDescDataSize(&desc);
    check("ae_get_desc_data_size", sz == payloadLen);

    char buf[64];
    memset(buf, 0, sizeof(buf));
    rc = AEGetDescData(&desc, buf, (Size)sizeof(buf));
    check("ae_get_desc_data_full", rc == noErr && memcmp(buf, payload, (size_t)payloadLen) == 0);

    char truncBuf[8];
    memset(truncBuf, 0, sizeof(truncBuf));
    rc = AEGetDescData(&desc, truncBuf, 6);
    check("ae_get_desc_data_trunc", rc == noErr && memcmp(truncBuf, "EdenOS", 6) == 0);

    rc = AEDisposeDesc(&desc);
    check("ae_dispose_desc",
          rc == noErr && desc.descriptorType == typeNull && desc.dataHandle == NULL);
    check("ae_dispose_desc_twice", AEDisposeDesc(&desc) == noErr);

    AEDesc nullDesc = {typeChar, NULL};
    rc = AECreateDesc(typeNull, NULL, 0, &nullDesc);
    check("ae_create_desc_null",
          rc == noErr && nullDesc.descriptorType == typeNull && AEGetDescDataSize(&nullDesc) == 0);
    (void)AEDisposeDesc(&nullDesc);

    /* 3. AECreateAppleEvent + AEPutParamPtr / AEPutParamDesc / AEGetParamPtr / AEGetParamDesc */
    const char targetBid[] = "com.apple.Finder";
    AEAddressDesc target = {typeNull, NULL};
    rc = AECreateDesc(typeApplicationBundleID, targetBid, (Size)(sizeof(targetBid) - 1), &target);
    check("ae_target_desc", rc == noErr);

    AppleEvent ev = {typeNull, NULL};
    rc = AECreateAppleEvent('aevt', 'odoc', &target, kAutoGenerateReturnID, kAnyTransactionID, &ev);
    check("ae_create_apple_event", rc == noErr && ev.descriptorType == typeAppleEvent);

    const char fileArg[] = "hello.txt";
    rc = AEPutParamPtr(&ev, keyDirectObject, typeUTF8Text, fileArg, (Size)(sizeof(fileArg) - 1));
    check("ae_put_param_ptr", rc == noErr);

    DescType actualType = 0;
    Size actualSize = 0;
    memset(buf, 0, sizeof(buf));
    rc = AEGetParamPtr(&ev, keyDirectObject, typeUTF8Text, &actualType, buf, (Size)sizeof(buf),
                       &actualSize);
    check("ae_get_param_ptr_exact", rc == noErr && actualType == typeUTF8Text && actualSize == 9 &&
                                        memcmp(buf, fileArg, 9) == 0);

    actualType = 0;
    actualSize = 0;
    memset(truncBuf, 0, sizeof(truncBuf));
    rc = AEGetParamPtr(&ev, keyDirectObject, typeWildCard, &actualType, truncBuf, 5, &actualSize);
    check("ae_get_param_ptr_wildcard_trunc", rc == noErr && actualType == typeUTF8Text &&
                                                 actualSize == 9 &&
                                                 memcmp(truncBuf, "hello", 5) == 0);

    rc = AEGetParamPtr(&ev, 'zzzz', typeWildCard, &actualType, buf, (Size)sizeof(buf), &actualSize);
    check("ae_get_param_ptr_not_found", rc == errAEDescNotFound);

    int32_t numVal = 0x12345678;
    AEDesc numDesc = {typeNull, NULL};
    rc = AECreateDesc(typeSInt32, &numVal, (Size)sizeof(numVal), &numDesc);
    check("ae_num_desc_create", rc == noErr);

    rc = AEPutParamDesc(&ev, 'nump', &numDesc);
    check("ae_put_param_desc", rc == noErr);

    AEDesc outNumDesc = {typeNull, NULL};
    rc = AEGetParamDesc(&ev, 'nump', typeSInt32, &outNumDesc);
    int32_t readVal = 0;
    OSErr rcData = AEGetDescData(&outNumDesc, &readVal, (Size)sizeof(readVal));
    check("ae_get_param_desc_roundtrip",
          rc == noErr && outNumDesc.descriptorType == typeSInt32 &&
              AEGetDescDataSize(&outNumDesc) == (Size)sizeof(int32_t) && rcData == noErr &&
              readVal == numVal);

    int32_t newVal = 0x0BADF00D;
    rc = AEPutParamPtr(&ev, 'nump', typeSInt32, &newVal, (Size)sizeof(newVal));
    int32_t updatedVal = 0;
    actualSize = 0;
    OSErr rcUpd = AEGetParamPtr(&ev, 'nump', typeSInt32, &actualType, &updatedVal,
                                (Size)sizeof(updatedVal), &actualSize);
    check("ae_put_param_overwrite", rc == noErr && rcUpd == noErr &&
                                        actualSize == (Size)sizeof(int32_t) &&
                                        updatedVal == newVal);

    (void)AEDisposeDesc(&outNumDesc);
    (void)AEDisposeDesc(&numDesc);
    (void)AEDisposeDesc(&ev);
    (void)AEDisposeDesc(&target);

    /* 4. AEStreamCreateEvent / AEStreamWriteKeyDesc / AEStreamClose */
    const char vlcBid[] = "org.videolan.vlc";
    AEStreamRef stream =
        AEStreamCreateEvent('core', 'getd', typeApplicationBundleID, vlcBid,
                            (Size)(sizeof(vlcBid) - 1), kAutoGenerateReturnID, kAnyTransactionID);
    check("ae_stream_create", stream != NULL);

    const char streamStr[] = "vlc-stream-item";
    OSStatus sst1 =
        AEStreamWriteKeyDesc(stream, keyDirectObject, typeUTF8Text, streamStr, (Size)15);
    int32_t s42 = 42;
    OSStatus sst2 = AEStreamWriteKeyDesc(stream, 'num1', typeSInt32, &s42, (Size)sizeof(s42));
    check("ae_stream_write_key_desc", sst1 == noErr && sst2 == noErr);

    AppleEvent streamEv = {typeNull, NULL};
    OSStatus sstClose = AEStreamClose(stream, &streamEv);
    check("ae_stream_close", sstClose == noErr && streamEv.descriptorType == typeAppleEvent);

    memset(buf, 0, sizeof(buf));
    actualType = 0;
    actualSize = 0;
    rc = AEGetParamPtr(&streamEv, keyDirectObject, typeUTF8Text, &actualType, buf,
                       (Size)sizeof(buf), &actualSize);
    check("ae_stream_readback_str", rc == noErr && actualType == typeUTF8Text && actualSize == 15 &&
                                        memcmp(buf, streamStr, 15) == 0);

    int32_t s42Out = 0;
    actualType = 0;
    actualSize = 0;
    rc = AEGetParamPtr(&streamEv, 'num1', typeSInt32, &actualType, &s42Out, (Size)sizeof(s42Out),
                       &actualSize);
    check("ae_stream_readback_int", rc == noErr && actualType == typeSInt32 &&
                                        actualSize == (Size)sizeof(int32_t) && s42Out == 42);
    (void)AEDisposeDesc(&streamEv);

    /* 5. AEInstallEventHandler / AERemoveEventHandler */
    rc = AEInstallEventHandler('eden', 'tst1', test_ae_handler, (SRefCon)(uintptr_t)0x1234, false);
    check("ae_install_handler", rc == noErr);
    rc = AEInstallEventHandler('eden', 'tst1', test_ae_handler, (SRefCon)(uintptr_t)0x5678, false);
    check("ae_install_handler_replace", rc == noErr);
    rc = AERemoveEventHandler('eden', 'tst1', test_ae_handler, false);
    check("ae_remove_handler", rc == noErr);
    rc = AERemoveEventHandler('eden', 'tst1', test_ae_handler, false);
    check("ae_remove_handler_missing", rc == errAEHandlerNotFound);

    /* 6. AEDeterminePermissionToAutomateTarget symbol check (macOS-clean) */
    OSStatus (*permFn)(const AEAddressDesc *, AEEventClass, AEEventID, Boolean) =
        &AEDeterminePermissionToAutomateTarget;
    check("ae_determine_permission_symbol", permFn != NULL);

    /* 7. CSBackupSetItemExcluded on a temp file */
    char tmpPath[128];
    snprintf(tmpPath, sizeof(tmpPath), "/tmp/eden_cs_backup_test_%d.tmp", (int)getpid());
    int fd = open(tmpPath, O_CREAT | O_TRUNC | O_RDWR, 0600);
    check("cs_backup_tmp_create", fd >= 0);
    if (fd >= 0) {
        (void)write(fd, "ok", 2);
        close(fd);
    }

    CFURLRef fileUrl = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)tmpPath, (CFIndex)strlen(tmpPath), false);
    check("cs_backup_url_create", fileUrl != NULL);

    static const char kBackupXattr[] = "com.apple.metadata:com_apple_backup_excludeItem";
    OSStatus bSet = CSBackupSetItemExcluded(fileUrl, true, false);
    ssize_t xlenSet = getxattr(tmpPath, kBackupXattr, NULL, 0, 0, XATTR_NOFOLLOW);
    check("cs_backup_set_excluded", bSet == noErr && xlenSet > 0);

    OSStatus bClr = CSBackupSetItemExcluded(fileUrl, false, false);
    ssize_t xlenClr = getxattr(tmpPath, kBackupXattr, NULL, 0, 0, XATTR_NOFOLLOW);
    check("cs_backup_clear_excluded", bClr == noErr && xlenClr < 0 && errno == ENOATTR);

    if (fileUrl != NULL) {
        CFRelease(fileUrl);
    }
    (void)unlink(tmpPath);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-CORESERVICES-AE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
