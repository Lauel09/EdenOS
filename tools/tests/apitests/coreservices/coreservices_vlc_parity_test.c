/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Differential parity probe for APP-VLC-CORESERVICES:
 *   Handle Manager:  PtrToHand, DisposeHandle, GetHandleSize, HLock, HUnlock
 *   File & Alias:    FSPathMakeRef, FSGetVolumeParms, FSNewAlias, FSCopyAliasInfo
 *   Diagnostics:     GetMacOSStatusCommentString
 *
 * Strictly macOS-clean (compiles against stock MacOSX.sdk CoreServices + CoreFoundation).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <fcntl.h>
#include <pthread.h>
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

static void check_str_eq(const char *name, const char *got, const char *want) {
    g_checks++;
    if (got != NULL && strcmp(got, want) == 0) {
        printf("CHECK %s: OK\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL(got='%s',want='%s')\n", name, got ? got : "(NULL)", want);
    }
}

static int hfsstr_equals_ascii(const HFSUniStr255 *u, const char *ascii) {
    size_t len = strlen(ascii);
    if ((size_t)u->length != len) {
        return 0;
    }
    for (size_t i = 0; i < len; i++) {
        if (u->unicode[i] != (UniChar)(unsigned char)ascii[i]) {
            return 0;
        }
    }
    return 1;
}

static int str_ends_with(const char *s, const char *suffix) {
    size_t slen = strlen(s);
    size_t flen = strlen(suffix);
    if (flen > slen) {
        return 0;
    }
    return strcmp(s + slen - flen, suffix) == 0;
}

struct handle_thread_arg {
    int id;
    int ok;
};

static void *handle_worker(void *arg) {
    struct handle_thread_arg *a = (struct handle_thread_arg *)arg;
    a->ok = 1;
    for (int i = 0; i < 64; i++) {
        char buf[64];
        int n = snprintf(buf, sizeof(buf), "t%d-iter%d-payload", a->id, i);
        Handle h = NULL;
        OSErr e = PtrToHand(buf, &h, (long)n);
        if (e != noErr || h == NULL || *h == NULL || GetHandleSize(h) != (Size)n) {
            a->ok = 0;
            if (h != NULL) {
                DisposeHandle(h);
            }
            return NULL;
        }
        HLock(h);
        if (memcmp(*h, buf, (size_t)n) != 0) {
            a->ok = 0;
        }
        HUnlock(h);
        DisposeHandle(h);
        if (!a->ok) {
            return NULL;
        }
    }
    return NULL;
}

