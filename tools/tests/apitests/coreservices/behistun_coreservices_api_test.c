/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 CoreServices parity probe: LaunchServices, Metadata, Memory,
 * Volume/Alias, TextEncoding, Resource Manager and AppleEvent descriptors. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

static const char *cs(CFStringRef s) {
    static char b[4][1024];
    static int k;
    char *o = b[k++ & 3];
    if (!s || CFGetTypeID(s) != CFStringGetTypeID()) return "(null)";
    if (!CFStringGetCString(s, o, 1024, kCFStringEncodingUTF8)) return "(bad)";
    return o;
}
static void pval(const char *key, CFTypeRef v) {
    if (!v) { printf("CHECK %s: null\n", key); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) printf("CHECK %s: %s\n", key, cs((CFStringRef)v));
    else if (t == CFNumberGetTypeID()) {
        long long n = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &n);
        printf("CHECK %s: %lld\n", key, n);
    } else if (t == CFDateGetTypeID()) printf("CHECK %s: date\n", key);
    else if (t == CFArrayGetTypeID()) printf("CHECK %s: array\n", key);
    else printf("CHECK %s: type\n", key);
}

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}
static void wr32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v;
}
static void wr16(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v;
}

static int make_resource_fork(const char *path, const char *data, size_t dlen) {
    const uint32_t dataOff = 256;
    size_t dataLen = 4 + dlen;
    /* type list: count-1(2) + type entry(8) + ref entry(12) = 22 */
    uint16_t nameOff = 28 + 22;
    size_t mapLen = nameOff + 1;
    uint32_t mapOff = dataOff + (uint32_t)dataLen;
    size_t total = mapOff + mapLen;
    unsigned char *fork = (unsigned char *)calloc(1, total);
    if (!fork) return -1;
    wr32(fork + 0, dataOff);
    wr32(fork + 4, mapOff);
    wr32(fork + 8, (uint32_t)dataLen);
    wr32(fork + 12, (uint32_t)mapLen);
    wr32(fork + dataOff, (uint32_t)dlen);
    memcpy(fork + dataOff + 4, data, dlen);
    unsigned char *map = fork + mapOff;
    memcpy(map, fork, 16);
    wr16(map + 24, 28);
    wr16(map + 26, nameOff);
    unsigned char *tl = map + 28;
    wr16(tl + 0, 0);
    memcpy(tl + 2, "TEXT", 4);
    wr16(tl + 6, 0);
    wr16(tl + 8, 10);
    unsigned char *re = tl + 10;
    wr16(re + 0, 128);
    wr16(re + 2, 0xFFFF);
    re[4] = 0;
    re[5] = 0; re[6] = 0; re[7] = 0;
    wr32(re + 8, 0);
    map[nameOff] = 0;
    int rc = setxattr(path, "com.apple.ResourceFork", fork, total, 0, 0);
    free(fork);
    return rc;
}

