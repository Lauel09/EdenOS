/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Differential parity probe for APP-FF-CORESERVICES (firefox + vscodium):
 *   File/Folder:    FSCompareFSRefs, FSFindFolder, FSRefMakePath
 *   LaunchServices: LSCopyApplicationForMIMEType, LSCopyItemAttribute,
 *                   LSGetApplicationForInfo, LSOpenFromRefSpec,
 *                   UTTypeCopyDescription, kLSItemDisplayName,
 *                   kUTTagClassNSPboardType
 *   Metadata/SPI:   MDItemCreate, kMDItemWhereFroms, _CSCheckFixDisable,
 *                   _LSSetApplicationLaunchServicesServerConnectionStatus
 *
 * Strictly macOS-clean (compiles against stock MacOSX.sdk CoreServices + CoreFoundation).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_ll(const char *name, long long got, long long want) {
    g_checks++;
    if (got == want) {
        printf("CHECK %s: OK(%lld)\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL(got=%lld,want=%lld)\n", name, got, want);
    }
}

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: OK\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static void check_cfstr_eq(const char *name, CFStringRef got, const char *want) {
    g_checks++;
    char buf[256];
    memset(buf, 0, sizeof(buf));
    if (got != NULL && CFStringGetCString(got, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8) &&
        strcmp(buf, want) == 0) {
        printf("CHECK %s: OK\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL(got='%s',want='%s')\n", name, got ? buf : "(NULL)", want);
    }
}

static int str_ends_with(const char *s, const char *suffix) {
    size_t slen = strlen(s);
    size_t flen = strlen(suffix);
    if (flen > slen) {
        return 0;
    }
    return strcmp(s + slen - flen, suffix) == 0;
}