int main(void) {
    /* 1. ABI struct layouts */
    check_eq_ll("abi_volparms_size", (long long)sizeof(GetVolParmsInfoBuffer), 44);
    check_eq_ll("abi_volparms_off_attrib", (long long)offsetof(GetVolParmsInfoBuffer, vMAttrib), 2);
    check_eq_ll("abi_volparms_off_localhand",
                (long long)offsetof(GetVolParmsInfoBuffer, vMLocalHand), 6);
    check_eq_ll("abi_volparms_off_extattrib",
                (long long)offsetof(GetVolParmsInfoBuffer, vMExtendedAttributes), 24);
    check_eq_ll("abi_volparms_off_devid", (long long)offsetof(GetVolParmsInfoBuffer, vMDeviceID),
                28);
    check_eq_ll("abi_volparms_off_maxname",
                (long long)offsetof(GetVolParmsInfoBuffer, vMMaxNameLength), 36);
    check_eq_ll("abi_aliasrecord_size", (long long)sizeof(AliasRecord), 6);
    check_eq_ll("abi_fsaliasinfo_size", (long long)sizeof(FSAliasInfo), 42);
    check_eq_ll("abi_fsaliasinfo_off_parent", (long long)offsetof(FSAliasInfo, parentDirID), 24);
    check_eq_ll("abi_fsaliasinfo_off_boot", (long long)offsetof(FSAliasInfo, volumeIsBootVolume),
                36);
    check_eq_ll("abi_fsaliasinfo_off_isdir", (long long)offsetof(FSAliasInfo, isDirectory), 40);

    /* 2. Handle Manager */
    const char *sample = "VLC-CoreServices-Handle-Payload";
    long slen = (long)strlen(sample);
    Handle h = NULL;
    check_eq_ll("handle_ptrtohand_err", (long long)PtrToHand(sample, &h, slen), 0);
    check_bool("handle_nonnull", h != NULL && *h != NULL);
    check_eq_ll("handle_size", (long long)GetHandleSize(h), slen);
    HLock(h);
    check_bool("handle_bytes_match",
               h != NULL && *h != NULL && memcmp(*h, sample, (size_t)slen) == 0);
    HUnlock(h);
    DisposeHandle(h);

    /* Zero-length & negative-length & NULL handle edge cases */
    Handle h0 = NULL;
    check_eq_ll("handle_zero_err", (long long)PtrToHand(sample, &h0, 0), 0);
    check_bool("handle_zero_nonnull", h0 != NULL);
    check_eq_ll("handle_zero_size", (long long)GetHandleSize(h0), 0);
    DisposeHandle(h0);

    Handle hneg = (Handle)(uintptr_t)0x1;
    check_eq_ll("handle_neg_err", (long long)PtrToHand(sample, &hneg, -5), -116);
    check_bool("handle_neg_null_out", hneg == NULL);
    check_eq_ll("handle_null_size", (long long)GetHandleSize(NULL), 0);
    HLock(NULL);
    HUnlock(NULL);
    DisposeHandle(NULL);

    /* Multi-threaded Handle Manager stress */
    pthread_t th[4];
    struct handle_thread_arg args[4];
    int threads_ok = 1;
    for (int i = 0; i < 4; i++) {
        args[i].id = i;
        args[i].ok = 0;
        if (pthread_create(&th[i], NULL, handle_worker, &args[i]) != 0) {
            threads_ok = 0;
        }
    }
    for (int i = 0; i < 4; i++) {
        pthread_join(th[i], NULL);
        if (!args[i].ok) {
            threads_ok = 0;
        }
    }
    check_bool("handle_threads_ok", threads_ok);

    /* 3. FSPathMakeRef + FSGetVolumeParms */
    char dirPath[128];
    char filePath[160];
    snprintf(dirPath, sizeof(dirPath), "/tmp/cs_vlc_parity_%d", (int)getpid());
    snprintf(filePath, sizeof(filePath), "%s/sample_media.mp4", dirPath);
    (void)mkdir(dirPath, 0755);
    int fd = open(filePath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        const char *dummy = "ftypisom";
        (void)write(fd, dummy, strlen(dummy));
        close(fd);
    }

    FSRef dirRef;
    FSRef fileRef;
    Boolean isDir = 0;
    check_eq_ll("fs_makeref_dir_err",
                (long long)FSPathMakeRef((const UInt8 *)dirPath, &dirRef, &isDir), 0);
    check_eq_ll("fs_makeref_dir_flag", (long long)isDir, 1);

    isDir = 1;
    check_eq_ll("fs_makeref_file_err",
                (long long)FSPathMakeRef((const UInt8 *)filePath, &fileRef, &isDir), 0);
    check_eq_ll("fs_makeref_file_flag", (long long)isDir, 0);

    FSRef badRef;
    check_eq_ll("fs_makeref_missing",
                (long long)FSPathMakeRef((const UInt8 *)"/nonexistent_vlc_path_999", &badRef, NULL),
                -43);

    FSCatalogInfo cat;
    memset(&cat, 0, sizeof(cat));
    check_eq_ll("fs_getcatinfo_err",
                (long long)FSGetCatalogInfo(&fileRef, kFSCatInfoVolume | kFSCatInfoNodeID, &cat,
                                            NULL, NULL, NULL),
                0);

    GetVolParmsInfoBuffer vp;
    memset(&vp, 0, sizeof(vp));
    check_eq_ll("fs_volparms_err", (long long)FSGetVolumeParms(cat.volume, &vp, sizeof(vp)), 0);
    check_bool("fs_volparms_version", vp.vMVersion >= 3);
    check_bool("fs_volparms_devid",
               vp.vMDeviceID != NULL && ((const char *)vp.vMDeviceID)[0] != '\0');
    check_bool("fs_volparms_maxname", vp.vMMaxNameLength > 0);
    check_eq_ll("fs_volparms_zero_buf", (long long)FSGetVolumeParms(cat.volume, &vp, 0), 0);

    GetVolParmsInfoBuffer vp_small;
    memset(&vp_small, 0, sizeof(vp_small));
    check_eq_ll("fs_volparms_partial_buf", (long long)FSGetVolumeParms(cat.volume, &vp_small, 18),
                0);
    check_bool("fs_volparms_partial_ver", vp_small.vMVersion >= 3);
    check_eq_ll("fs_volparms_bad_vol", (long long)FSGetVolumeParms(9999, &vp, sizeof(vp)), -35);

    /* 4. FSNewAlias + FSCopyAliasInfo (file and directory) */
    AliasHandle fileAlias = NULL;
    check_eq_ll("alias_new_file_err", (long long)FSNewAlias(NULL, &fileRef, &fileAlias), 0);
    check_bool("alias_new_file_handle",
               fileAlias != NULL && GetHandleSize((Handle)fileAlias) > (Size)sizeof(AliasRecord));

    HFSUniStr255 tname;
    HFSUniStr255 vname;
    CFStringRef pstr = NULL;
    FSAliasInfoBitmap which = 0;
    FSAliasInfo info;
    memset(&tname, 0, sizeof(tname));
    memset(&vname, 0, sizeof(vname));
    memset(&info, 0, sizeof(info));
    check_eq_ll("alias_info_file_err",
                (long long)FSCopyAliasInfo(fileAlias, &tname, &vname, &pstr, &which, &info), 0);
    check_bool("alias_info_file_tname", hfsstr_equals_ascii(&tname, "sample_media.mp4"));
    check_bool("alias_info_file_vname", vname.length > 0);
    char pbuf[256];
    memset(pbuf, 0, sizeof(pbuf));
    int pstr_ok = 0;
    if (pstr != NULL) {
        if (CFStringGetCString(pstr, pbuf, (CFIndex)sizeof(pbuf), kCFStringEncodingUTF8)) {
            pstr_ok = str_ends_with(pbuf, "/sample_media.mp4");
        }
        CFRelease(pstr);
    }
    check_bool("alias_info_file_path", pstr_ok);
    check_bool("alias_info_file_which_isdir", (which & kFSAliasInfoIsDirectory) != 0);
    check_eq_ll("alias_info_file_isdir", (long long)info.isDirectory, 0);
    check_bool("alias_info_file_which_volflags", (which & kFSAliasInfoVolumeFlags) != 0);
    check_eq_ll("alias_info_file_boot", (long long)info.volumeIsBootVolume, 1);
    DisposeHandle((Handle)fileAlias);

    AliasHandle dirAlias = NULL;
    check_eq_ll("alias_new_dir_err", (long long)FSNewAlias(&fileRef, &dirRef, &dirAlias), 0);
    memset(&info, 0, sizeof(info));
    which = 0;
    check_eq_ll("alias_info_dir_err",
                (long long)FSCopyAliasInfo(dirAlias, NULL, NULL, NULL, &which, &info), 0);
    check_eq_ll("alias_info_dir_isdir", (long long)info.isDirectory, 1);
    DisposeHandle((Handle)dirAlias);

    check_eq_ll("alias_info_null_err",
                (long long)FSCopyAliasInfo(NULL, NULL, NULL, NULL, NULL, NULL), -50);

    /* 5. GetMacOSStatusCommentString */
    check_str_eq("status_noErr", GetMacOSStatusCommentString(0), "Call succeeded with no error");
    check_str_eq("status_paramErr", GetMacOSStatusCommentString(-50),
                 "error in user parameter list");
    check_str_eq("status_fnfErr", GetMacOSStatusCommentString(-43), "File not found");
    check_str_eq("status_memFullErr", GetMacOSStatusCommentString(-108),
                 "Not enough room in heap zone /");
    check_str_eq("status_nilHandleErr", GetMacOSStatusCommentString(-109),
                 "Master Pointer was NIL in HandleZone or other");
    check_str_eq("status_nsvErr", GetMacOSStatusCommentString(-35), "no such volume");
    check_str_eq("status_unknown", GetMacOSStatusCommentString(-999999), "");

    (void)unlink(filePath);
    (void)rmdir(dirPath);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-CORESERVICES-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