int main(void) {
    setbuf(stdout, NULL);
    printf("CHECK md_const_mtime: %s\n", cs(kMDItemContentModificationDate));
    printf("CHECK md_const_ctype: %s\n", cs(kMDItemContentType));
    printf("CHECK md_const_ctree: %s\n", cs(kMDItemContentTypeTree));
    printf("CHECK md_const_dname: %s\n", cs(kMDItemDisplayName));
    printf("CHECK md_const_fsname: %s\n", cs(kMDItemFSName));
    printf("CHECK md_const_fssize: %s\n", cs(kMDItemFSSize));
    printf("CHECK md_const_kind: %s\n", cs(kMDItemKind));
    printf("CHECK md_const_path: %s\n", cs(kMDItemPath));

    char dir[512], file[600];
    snprintf(dir, sizeof(dir), "/tmp/behistun183-%d", (int)getpid());
    mkdir(dir, 0755);
    snprintf(file, sizeof(file), "%s/hello.txt", dir);
    FILE *f = fopen(file, "w");
    if (f) { fputs("hello world\n", f); fclose(f); }

    CFStringRef fspath = CFStringCreateWithFileSystemRepresentation(NULL, file);
    CFURLRef fileURL = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)file,
                                                               (CFIndex)strlen(file), false);
    MDItemRef item = MDItemCreate(NULL, fspath);
    MDItemRef itemURL = MDItemCreateWithURL(NULL, fileURL);
    printf("CHECK md_item_nonnull: %d\n", item != NULL);
    printf("CHECK md_itemurl_nonnull: %d\n", itemURL != NULL);
    if (itemURL) CFRelease(itemURL);
    if (item) {
        CFTypeRef v;
        v = MDItemCopyAttribute(item, kMDItemPath);
        printf("CHECK md_path_basename: %s\n",
               (v && CFStringHasSuffix(v, CFSTR("/hello.txt"))) ? "hello.txt" : "bad");
        if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemFSName); pval("md_fsname", v); if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemDisplayName); pval("md_displayname", v); if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemContentType); pval("md_contenttype", v); if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemContentTypeTree);
        if (v && CFGetTypeID(v) == CFArrayGetTypeID()) {
            printf("CHECK md_tree0: %s\n",
                   CFArrayGetCount((CFArrayRef)v) > 0
                       ? cs((CFStringRef)CFArrayGetValueAtIndex((CFArrayRef)v, 0)) : "(none)");
        } else printf("CHECK md_tree0: (null)\n");
        if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemKind); pval("md_kind", v); if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemFSSize); pval("md_fssize", v); if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, kMDItemContentModificationDate); pval("md_mtime", v); if (v) CFRelease(v);
        v = MDItemCopyAttribute(item, CFSTR("kMDItemDoesNotExist"));
        printf("CHECK md_missing_null: %d\n", v == NULL);
        if (v) CFRelease(v);
        CFArrayRef names = MDItemCopyAttributeNames(item);
        printf("CHECK md_names_nonnull: %d\n", names != NULL);
        if (names) CFRelease(names);
        const void *one = kMDItemPath;
        CFArrayRef wa = CFArrayCreate(NULL, &one, 1, &kCFTypeArrayCallBacks);
        CFDictionaryRef d = MDItemCopyAttributes(item, wa);
        printf("CHECK md_attrs_dict: %ld\n", d ? (long)CFDictionaryGetCount(d) : -1L);
        if (d) CFRelease(d);
        if (wa) CFRelease(wa);
        CFRelease(item);
    }
    printf("CHECK md_create_missing_null: %d\n",
           MDItemCreate(NULL, CFSTR("/tmp/behistun183-no-such-file")) == NULL);

    /* Metadata query scoped to the temp directory. */
    CFStringRef qstr = CFSTR("kMDItemFSName == \"hello.txt\"");
    MDQueryRef q = MDQueryCreate(NULL, qstr, NULL, NULL);
    printf("CHECK mdq_nonnull: %d\n", q != NULL);
    if (q) {
        CFStringRef scopeStr = CFStringCreateWithFileSystemRepresentation(NULL, dir);
        CFArrayRef scope = CFArrayCreate(NULL, (const void **)&scopeStr, 1, &kCFTypeArrayCallBacks);
        MDQuerySetSearchScope(q, scope, 0);
        CFRelease(scope); CFRelease(scopeStr);
        MDQuerySetMaxCount(q, 5);
        printf("CHECK mdq_exec: %d\n", MDQueryExecute(q, kMDQuerySynchronous) ? 1 : 0);
        /* Result delivery timing is host-index dependent; Eden-specific query
         * behavior is checked in tools/tests/unittests/behistun/spotlight_test.c. */
        MDQueryStop(q);
        CFRelease(q);
    }

    /* LaunchServices */
    printf("CHECK ls_roles_null: %d\n",
           LSCopyAllRoleHandlersForContentType(NULL, kLSRolesAll) == NULL ? 1 : 0);
    printf("CHECK ls_getapp_null: %d\n",
           (int)LSGetApplicationForURL(NULL, kLSRolesAll, NULL, NULL));
    printf("CHECK ls_kind_null: %d\n", (int)LSCopyKindStringForURL(NULL, NULL));
    CFStringRef kind = NULL;
    OSStatus kst = LSCopyKindStringForURL(fileURL, &kind);
    printf("CHECK ls_kind_st: %d\n", (int)kst);
    printf("CHECK ls_kind: %s\n", cs(kind));
    if (kind) CFRelease(kind);
    LSApplicationParameters ap; memset(&ap, 0, sizeof(ap));
    ProcessSerialNumber outPSN;
    printf("CHECK ls_open_null: %d\n", (int)LSOpenApplication(NULL, &outPSN));
    printf("CHECK ls_ap_layout: size=%zu off=%zu\n", sizeof(LSApplicationParameters),
           offsetof(LSApplicationParameters, application));

    /* Memory Manager */
    Handle h0 = NewHandle(0);
    printf("CHECK newhandle0: nonnull=%d size=%ld\n", h0 != NULL,
           h0 ? (long)GetHandleSize(h0) : -1L);
    if (h0) DisposeHandle(h0);
    Handle h16 = NewHandle(16);
    printf("CHECK newhandle16: nonnull=%d size=%ld zero=%d\n", h16 != NULL,
           h16 ? (long)GetHandleSize(h16) : -1L, h16 ? ((*h16)[0] == 0) : -1);
    if (h16) DisposeHandle(h16);

    /* Volumes */
    FSVolumeRefNum vol = 0;
    HFSUniStr255 vname; memset(&vname, 0, sizeof(vname));
    FSRef root; memset(&root, 0, sizeof(root));
    OSStatus vst = FSGetVolumeInfo(kFSInvalidVolumeRefNum, 1, &vol, kFSVolInfoNone,
                                   NULL, &vname, &root);
    printf("CHECK fsvol_idx1: st=%d vol_pos=%d name_pos=%d\n", (int)vst,
           vol != 0, vname.length > 0);
    UInt8 rootPath[1024]; memset(rootPath, 0, sizeof(rootPath));
    if (vst == 0) {
        printf("CHECK fsvol_root: %d\n",
               FSRefMakePath(&root, rootPath, sizeof(rootPath)) == 0 &&
               strcmp((char *)rootPath, "/") == 0);
    }
    FSVolumeInfo vi;
    memset(&vi, 0, sizeof(vi));
    FSVolumeRefNum vol2 = 0;
    HFSUniStr255 vname2;
    memset(&vname2, 0, sizeof(vname2));
    FSRef root2;
    memset(&root2, 0, sizeof(root2));
    OSStatus vst2 = FSGetVolumeInfo(kFSInvalidVolumeRefNum, 1, &vol2,
                                    kFSVolInfoGettableInfo, &vi, &vname2, &root2);
    printf("CHECK fsvol_info_st: %d\n", (int)vst2);
    if (vst2 == 0) {
        printf("CHECK fsvol_info_name: %d\n", vname2.length > 0);
        printf("CHECK fsvol_info_sizes: total_pos=%d free_le_total=%d\n",
               vi.totalBytes > 0, vi.freeBytes <= vi.totalBytes);
        printf("CHECK fsvol_info_blocks: bs_pos=%d total_pos=%d free_le_total=%d\n",
               vi.blockSize > 0, vi.totalBlocks > 0, vi.freeBlocks <= vi.totalBlocks);
        printf("CHECK fsvol_info_dates: create=%d modify=%d\n",
               (vi.createDate.highSeconds != 0 || vi.createDate.lowSeconds != 0 ||
                vi.createDate.fraction != 0),
               (vi.modifyDate.highSeconds != 0 || vi.modifyDate.lowSeconds != 0 ||
                vi.modifyDate.fraction != 0));
        printf("CHECK fsvol_info_flags: default=%d\n",
               (vi.flags & kFSVolFlagDefaultVolumeMask) != 0);
        printf("CHECK fsvol_info_sig: pos=%d\n", vi.signature != 0);
    }
    printf("CHECK fsvol_bad_idx: %d\n",
           (int)FSGetVolumeInfo(kFSInvalidVolumeRefNum, 9999, NULL, kFSVolInfoNone,
                                NULL, NULL, NULL));
    printf("CHECK fsvol_bad_vol: %d\n",
           (int)FSGetVolumeInfo((FSVolumeRefNum)9999, 0, NULL, kFSVolInfoNone,
                                NULL, NULL, NULL));

    /* Text encodings */
    printf("CHECK te_base_utf8: %#x\n",
           (unsigned)GetTextEncodingBase(kTextEncodingUnicodeDefault + kUnicodeUTF8Format));
    printf("CHECK te_base_macroman: %#x\n",
           (unsigned)GetTextEncodingBase(kTextEncodingMacRoman));
    TextEncoding enc = 0;
    printf("CHECK uproman: e=%d enc=%#x\n",
           (int)UpgradeScriptInfoToTextEncoding(smRoman, 0, 0, NULL, &enc),
           (unsigned)enc);
    enc = 0;
    printf("CHECK upjapanese: e=%d\n",
           (int)UpgradeScriptInfoToTextEncoding(smJapanese, 0, 0, NULL, &enc));
    enc = 0;
    printf("CHECK upcyrillic: e=%d\n",
           (int)UpgradeScriptInfoToTextEncoding(smCyrillic, 0, 0, NULL, &enc));

    /* Alias */
    FSRef fileRef; memset(&fileRef, 0, sizeof(fileRef));
    OSStatus fst = FSPathMakeRef((const UInt8 *)file, &fileRef, NULL);
    printf("CHECK fspath: st=%d\n", (int)fst);
    AliasHandle ah = NULL;
    OSErr ae = FSNewAlias(NULL, &fileRef, &ah);
    printf("CHECK alias_new: e=%d nonnull=%d\n", (int)ae, ah != NULL);
    if (ah) {
        FSRef target; memset(&target, 0, sizeof(target));
        Boolean was = 0;
        ae = FSResolveAliasWithMountFlags(NULL, ah, &target, &was, 0);
        printf("CHECK alias_resolve: e=%d was=%d same=%d\n", (int)ae, was ? 1 : 0,
               memcmp(&target, &fileRef, sizeof(target)) == 0);
        FSRef t2 = fileRef; Boolean was2 = 0, isDir = 0;
        ae = FSResolveAliasFileWithMountFlags(&t2, true, &isDir, &was2, 0);
        printf("CHECK alias_file_plain: e=%d was=%d isdir=%d same=%d\n", (int)ae,
               was2 ? 1 : 0, isDir ? 1 : 0,
               memcmp(&t2, &fileRef, sizeof(t2)) == 0);
        DisposeHandle((Handle)ah);
    }
    printf("CHECK alias_resolve_null: %d\n",
           (int)FSResolveAliasWithMountFlags(NULL, NULL, NULL, NULL, 0));

    /* Resource Manager (crafted resource fork in the file's xattr) */
    int xrc = make_resource_fork(file, "hi there", 8);
    printf("CHECK res_fork_set: %d\n", xrc == 0);
    if (xrc == 0) {
        ResFileRefNum rf = FSOpenResFile(&fileRef, fsRdPerm);
        printf("CHECK res_open: ok=%d\n", rf != -1);
        if (rf != -1) {
            printf("CHECK res_cur: %d\n", CurResFile() == rf);
            printf("CHECK res_count_text: %d\n", (int)Count1Resources('TEXT'));
            Handle rh = Get1Resource('TEXT', 128);
            printf("CHECK res_get: nonnull=%d size=%ld data=%s\n", rh != NULL,
                   rh ? (long)GetHandleSize(rh) : -1L,
                   (rh && GetHandleSize(rh) == 8 &&
                    memcmp(*rh, "hi there", 8) == 0) ? "ok" : "bad");
            Handle ri = Get1IndResource('TEXT', 1);
            printf("CHECK res_ind: same=%d\n", ri != NULL && ri == rh);
            printf("CHECK res_missing: null=%d\n",
                   Get1Resource('TEXT', 129) == NULL);
            CloseResFile(rf);
            printf("CHECK res_closed: cur_closed=%d\n",
                   CurResFile() == kResFileNotOpened);
        }
    }
    printf("CHECK res_count1_nores: %d\n", (int)Count1Resources(0));
    printf("CHECK res_get1_nores: null=%d\n", Get1Resource(0, 0) == NULL);
    UseResFile(-1);
    CloseResFile(-1);

    /* AppleEvent descriptor model */
    AEDesc nullDesc;
    AEInitializeDesc(&nullDesc);
    printf("CHECK ae_init: type=%#x handle_null=%d\n", (unsigned)nullDesc.descriptorType,
           nullDesc.dataHandle == NULL);
    AppleEvent ev;
    AECreateAppleEvent(kCoreEventClass, kAEOpenApplication, NULL,
                       kAutoGenerateReturnID, kAnyTransactionID, &ev);
    SInt32 fortyTwo = 42;
    AEPutParamPtr(&ev, keyDirectObject, typeSInt32, &fortyTwo, sizeof(fortyTwo));
    long count = -1;
    printf("CHECK ae_count_st: %d\n", (int)AECountItems((AEDescList *)&ev, &count));
    printf("CHECK ae_count: %ld\n", count);
    DescType at = 0; Size asz = 0; SInt32 outv = 0;
    OSErr aer = AEGetAttributePtr(&ev, keyEventClassAttr, typeType, &at, &outv,
                                  sizeof(outv), &asz);
    printf("CHECK ae_attr_class: e=%d type=%#x size=%ld val=%#x\n", (int)aer,
           (unsigned)at, (long)asz, (unsigned)outv);
    aer = AEGetAttributePtr(&ev, keyEventIDAttr, typeType, &at, &outv, sizeof(outv), &asz);
    printf("CHECK ae_attr_id: e=%d type=%#x size=%ld val=%#x\n", (int)aer,
           (unsigned)at, (long)asz, (unsigned)outv);
    aer = AEGetAttributePtr(&ev, keyReturnIDAttr, typeSInt16, &at, &outv,
                            sizeof(outv), &asz);
    printf("CHECK ae_attr_retid: e=%d type=%#x size=%ld\n", (int)aer, (unsigned)at,
           (long)asz);
    aer = AEGetAttributePtr(&ev, keyTransactionIDAttr, typeSInt32, &at, &outv,
                            sizeof(outv), &asz);
    printf("CHECK ae_attr_tran: e=%d type=%#x size=%ld val=%d\n", (int)aer,
           (unsigned)at, (long)asz, (int)outv);
    aer = AEGetAttributePtr(&ev, keyAddressAttr, typeWildCard, &at, &outv,
                            sizeof(outv), &asz);
    printf("CHECK ae_attr_addr: e=%d\n", (int)aer);
    aer = AEGetAttributePtr(&ev, keyMissedKeywordAttr, typeType, &at, &outv,
                            sizeof(outv), &asz);
    printf("CHECK ae_attr_missing: e=%d\n", (int)aer);
    AEDesc dup;
    AEInitializeDesc(&dup);
    aer = AEDuplicateDesc(&ev, &dup);
    printf("CHECK ae_dup: e=%d type=%#x\n", (int)aer, (unsigned)dup.descriptorType);
    long dcount = -1;
    AECountItems((AEDescList *)&dup, &dcount);
    printf("CHECK ae_dup_count: %ld\n", dcount);
    AEKeyword nk = 0; DescType nt = 0; SInt32 nv = 0; Size nsz = 0;
    aer = AEGetNthPtr((AEDescList *)&dup, 1, typeSInt32, &nk, &nt, &nv,
                      sizeof(nv), &nsz);
    printf("CHECK ae_nth: e=%d key=%#x type=%#x size=%ld val=%d\n", (int)aer,
           (unsigned)nk, (unsigned)nt, (long)nsz, (int)nv);
    aer = AEGetNthPtr((AEDescList *)&dup, 2, typeSInt32, &nk, &nt, &nv,
                      sizeof(nv), &nsz);
    printf("CHECK ae_nth_oob: e=%d\n", (int)aer);
    AEDesc nthd;
    AEInitializeDesc(&nthd);
    aer = AEGetNthDesc((AEDescList *)&dup, 1, typeWildCard, &nk, &nthd);
    printf("CHECK ae_nthdesc: e=%d key=%#x type=%#x\n", (int)aer, (unsigned)nk,
           (unsigned)nthd.descriptorType);
    AEDisposeDesc(&nthd);
    AEDesc addr;
    OSType testType = 'test';
    AECreateDesc(typeType, &testType, sizeof(testType), &addr);
    aer = AEPutAttributeDesc(&ev, 0x78787878, &addr);
    printf("CHECK ae_putattr: e=%d\n", (int)aer);
    aer = AEGetAttributePtr(&ev, 0x78787878, typeType, &at, &outv, sizeof(outv), &asz);
    printf("CHECK ae_getattr: e=%d type=%#x size=%ld val=%#x\n", (int)aer,
           (unsigned)at, (long)asz, (unsigned)outv);
    AEDisposeDesc(&addr);
    AEDisposeDesc(&dup);
    AEDisposeDesc(&ev);

    unlink(file);
    rmdir(dir);
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-CORESERVICES-DONE\n");
    return 0;
}