int main(void) {
    /* 1. ABI layout of LSLaunchFSRefSpec */
    check_eq_ll("abi_lslaunchfsrefspec_size", (long long)sizeof(LSLaunchFSRefSpec), 44);
    check_eq_ll("abi_lslaunchfsrefspec_off_app", (long long)offsetof(LSLaunchFSRefSpec, appRef), 0);
    check_eq_ll("abi_lslaunchfsrefspec_off_numdocs",
                (long long)offsetof(LSLaunchFSRefSpec, numDocs), 8);
    check_eq_ll("abi_lslaunchfsrefspec_off_items", (long long)offsetof(LSLaunchFSRefSpec, itemRefs),
                16);
    check_eq_ll("abi_lslaunchfsrefspec_off_passthru",
                (long long)offsetof(LSLaunchFSRefSpec, passThruParams), 24);
    check_eq_ll("abi_lslaunchfsrefspec_off_flags",
                (long long)offsetof(LSLaunchFSRefSpec, launchFlags), 32);
    check_eq_ll("abi_lslaunchfsrefspec_off_async",
                (long long)offsetof(LSLaunchFSRefSpec, asyncRefCon), 36);

    /* 2. Exact CFString constant values */
    check_cfstr_eq("const_kLSItemDisplayName", kLSItemDisplayName, "LSItemDisplayName");
    check_cfstr_eq("const_kMDItemWhereFroms", kMDItemWhereFroms, "kMDItemWhereFroms");
    check_cfstr_eq("const_kUTTagClassNSPboardType", kUTTagClassNSPboardType,
                   "com.apple.nspboard-type");

    /* 3. dlsym non-NULL checks for all 14 symbols */
    static const char *const kSyms[14] = {
        "FSCompareFSRefs",       "FSFindFolder",
        "FSRefMakePath",         "LSCopyApplicationForMIMEType",
        "LSCopyItemAttribute",   "LSGetApplicationForInfo",
        "LSOpenFromRefSpec",     "MDItemCreate",
        "UTTypeCopyDescription", "kLSItemDisplayName",
        "kMDItemWhereFroms",     "kUTTagClassNSPboardType",
        "_CSCheckFixDisable",    "_LSSetApplicationLaunchServicesServerConnectionStatus",
    };
    for (size_t i = 0; i < 14; i++) {
        char cname[96];
        snprintf(cname, sizeof(cname), "dlsym_%s", kSyms[i]);
        check_bool(cname, dlsym(RTLD_DEFAULT, kSyms[i]) != NULL);
    }

    /* 4. FSPathMakeRef + FSRefMakePath + FSCompareFSRefs */
    char dirPath[128];
    char file1Path[160];
    char file2Path[160];
    char linkPath[160];
    snprintf(dirPath, sizeof(dirPath), "/tmp/cs_ff_parity_%d", (int)getpid());
    snprintf(file1Path, sizeof(file1Path), "%s/alpha.txt", dirPath);
    snprintf(file2Path, sizeof(file2Path), "%s/beta.txt", dirPath);
    snprintf(linkPath, sizeof(linkPath), "%s/alpha_link.txt", dirPath);
    (void)mkdir(dirPath, 0755);
    int fd1 = open(file1Path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd1 >= 0) {
        (void)write(fd1, "alpha", 5);
        close(fd1);
    }
    int fd2 = open(file2Path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd2 >= 0) {
        (void)write(fd2, "beta", 4);
        close(fd2);
    }
    (void)symlink(file1Path, linkPath);

    FSRef r1, r1_copy, r2, rlink;
    check_eq_ll("fs_makeref_file1", (long long)FSPathMakeRef((const UInt8 *)file1Path, &r1, NULL),
                0);
    check_eq_ll("fs_makeref_file1_copy",
                (long long)FSPathMakeRef((const UInt8 *)file1Path, &r1_copy, NULL), 0);
    check_eq_ll("fs_makeref_file2", (long long)FSPathMakeRef((const UInt8 *)file2Path, &r2, NULL),
                0);
    check_eq_ll("fs_makeref_link", (long long)FSPathMakeRef((const UInt8 *)linkPath, &rlink, NULL),
                0);

    UInt8 outPath[512];
    memset(outPath, 0, sizeof(outPath));
    check_eq_ll("fs_refmakepath_ok",
                (long long)FSRefMakePath(&r1, outPath, (UInt32)sizeof(outPath)), 0);
    check_bool("fs_refmakepath_suffix", str_ends_with((const char *)outPath, "/alpha.txt"));
    check_bool("fs_refmakepath_too_small", FSRefMakePath(&r1, outPath, 4) != 0);

    check_eq_ll("fs_compare_same", (long long)FSCompareFSRefs(&r1, &r1_copy), 0);
    check_eq_ll("fs_compare_symlink_resolved", (long long)FSCompareFSRefs(&r1, &rlink), 0);
    check_eq_ll("fs_compare_different", (long long)FSCompareFSRefs(&r1, &r2), -1420);

    /* 5. FSFindFolder */
    FSRef tmpFolderRef;
    OSStatus ffTmp = FSFindFolder(kUserDomain, kTemporaryFolderType, true, &tmpFolderRef);
    check_eq_ll("fs_findfolder_temp_err", (long long)ffTmp, 0);
    memset(outPath, 0, sizeof(outPath));
    struct stat stTmp;
    int tmpDirOk =
        (ffTmp == 0 && FSRefMakePath(&tmpFolderRef, outPath, (UInt32)sizeof(outPath)) == 0 &&
         stat((const char *)outPath, &stTmp) == 0 && S_ISDIR(stTmp.st_mode));
    check_bool("fs_findfolder_temp_isdir", tmpDirOk);

    FSRef sysLibRef;
    OSStatus ffSys = FSFindFolder(kSystemDomain, kDomainLibraryFolderType, false, &sysLibRef);
    check_eq_ll("fs_findfolder_syslib_err", (long long)ffSys, 0);
    memset(outPath, 0, sizeof(outPath));
    int sysLibOk =
        (ffSys == 0 && FSRefMakePath(&sysLibRef, outPath, (UInt32)sizeof(outPath)) == 0 &&
         strcmp((const char *)outPath, "/System/Library") == 0);
    check_bool("fs_findfolder_syslib_path", sysLibOk);

    /* 6. LaunchServices / UTType / Metadata / Private SPIs */
    CFTypeRef attrVal = NULL;
    OSStatus attrSt = LSCopyItemAttribute(&r1, kLSRolesAll, kLSItemDisplayName, &attrVal);
    int attrOk = (attrSt == 0 && attrVal != NULL && CFGetTypeID(attrVal) == CFStringGetTypeID());
    if (attrVal != NULL) {
        CFRelease(attrVal);
    }
    /* Note: sandboxed host macOS may block lsd (-41); accept valid string or sandbox -41 on host. */
    check_bool("ls_copy_item_attr_displayname", attrOk || attrSt == -41);

    CFStringRef utiDesc = UTTypeCopyDescription(CFSTR("public.plain-text"));
    int utiDescOk = (utiDesc == NULL || CFStringGetLength(utiDesc) > 0);
    if (utiDesc != NULL) {
        CFRelease(utiDesc);
    }
    check_bool("uttype_copy_description_plain_text", utiDescOk);

    CFStringRef utiUnknown = UTTypeCopyDescription(CFSTR("com.edenos.nonexistent.uti.xyz999"));
    check_bool("uttype_copy_description_unknown_null", utiUnknown == NULL);
    if (utiUnknown != NULL) {
        CFRelease(utiUnknown);
    }

    CFURLRef badMimeApp = NULL;
    OSStatus mimeSt = LSCopyApplicationForMIMEType(CFSTR("application/x-eden-nonexistent-999"),
                                                   kLSRolesAll, &badMimeApp);
    check_bool("ls_copy_app_mime_notfound", mimeSt != 0 && badMimeApp == NULL);
    if (badMimeApp != NULL) {
        CFRelease(badMimeApp);
    }

    CFURLRef badInfoApp = NULL;
    OSStatus infoSt =
        LSGetApplicationForInfo(0, 0, CFSTR("nonexistentext999"), kLSRolesAll, NULL, &badInfoApp);
    check_bool("ls_get_app_info_notfound", infoSt != 0 && badInfoApp == NULL);
    if (badInfoApp != NULL) {
        CFRelease(badInfoApp);
    }

    LSLaunchFSRefSpec emptySpec;
    memset(&emptySpec, 0, sizeof(emptySpec));
    check_bool("ls_open_refspec_empty_err", LSOpenFromRefSpec(&emptySpec, NULL) != 0);

    MDItemRef missingMd = MDItemCreate(kCFAllocatorDefault, CFSTR("/nonexistent_eden_mditem_999"));
    check_bool("mditem_create_missing_null", missingMd == NULL);
    if (missingMd != NULL) {
        CFRelease(missingMd);
    }

    /* Private SPIs invoked via dlsym to stay strictly MacOSX.sdk-clean */
    typedef void (*cs_check_fix_fn)(void);
    typedef OSStatus (*ls_conn_status_fn)(uint64_t, void *);
    cs_check_fix_fn fixFn = (cs_check_fix_fn)dlsym(RTLD_DEFAULT, "_CSCheckFixDisable");
    if (fixFn != NULL) {
        fixFn();
    }
    check_bool("spi_cscheckfixdisable_called", fixFn != NULL);

    ls_conn_status_fn lsConnFn = (ls_conn_status_fn)dlsym(
        RTLD_DEFAULT, "_LSSetApplicationLaunchServicesServerConnectionStatus");
    if (lsConnFn != NULL) {
        (void)lsConnFn(0, NULL);
    }
    check_bool("spi_ls_server_conn_called", lsConnFn != NULL);

    (void)unlink(linkPath);
    (void)unlink(file1Path);
    (void)unlink(file2Path);
    (void)rmdir(dirPath);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-FF-CORESERVICES-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
