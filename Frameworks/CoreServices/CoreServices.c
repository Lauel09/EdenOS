/* SPDX-License-Identifier: MPL-2.0 */
#include "CoreServices.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <dirent.h>
#include <spawn.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/xattr.h>
#include <unistd.h>

_Static_assert(sizeof(FSRef) == 80, "FSRef must be 80 bytes");
_Static_assert(sizeof(FSCatalogInfo) == 148, "FSCatalogInfo must be 148 bytes");
_Static_assert(offsetof(FSCatalogInfo, createDate) == 16, "createDate offset mismatch");
_Static_assert(offsetof(FSCatalogInfo, dataLogicalSize) == 108, "dataLogicalSize offset mismatch");
_Static_assert(sizeof(HFSUniStr255) == 512, "HFSUniStr255 must be 512 bytes");
_Static_assert(sizeof(GetVolParmsInfoBuffer) == 44, "GetVolParmsInfoBuffer must be 44 bytes");
_Static_assert(offsetof(GetVolParmsInfoBuffer, vMAttrib) == 2, "vMAttrib offset mismatch");
_Static_assert(offsetof(GetVolParmsInfoBuffer, vMLocalHand) == 6, "vMLocalHand offset mismatch");
_Static_assert(offsetof(GetVolParmsInfoBuffer, vMExtendedAttributes) == 24, "vMExtendedAttributes offset mismatch");
_Static_assert(offsetof(GetVolParmsInfoBuffer, vMDeviceID) == 28, "vMDeviceID offset mismatch");
_Static_assert(offsetof(GetVolParmsInfoBuffer, vMMaxNameLength) == 36, "vMMaxNameLength offset mismatch");
_Static_assert(sizeof(AliasRecord) == 6, "AliasRecord must be 6 bytes");
_Static_assert(sizeof(FSAliasInfo) == 42, "FSAliasInfo must be 42 bytes");
_Static_assert(offsetof(FSAliasInfo, parentDirID) == 24, "parentDirID offset mismatch");
_Static_assert(offsetof(FSAliasInfo, volumeIsBootVolume) == 36, "volumeIsBootVolume offset mismatch");
_Static_assert(offsetof(FSAliasInfo, isDirectory) == 40, "isDirectory offset mismatch");

double CoreServicesVersionNumber = 1226.0;
char CoreServicesVersionString[] = "@(#)PROGRAM:CoreServices  PROJECT:CoreServices-1226\n";

/* LaunchServices UTType constants */
const CFStringRef kUTTypeApplication = CFSTR("com.apple.application");
const CFStringRef kUTTypeBundle      = CFSTR("com.apple.bundle");
const CFStringRef kUTTypeText        = CFSTR("public.text");

/* =========================================================================
 * CarbonCore Gestalt
 * ========================================================================= */
static pthread_once_t s_gestalt_once = PTHREAD_ONCE_INIT;
static SInt32 s_sys_major = 15;
static SInt32 s_sys_minor = 0;
static SInt32 s_sys_bugfix = 0;

static void gestalt_init_version(void)
{
    FILE *f = fopen("/System/Library/CoreServices/SystemVersion.plist", "rb");
    if (f == NULL) {
        return;
    }
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';

    const char *key = strstr(buf, "<key>ProductVersion</key>");
    if (key == NULL) {
        return;
    }
    const char *sopen = strstr(key, "<string>");
    if (sopen == NULL) {
        return;
    }
    sopen += 8;
    int maj = 0;
    int min = 0;
    int fix = 0;
    int parsed = sscanf(sopen, "%d.%d.%d", &maj, &min, &fix);
    if (parsed >= 1 && maj > 0) {
        s_sys_major = (SInt32)maj;
        s_sys_minor = (parsed >= 2 && min >= 0) ? (SInt32)min : 0;
        s_sys_bugfix = (parsed >= 3 && fix >= 0) ? (SInt32)fix : 0;
    }
}

OSErr Gestalt(OSType selector, SInt32 *response)
{
    pthread_once(&s_gestalt_once, gestalt_init_version);
    SInt32 val = 0;
    switch (selector) {
    case gestaltSystemVersion: {
        SInt32 maj = s_sys_major;
        SInt32 min = s_sys_minor;
        SInt32 fix = s_sys_bugfix;
        if (maj > 99) {
            maj = 99;
        }
        if (min > 9) {
            min = 9;
        }
        if (fix > 9) {
            fix = 9;
        }
        val = ((maj / 10) << 12) | ((maj % 10) << 8) | (min << 4) | fix;
        break;
    }
    case gestaltSystemVersionMajor:
        val = s_sys_major;
        break;
    case gestaltSystemVersionMinor:
        val = s_sys_minor;
        break;
    case gestaltSystemVersionBugFix:
        val = s_sys_bugfix;
        break;
    case gestaltSysArchitecture:
#if defined(__aarch64__) || defined(__arm64__)
        val = 20; /* Apple Silicon (matches host macOS arm64 Gestalt('sysa')) */
#elif defined(__x86_64__) || defined(__i386__)
        val = gestaltIntel;
#else
        val = gestaltPowerPC;
#endif
        break;
    default:
        return (OSErr)gestaltUndefSelectorErr;
    }
    if (response != NULL) {
        *response = val;
    }
    return 0;
}

/* =========================================================================
 * CarbonCore UnicodeUtilities: UCKeyTranslate ('uchr' table parser)
 * ========================================================================= */
#define EDEN_UC_OUTPUT_BUF_TOO_SMALL   (-25340)
#define EDEN_UC_LAYOUT_HEADER_FORMAT   0x1002U
#define EDEN_UC_MOD_TO_TBL_FORMAT      0x3001U
#define EDEN_UC_K2C_INDEX_FORMAT       0x4001U
#define EDEN_UC_STATE_REC_INDEX_FORMAT 0x5001U
#define EDEN_UC_STATE_TERM_FORMAT      0x6001U
#define EDEN_UC_SEQ_DATA_INDEX_FORMAT  0x7001U
#define EDEN_UC_OUT_STATE_MASK         0x4000U
#define EDEN_UC_OUT_SEQ_MASK           0x8000U
#define EDEN_UC_OUT_TEST_MASK          0xC000U
#define EDEN_UC_OUT_INDEX_MASK         0x3FFFU
#define EDEN_UC_STATE_ENTRY_TERMINAL   0x0001U
#define EDEN_UC_STATE_ENTRY_RANGE      0x0002U
#define EDEN_UC_ACTION_UP              1U
#define EDEN_UC_ACTION_DISPLAY         3U
#define EDEN_UC_OPT_NO_DEAD_KEYS       1U

#pragma pack(push, 2)
typedef struct {
    uint32_t keyboardTypeFirst;
    uint32_t keyboardTypeLast;
    uint32_t keyModifiersToTableNumOffset;
    uint32_t keyToCharTableIndexOffset;
    uint32_t keyStateRecordsIndexOffset;
    uint32_t keyStateTerminatorsOffset;
    uint32_t keySequenceDataIndexOffset;
} eden_uc_kbd_type_hdr_t;

typedef struct {
    uint16_t keyLayoutHeaderFormat;
    uint16_t keyLayoutDataVersion;
    uint32_t keyLayoutFeatureInfoOffset;
    uint32_t keyboardTypeCount;
    eden_uc_kbd_type_hdr_t keyboardTypeList[1];
} eden_uc_kbd_layout_t;

typedef struct {
    uint16_t keyModifiersToTableNumFormat;
    uint16_t defaultTableNum;
    uint32_t modifiersCount;
    uint8_t tableNum[1];
} eden_uc_mod_to_tbl_t;

typedef struct {
    uint16_t keyToCharTableIndexFormat;
    uint16_t keyToCharTableSize;
    uint32_t keyToCharTableCount;
    uint32_t keyToCharTableOffsets[1];
} eden_uc_k2c_index_t;

typedef struct {
    uint16_t keyStateRecordsIndexFormat;
    uint16_t keyStateRecordCount;
    uint32_t keyStateRecordOffsets[1];
} eden_uc_state_rec_index_t;

typedef struct {
    uint16_t stateZeroCharData;
    uint16_t stateZeroNextState;
    uint16_t stateEntryCount;
    uint16_t stateEntryFormat;
} eden_uc_state_rec_hdr_t;

typedef struct {
    uint16_t curState;
    uint16_t charData;
} eden_uc_state_entry_term_t;

typedef struct {
    uint16_t curStateStart;
    uint8_t curStateRange;
    uint8_t deltaMultiplier;
    uint16_t charData;
    uint16_t nextState;
} eden_uc_state_entry_range_t;

typedef struct {
    uint16_t keyStateTerminatorsFormat;
    uint16_t keyStateTerminatorCount;
    uint16_t keyStateTerminators[1];
} eden_uc_state_terms_t;

typedef struct {
    uint16_t keySequenceDataIndexFormat;
    uint16_t charSequenceCount;
    uint16_t charSequenceOffsets[1];
} eden_uc_seq_data_index_t;
#pragma pack(pop)

_Static_assert(sizeof(eden_uc_kbd_type_hdr_t) == 28, "UCKeyboardTypeHeader must be 28 bytes");
_Static_assert(sizeof(eden_uc_kbd_layout_t) == 40, "UCKeyboardLayout header must be 40 bytes");

static void uc_emit_char_seq(const uint8_t *base, uint32_t seq_off, uint16_t seq, uint16_t *out,
                             size_t *out_len, size_t out_cap)
{
    if ((seq & EDEN_UC_OUT_TEST_MASK) == EDEN_UC_OUT_SEQ_MASK && seq_off != 0U) {
        const eden_uc_seq_data_index_t *sidx =
            (const eden_uc_seq_data_index_t *)(base + seq_off);
        uint16_t idx = (uint16_t)(seq & EDEN_UC_OUT_INDEX_MASK);
        if (sidx->keySequenceDataIndexFormat == EDEN_UC_SEQ_DATA_INDEX_FORMAT &&
            idx < sidx->charSequenceCount) {
            uint16_t start_b = sidx->charSequenceOffsets[idx];
            uint16_t end_b = sidx->charSequenceOffsets[idx + 1U];
            if (end_b > start_b) {
                const uint8_t *seq_base = (const uint8_t *)sidx + start_b;
                size_t count = (size_t)(end_b - start_b) / sizeof(uint16_t);
                for (size_t i = 0; i < count && *out_len < out_cap; i++) {
                    uint16_t ch = 0;
                    memcpy(&ch, seq_base + i * sizeof(uint16_t), sizeof(ch));
                    out[(*out_len)++] = ch;
                }
                return;
            }
        }
    }
    if (seq < 0xFFFEU && *out_len < out_cap) {
        out[(*out_len)++] = seq;
    }
}

static uint16_t uc_get_state_terminator(const uint8_t *base, uint32_t term_off, uint16_t state)
{
    if (term_off == 0U || state == 0U) {
        return 0xFFFEU;
    }
    const eden_uc_state_terms_t *terms = (const eden_uc_state_terms_t *)(base + term_off);
    if (terms->keyStateTerminatorsFormat != EDEN_UC_STATE_TERM_FORMAT ||
        state > terms->keyStateTerminatorCount) {
        return 0xFFFEU;
    }
    return terms->keyStateTerminators[state - 1U];
}

int32_t UCKeyTranslate(const void *keyLayoutPtr,
                       uint16_t virtualKeyCode,
                       uint16_t keyAction,
                       uint32_t modifierKeyState,
                       uint32_t keyboardType,
                       uint32_t keyTranslateOptions,
                       uint32_t *deadKeyState,
                       unsigned long maxStringLength,
                       unsigned long *actualStringLength,
                       uint16_t *unicodeString)
{
    if (keyLayoutPtr == NULL || actualStringLength == NULL || deadKeyState == NULL ||
        unicodeString == NULL || keyAction > EDEN_UC_ACTION_DISPLAY) {
        return paramErr;
    }

    const uint8_t *base = (const uint8_t *)keyLayoutPtr;
    const eden_uc_kbd_layout_t *layout = (const eden_uc_kbd_layout_t *)keyLayoutPtr;
    if (layout->keyLayoutHeaderFormat != EDEN_UC_LAYOUT_HEADER_FORMAT ||
        layout->keyboardTypeCount == 0U) {
        return paramErr;
    }

    *actualStringLength = 0;

    const eden_uc_kbd_type_hdr_t *th = &layout->keyboardTypeList[0];
    for (uint32_t i = 0; i < layout->keyboardTypeCount; i++) {
        const eden_uc_kbd_type_hdr_t *cand = &layout->keyboardTypeList[i];
        if (keyboardType >= cand->keyboardTypeFirst && keyboardType <= cand->keyboardTypeLast) {
            th = cand;
            break;
        }
    }
    if (th->keyModifiersToTableNumOffset == 0U || th->keyToCharTableIndexOffset == 0U) {
        return paramErr;
    }

    const eden_uc_mod_to_tbl_t *mod_tbl =
        (const eden_uc_mod_to_tbl_t *)(base + th->keyModifiersToTableNumOffset);
    const eden_uc_k2c_index_t *k2c =
        (const eden_uc_k2c_index_t *)(base + th->keyToCharTableIndexOffset);
    if (mod_tbl->keyModifiersToTableNumFormat != EDEN_UC_MOD_TO_TBL_FORMAT ||
        k2c->keyToCharTableIndexFormat != EDEN_UC_K2C_INDEX_FORMAT ||
        k2c->keyToCharTableCount == 0U) {
        return paramErr;
    }

    if (virtualKeyCode >= k2c->keyToCharTableSize) {
        return 0;
    }

    uint32_t mod_idx = modifierKeyState & 0xFFU;
    uint32_t table_num = (mod_idx < mod_tbl->modifiersCount) ? (uint32_t)mod_tbl->tableNum[mod_idx]
                                                             : (uint32_t)mod_tbl->defaultTableNum;
    if (table_num >= k2c->keyToCharTableCount) {
        table_num = 0U;
    }

    const uint8_t *char_table = base + k2c->keyToCharTableOffsets[table_num];
    uint16_t key_out = 0;
    memcpy(&key_out, char_table + (size_t)virtualKeyCode * sizeof(uint16_t), sizeof(key_out));

    uint16_t cur_state = (uint16_t)(*deadKeyState & 0xFFFFU);
    uint16_t next_state = 0U;
    int composed_match = 0;
    uint16_t out_buf[256];
    size_t out_len = 0;

    if ((key_out & EDEN_UC_OUT_TEST_MASK) == EDEN_UC_OUT_STATE_MASK &&
        th->keyStateRecordsIndexOffset != 0U) {
        const eden_uc_state_rec_index_t *sr_idx =
            (const eden_uc_state_rec_index_t *)(base + th->keyStateRecordsIndexOffset);
        uint16_t rec_num = (uint16_t)(key_out & EDEN_UC_OUT_INDEX_MASK);
        if (sr_idx->keyStateRecordsIndexFormat != EDEN_UC_STATE_REC_INDEX_FORMAT ||
            rec_num >= sr_idx->keyStateRecordCount) {
            return paramErr;
        }
        const uint8_t *rec_ptr = base + sr_idx->keyStateRecordOffsets[rec_num];
        eden_uc_state_rec_hdr_t rec;
        memcpy(&rec, rec_ptr, sizeof(rec));
        const uint8_t *entries_ptr = rec_ptr + sizeof(rec);

        if (cur_state == 0U) {
            uc_emit_char_seq(base, th->keySequenceDataIndexOffset, rec.stateZeroCharData, out_buf,
                             &out_len, sizeof(out_buf) / sizeof(out_buf[0]));
            next_state = rec.stateZeroNextState;
        } else {
            int found = 0;
            uint16_t match_char = 0xFFFEU;
            uint16_t match_next = 0U;
            if (rec.stateEntryFormat == EDEN_UC_STATE_ENTRY_TERMINAL) {
                for (uint16_t e = 0; e < rec.stateEntryCount; e++) {
                    eden_uc_state_entry_term_t ent;
                    memcpy(&ent, entries_ptr + (size_t)e * sizeof(ent), sizeof(ent));
                    if (ent.curState == cur_state) {
                        found = 1;
                        match_char = ent.charData;
                        match_next = 0U;
                        break;
                    }
                }
            } else if (rec.stateEntryFormat == EDEN_UC_STATE_ENTRY_RANGE) {
                for (uint16_t e = 0; e < rec.stateEntryCount; e++) {
                    eden_uc_state_entry_range_t ent;
                    memcpy(&ent, entries_ptr + (size_t)e * sizeof(ent), sizeof(ent));
                    if (cur_state >= ent.curStateStart &&
                        cur_state <= (uint16_t)(ent.curStateStart + ent.curStateRange)) {
                        uint16_t delta =
                            (uint16_t)((cur_state - ent.curStateStart) * ent.deltaMultiplier);
                        found = 1;
                        match_char = (ent.charData < 0xFFFEU) ? (uint16_t)(ent.charData + delta)
                                                              : ent.charData;
                        match_next =
                            (ent.nextState != 0U) ? (uint16_t)(ent.nextState + delta) : 0U;
                        break;
                    }
                }
            }

            if (found) {
                uc_emit_char_seq(base, th->keySequenceDataIndexOffset, match_char, out_buf,
                                 &out_len, sizeof(out_buf) / sizeof(out_buf[0]));
                next_state = match_next;
                composed_match = 1;
            } else {
                uint16_t term =
                    uc_get_state_terminator(base, th->keyStateTerminatorsOffset, cur_state);
                uc_emit_char_seq(base, th->keySequenceDataIndexOffset, term, out_buf, &out_len,
                                 sizeof(out_buf) / sizeof(out_buf[0]));
                uc_emit_char_seq(base, th->keySequenceDataIndexOffset, rec.stateZeroCharData,
                                 out_buf, &out_len, sizeof(out_buf) / sizeof(out_buf[0]));
                next_state = rec.stateZeroNextState;
            }
        }
    } else {
        if (cur_state != 0U) {
            uint16_t term =
                uc_get_state_terminator(base, th->keyStateTerminatorsOffset, cur_state);
            uc_emit_char_seq(base, th->keySequenceDataIndexOffset, term, out_buf, &out_len,
                             sizeof(out_buf) / sizeof(out_buf[0]));
        }
        uc_emit_char_seq(base, th->keySequenceDataIndexOffset, key_out, out_buf, &out_len,
                         sizeof(out_buf) / sizeof(out_buf[0]));
        next_state = 0U;
    }

    int no_dead = (keyTranslateOptions & EDEN_UC_OPT_NO_DEAD_KEYS) != 0U;
    if (next_state != 0U) {
        if (no_dead) {
            if (out_len == 0) {
                uint16_t term =
                    uc_get_state_terminator(base, th->keyStateTerminatorsOffset, next_state);
                uc_emit_char_seq(base, th->keySequenceDataIndexOffset, term, out_buf, &out_len,
                                 sizeof(out_buf) / sizeof(out_buf[0]));
            }
            next_state = 0U;
        } else if (keyAction == EDEN_UC_ACTION_DISPLAY) {
            if (out_len == 0) {
                uint16_t term =
                    uc_get_state_terminator(base, th->keyStateTerminatorsOffset, next_state);
                uc_emit_char_seq(base, th->keySequenceDataIndexOffset, term, out_buf, &out_len,
                                 sizeof(out_buf) / sizeof(out_buf[0]));
            }
        } else if (keyAction == EDEN_UC_ACTION_UP && cur_state != 0U && out_len > 0) {
            next_state = 0U;
        }
    }

    if (next_state != 0U) {
        *deadKeyState = (uint32_t)next_state;
    } else if (composed_match && cur_state != 0U) {
        *deadKeyState = ((uint32_t)cur_state << 16);
    } else {
        *deadKeyState = 0U;
    }

    size_t to_copy = (out_len <= (size_t)maxStringLength) ? out_len : (size_t)maxStringLength;
    for (size_t i = 0; i < to_copy; i++) {
        unicodeString[i] = out_buf[i];
    }
    *actualStringLength = (unsigned long)to_copy;

    if (out_len > (size_t)maxStringLength) {
        return EDEN_UC_OUTPUT_BUF_TOO_SMALL;
    }
    return 0;
}

/* =========================================================================
 * UTCUtils: UCConvertSecondsToCFAbsoluteTime
 * Converts Mac HFS local seconds (epoch 1904-01-01 00:00:00 local) to
 * CFAbsoluteTime (seconds since 2001-01-01 00:00:00 UTC).
 * 1904-01-01 to 2001-01-01 = 35430 days = 3061152000.0 seconds.
 * ========================================================================= */
OSStatus UCConvertSecondsToCFAbsoluteTime(UInt32 seconds, CFAbsoluteTime *outAbsoluteTime)
{
    if (outAbsoluteTime == NULL) {
        return -50; /* paramErr */
    }
    static const double kMacEpochToCFAbsolute = 3061152000.0;
    double approx = (double)seconds - kMacEpochToCFAbsolute;
    double tzOff = 0.0;
    CFTimeZoneRef tz = CFTimeZoneCopyDefault();
    if (tz != NULL) {
        tzOff = CFTimeZoneGetSecondsFromGMT(tz, approx);
        CFRelease(tz);
    }
    *outAbsoluteTime = approx - tzOff;
    return 0; /* noErr */
}

/* =========================================================================
 * CarbonCore File Manager: FSRef bridge + FSPathMakeRefWithOptions +
 * FSGetCatalogInfo + FSCopyObjectSync
 * ========================================================================= */
#define EDEN_FSREF_F32_MAGIC "EDF32FS1"
#define EDEN_FSREF_FLAG_NOFOLLOW 0x01U
#define EDEN_FSREF_FLAGS_OFFSET 24

extern Boolean _CFURLGetFSRefFromPath(const char *path, uint64_t dev, uint64_t ino, FSRef *fsRef);

static int fsref_extract_path(const FSRef *ref, char *outBuf, size_t outLen, uint32_t *outFlags)
{
    if (ref == NULL || outBuf == NULL || outLen == 0) {
        return -50;
    }
    if (memcmp(ref->hidden, EDEN_FSREF_F32_MAGIC, 8) != 0) {
        return -43; /* fnfErr */
    }
    uint32_t flags = 0;
    memcpy(&flags, ref->hidden + EDEN_FSREF_FLAGS_OFFSET, sizeof(flags));
    CFURLRef url = CFURLCreateFromFSRef(kCFAllocatorDefault, ref);
    if (url == NULL) {
        return -43;
    }
    Boolean ok = CFURLGetFileSystemRepresentation(url, true, (UInt8 *)outBuf, (CFIndex)outLen);
    CFRelease(url);
    if (!ok) {
        outBuf[0] = '\0';
        return -43;
    }
    if (outFlags != NULL) {
        *outFlags = flags;
    }
    return 0;
}

static OSStatus errno_to_osstatus(int e)
{
    switch (e) {
    case 0:       return 0;
    case ENOENT:
    case ENOTDIR: return -43; /* fnfErr */
    case EACCES:
    case EPERM:   return -54; /* permErr */
    case EEXIST:  return -48; /* dupFNErr */
    case EINVAL:  return -50; /* paramErr */
    case ENOSPC:  return -34; /* dskFulErr */
    default:      return -36; /* ioErr */
    }
}

static UTCDateTime unix_time_to_utcdatetime(time_t sec)
{
    /* Mac HFS epoch is 1904-01-01; Unix epoch is 1970-01-01 (+2082844800s). */
    UTCDateTime dt;
    memset(&dt, 0, sizeof(dt));
    int64_t macSec = (int64_t)sec + 2082844800LL;
    if (macSec < 0) macSec = 0;
    dt.highSeconds = (UInt16)((uint64_t)macSec >> 32);
    dt.lowSeconds  = (UInt32)((uint64_t)macSec & 0xFFFFFFFFULL);
    dt.fraction    = 0;
    return dt;
}

OSStatus FSPathMakeRefWithOptions(const UInt8 *path, OptionBits options, FSRef *ref, Boolean *isDirectory)
{
    if (path == NULL || path[0] == '\0' || ref == NULL) {
        return -50; /* paramErr */
    }
    const char *cpath = (const char *)path;
    int noFollow = (options & kFSPathMakeRefDoNotFollowLeafSymlink) != 0;
    struct stat st;
    if ((noFollow ? lstat(cpath, &st) : stat(cpath, &st)) != 0) {
        return errno_to_osstatus(errno);
    }

    char canonical[PATH_MAX];
    if (!noFollow) {
        if (realpath(cpath, canonical) == NULL) {
            strlcpy(canonical, cpath, sizeof(canonical));
        }
    } else {
        /* Canonicalize parent directory while preserving leaf symlink name. */
        char tmpDir[PATH_MAX];
        char tmpBase[PATH_MAX];
        strlcpy(tmpDir, cpath, sizeof(tmpDir));
        strlcpy(tmpBase, cpath, sizeof(tmpBase));
        const char *dir = dirname(tmpDir);
        const char *base = basename(tmpBase);
        char realParent[PATH_MAX];
        if (dir != NULL && realpath(dir, realParent) != NULL && base != NULL && strcmp(base, "/") != 0) {
            if (strcmp(realParent, "/") == 0) {
                snprintf(canonical, sizeof(canonical), "/%s", base);
            } else {
                snprintf(canonical, sizeof(canonical), "%s/%s", realParent, base);
            }
        } else {
            strlcpy(canonical, cpath, sizeof(canonical));
        }
    }

    if (!_CFURLGetFSRefFromPath(canonical, (uint64_t)st.st_dev,
                                (uint64_t)st.st_ino, ref)) {
        return -36; /* ioErr */
    }
    uint32_t flags = noFollow ? EDEN_FSREF_FLAG_NOFOLLOW : 0;
    memcpy(ref->hidden + EDEN_FSREF_FLAGS_OFFSET, &flags, sizeof(flags));

    if (isDirectory != NULL) {
        *isDirectory = S_ISDIR(st.st_mode) ? 1 : 0;
    }
    return 0;
}

OSErr FSGetCatalogInfo(const FSRef *ref,
                       FSCatalogInfoBitmap whichInfo,
                       FSCatalogInfo *catalogInfo,
                       HFSUniStr255 *outName,
                       void *fsSpec,
                       FSRef *parentRef)
{
    (void)fsSpec;
    if (ref == NULL) {
        return -50;
    }
    char path[PATH_MAX];
    uint32_t flags = 0;
    int rc = fsref_extract_path(ref, path, sizeof(path), &flags);
    if (rc != 0) {
        return (OSErr)rc;
    }

    struct stat st;
    int noFollow = (flags & EDEN_FSREF_FLAG_NOFOLLOW) != 0;
    if ((noFollow ? lstat(path, &st) : stat(path, &st)) != 0) {
        return (OSErr)errno_to_osstatus(errno);
    }

    char parentBuf[PATH_MAX];
    strlcpy(parentBuf, path, sizeof(parentBuf));
    const char *parentPath = dirname(parentBuf);

    if (catalogInfo != NULL) {
        memset(catalogInfo, 0, sizeof(*catalogInfo));
        if (whichInfo & kFSCatInfoNodeFlags) {
            UInt16 nf = 0;
            if (S_ISDIR(st.st_mode)) nf |= kFSNodeIsDirectoryMask;
            if (st.st_flags & UF_IMMUTABLE) nf |= kFSNodeLockedMask;
            catalogInfo->nodeFlags = nf;
        }
        if (whichInfo & kFSCatInfoVolume) {
            catalogInfo->volume = (FSVolumeRefNum)-100;
        }
        if (whichInfo & kFSCatInfoNodeID) {
            catalogInfo->nodeID = (UInt32)st.st_ino;
        }
        if (whichInfo & kFSCatInfoParentDirID) {
            struct stat pst;
            if (parentPath != NULL && stat(parentPath, &pst) == 0) {
                catalogInfo->parentDirID = (UInt32)pst.st_ino;
            }
        }
        if (whichInfo & kFSCatInfoCreateDate) {
            catalogInfo->createDate = unix_time_to_utcdatetime(st.st_birthtimespec.tv_sec ? st.st_birthtimespec.tv_sec : st.st_mtime);
        }
        if (whichInfo & kFSCatInfoContentMod) {
            catalogInfo->contentModDate = unix_time_to_utcdatetime(st.st_mtime);
        }
        if (whichInfo & kFSCatInfoAttrMod) {
            catalogInfo->attributeModDate = unix_time_to_utcdatetime(st.st_ctime);
        }
        if (whichInfo & kFSCatInfoAccessDate) {
            catalogInfo->accessDate = unix_time_to_utcdatetime(st.st_atime);
        }
        if (whichInfo & kFSCatInfoPermissions) {
            FSPermissionInfo perm;
            memset(&perm, 0, sizeof(perm));
            perm.userID  = (UInt32)st.st_uid;
            perm.groupID = (UInt32)st.st_gid;
            perm.mode    = (UInt16)(st.st_mode & 0xFFFF);
            memcpy(catalogInfo->permissions, &perm, sizeof(catalogInfo->permissions));
        }
        if (whichInfo & kFSCatInfoDataSizes) {
            catalogInfo->dataLogicalSize  = S_ISDIR(st.st_mode) ? 0ULL : (UInt64)st.st_size;
            catalogInfo->dataPhysicalSize = (UInt64)st.st_blocks * 512ULL;
        }
        if (whichInfo & kFSCatInfoValence) {
            if (S_ISDIR(st.st_mode)) {
                UInt32 count = 0;
                DIR *d = opendir(path);
                if (d != NULL) {
                    struct dirent *de;
                    while ((de = readdir(d)) != NULL) {
                        if (strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..") != 0) {
                            count++;
                        }
                    }
                    closedir(d);
                }
                catalogInfo->valence = count;
            }
        }
    }

    if (outName != NULL) {
        memset(outName, 0, sizeof(*outName));
        char baseBuf[PATH_MAX];
        strlcpy(baseBuf, path, sizeof(baseBuf));
        const char *base = basename(baseBuf);
        if (base != NULL) {
            CFStringRef cfName = CFStringCreateWithCString(kCFAllocatorDefault, base, kCFStringEncodingUTF8);
            if (cfName != NULL) {
                CFIndex len = CFStringGetLength(cfName);
                if (len > 255) len = 255;
                outName->length = (UInt16)len;
                if (len > 0) {
                    CFStringGetCharacters(cfName, CFRangeMake(0, len), outName->unicode);
                }
                CFRelease(cfName);
            }
        }
    }

    if (parentRef != NULL) {
        if (parentPath != NULL) {
            OSStatus ps = FSPathMakeRefWithOptions((const UInt8 *)parentPath, 0, parentRef, NULL);
            if (ps != 0) {
                return (OSErr)ps;
            }
        }
    }

    return 0;
}

static OSStatus copy_entry_recursive(const char *src, const char *dst, OptionBits options)
{
    struct stat st;
    if (lstat(src, &st) != 0) {
        return errno_to_osstatus(errno);
    }

    struct stat dstSt;
    if (lstat(dst, &dstSt) == 0) {
        if ((options & kFSFileOperationOverwrite) == 0) {
            return -48; /* dupFNErr */
        }
        if (!S_ISDIR(dstSt.st_mode)) {
            unlink(dst);
        }
    }

    if (S_ISLNK(st.st_mode)) {
        char linkTarget[PATH_MAX];
        ssize_t n = readlink(src, linkTarget, sizeof(linkTarget) - 1);
        if (n < 0) return errno_to_osstatus(errno);
        linkTarget[n] = '\0';
        if (symlink(linkTarget, dst) != 0) {
            return errno_to_osstatus(errno);
        }
        return 0;
    }

    if (S_ISDIR(st.st_mode)) {
        if (mkdir(dst, st.st_mode & 07777) != 0 && errno != EEXIST) {
            return errno_to_osstatus(errno);
        }
        DIR *d = opendir(src);
        if (d == NULL) {
            return errno_to_osstatus(errno);
        }
        OSStatus status = 0;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
                continue;
            }
            char childSrc[PATH_MAX];
            char childDst[PATH_MAX];
            snprintf(childSrc, sizeof(childSrc), "%s/%s", src, de->d_name);
            snprintf(childDst, sizeof(childDst), "%s/%s", dst, de->d_name);
            status = copy_entry_recursive(childSrc, childDst, options);
            if (status != 0) {
                break;
            }
        }
        closedir(d);
        (void)chmod(dst, st.st_mode & 07777);
        return status;
    }

    if (S_ISREG(st.st_mode)) {
        int inFd = open(src, O_RDONLY);
        if (inFd < 0) return errno_to_osstatus(errno);
        int outFd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 07777);
        if (outFd < 0) {
            int e = errno;
            close(inFd);
            return errno_to_osstatus(e);
        }
        uint8_t buf[65536];
        OSStatus status = 0;
        for (;;) {
            ssize_t r = read(inFd, buf, sizeof(buf));
            if (r == 0) break;
            if (r < 0) {
                status = errno_to_osstatus(errno);
                break;
            }
            ssize_t off = 0;
            while (off < r) {
                ssize_t w = write(outFd, buf + off, (size_t)(r - off));
                if (w <= 0) {
                    status = errno_to_osstatus(errno);
                    break;
                }
                off += w;
            }
            if (status != 0) break;
        }
        (void)fchmod(outFd, st.st_mode & 07777);
        close(inFd);
        close(outFd);
        return status;
    }

    return -50;
}

OSStatus FSCopyObjectSync(const FSRef *source,
                          const FSRef *destDir,
                          CFStringRef destName,
                          FSRef *target,
                          OptionBits options)
{
    if (source == NULL || destDir == NULL) {
        return -50;
    }
    char srcPath[PATH_MAX];
    char dstDirPath[PATH_MAX];
    int rc = fsref_extract_path(source, srcPath, sizeof(srcPath), NULL);
    if (rc != 0) return rc;
    rc = fsref_extract_path(destDir, dstDirPath, sizeof(dstDirPath), NULL);
    if (rc != 0) return rc;

    struct stat dstDirSt;
    if (stat(dstDirPath, &dstDirSt) != 0 || !S_ISDIR(dstDirSt.st_mode)) {
        return -120; /* dirNFErr */
    }

    char nameBuf[NAME_MAX + 1];
    if (destName != NULL) {
        if (!CFStringGetCString(destName, nameBuf, sizeof(nameBuf), kCFStringEncodingUTF8) || nameBuf[0] == '\0') {
            return -50;
        }
    } else {
        char tmpSrc[PATH_MAX];
        strlcpy(tmpSrc, srcPath, sizeof(tmpSrc));
        const char *base = basename(tmpSrc);
        if (base == NULL || base[0] == '\0') return -50;
        strlcpy(nameBuf, base, sizeof(nameBuf));
    }

    char dstPath[PATH_MAX];
    if (strcmp(dstDirPath, "/") == 0) {
        snprintf(dstPath, sizeof(dstPath), "/%s", nameBuf);
    } else {
        snprintf(dstPath, sizeof(dstPath), "%s/%s", dstDirPath, nameBuf);
    }

    OSStatus st = copy_entry_recursive(srcPath, dstPath, options);
    if (st != 0) {
        return st;
    }
    if (target != NULL) {
        (void)FSPathMakeRefWithOptions((const UInt8 *)dstPath, kFSPathMakeRefDoNotFollowLeafSymlink, target, NULL);
    }
    return 0;
}

/* =========================================================================
 * CarbonCore BackupCore: CSBackupSetItemExcluded
 * ========================================================================= */
OSStatus CSBackupSetItemExcluded(CFURLRef item, Boolean exclude, Boolean excludeByPath)
{
    (void)excludeByPath;
    if (item == NULL) {
        return paramErr;
    }

    char path[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(item, true, (UInt8 *)path, (CFIndex)sizeof(path)) ||
        path[0] == '\0') {
        return paramErr;
    }

    struct stat st;
    if (lstat(path, &st) != 0) {
        return (OSStatus)(100000 + errno); /* kPOSIXErrorBase + errno */
    }

    static const char kBackupExcludeXattr[] = "com.apple.metadata:com_apple_backup_excludeItem";
    /* Standard 61-byte bplist00 encoding of "com.apple.backupd". */
    static const uint8_t kBackupExcludePlist[61] = {
        'b', 'p', 'l', 'i', 's', 't', '0', '0',
        0x5F, 0x10, 0x11,
        'c', 'o', 'm', '.', 'a', 'p', 'p', 'l', 'e', '.', 'b', 'a', 'c', 'k', 'u', 'p', 'd',
        0x08,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1C
    };

    if (exclude) {
        if (setxattr(path, kBackupExcludeXattr, kBackupExcludePlist, sizeof(kBackupExcludePlist),
                     0, XATTR_NOFOLLOW) != 0) {
            if (errno == ENOTSUP || errno == EOPNOTSUPP) {
                return 0;
            }
            return (OSStatus)(100000 + errno);
        }
        return 0;
    }

    if (removexattr(path, kBackupExcludeXattr, XATTR_NOFOLLOW) != 0) {
        if (errno == ENOATTR || errno == ENOENT || errno == ENOTSUP || errno == EOPNOTSUPP) {
            return 0;
        }
        return (OSStatus)(100000 + errno);
    }
    return 0;
}

/* =========================================================================
 * CarbonCore Memory Manager: Handle table (PtrToHand, DisposeHandle,
 * GetHandleSize, HLock, HUnlock)
 * ========================================================================= */
#define EDEN_HANDLE_MAGIC   0x4544484DU /* 'EDHM' */
#define EDEN_HANDLE_BUCKETS 256U

#define EDEN_NO_ERR         0
#define EDEN_NSV_ERR        (-35)
#define EDEN_MEM_FULL_ERR   (-108)
#define EDEN_NIL_HANDLE_ERR (-109)
#define EDEN_MEM_BC_ERR     (-116)

typedef struct eden_handle_entry {
    Ptr                       master_ptr; /* &master_ptr is the Handle returned to callers */
    Size                      size;
    int                       locked;
    uint32_t                  magic;
    struct eden_handle_entry *next;
} eden_handle_entry_t;

static pthread_mutex_t      s_handle_lock = PTHREAD_MUTEX_INITIALIZER;
static eden_handle_entry_t *s_handle_buckets[EDEN_HANDLE_BUCKETS];
static _Thread_local OSErr  s_mem_err = 0;

static size_t handle_bucket_idx(Handle h)
{
    uintptr_t v = (uintptr_t)h;
    return (size_t)((v >> 4) ^ (v >> 12)) & (EDEN_HANDLE_BUCKETS - 1U);
}

static eden_handle_entry_t *handle_find_locked(Handle h)
{
    if (h == NULL) {
        return NULL;
    }
    eden_handle_entry_t *cur = s_handle_buckets[handle_bucket_idx(h)];
    while (cur != NULL) {
        if (&cur->master_ptr == h && cur->magic == EDEN_HANDLE_MAGIC) {
            return cur;
        }
        cur = cur->next;
    }
    return NULL;
}

Handle NewHandle(Size byteCount)
{
    if (byteCount < 0) {
        s_mem_err = (OSErr)paramErr;
        return NULL;
    }
    Handle h = NULL;
    if (byteCount == 0) {
        (void)PtrToHand(NULL, &h, 0);
        return h;
    }
    void *zero = calloc(1, (size_t)byteCount);
    if (zero == NULL) {
        s_mem_err = (OSErr)EDEN_MEM_FULL_ERR;
        return NULL;
    }
    OSErr err = PtrToHand(zero, &h, (long)byteCount);
    free(zero);
    return (err == EDEN_NO_ERR) ? h : NULL;
}

OSErr PtrToHand(const void *srcPtr, Handle *dstHndl, long size)
{
    if (dstHndl == NULL) {
        s_mem_err = (OSErr)paramErr;
        return (OSErr)paramErr;
    }
    *dstHndl = NULL;
    if (size < 0) {
        s_mem_err = (OSErr)EDEN_MEM_BC_ERR;
        return (OSErr)EDEN_MEM_BC_ERR;
    }
    if (size > 0 && srcPtr == NULL) {
        s_mem_err = (OSErr)paramErr;
        return (OSErr)paramErr;
    }

    eden_handle_entry_t *entry = (eden_handle_entry_t *)calloc(1, sizeof(*entry));
    if (entry == NULL) {
        s_mem_err = (OSErr)EDEN_MEM_FULL_ERR;
        return (OSErr)EDEN_MEM_FULL_ERR;
    }
    size_t alloc_sz = (size > 0) ? (size_t)size : 1U;
    char  *buf      = (char *)malloc(alloc_sz);
    if (buf == NULL) {
        free(entry);
        s_mem_err = (OSErr)EDEN_MEM_FULL_ERR;
        return (OSErr)EDEN_MEM_FULL_ERR;
    }
    if (size > 0) {
        memcpy(buf, srcPtr, (size_t)size);
    } else {
        buf[0] = '\0';
    }

    entry->master_ptr = buf;
    entry->size       = (Size)size;
    entry->locked     = 0;
    entry->magic      = EDEN_HANDLE_MAGIC;

    Handle h = &entry->master_ptr;
    size_t b = handle_bucket_idx(h);
    pthread_mutex_lock(&s_handle_lock);
    entry->next         = s_handle_buckets[b];
    s_handle_buckets[b] = entry;
    pthread_mutex_unlock(&s_handle_lock);

    *dstHndl  = h;
    s_mem_err = EDEN_NO_ERR;
    return EDEN_NO_ERR;
}

void DisposeHandle(Handle h)
{
    if (h == NULL) {
        s_mem_err = EDEN_NO_ERR;
        return;
    }
    size_t b = handle_bucket_idx(h);
    pthread_mutex_lock(&s_handle_lock);
    eden_handle_entry_t **pp  = &s_handle_buckets[b];
    eden_handle_entry_t  *cur = *pp;
    while (cur != NULL) {
        if (&cur->master_ptr == h && cur->magic == EDEN_HANDLE_MAGIC) {
            *pp = cur->next;
            pthread_mutex_unlock(&s_handle_lock);
            cur->magic = 0;
            free(cur->master_ptr);
            cur->master_ptr = NULL;
            free(cur);
            s_mem_err = EDEN_NO_ERR;
            return;
        }
        pp  = &cur->next;
        cur = cur->next;
    }
    pthread_mutex_unlock(&s_handle_lock);
    s_mem_err = (OSErr)EDEN_NIL_HANDLE_ERR;
}

Size GetHandleSize(Handle h)
{
    if (h == NULL) {
        s_mem_err = (OSErr)EDEN_NIL_HANDLE_ERR;
        return 0;
    }
    pthread_mutex_lock(&s_handle_lock);
    eden_handle_entry_t *entry = handle_find_locked(h);
    Size                 sz    = 0;
    if (entry != NULL) {
        sz        = entry->size;
        s_mem_err = EDEN_NO_ERR;
    } else {
        s_mem_err = (OSErr)EDEN_NIL_HANDLE_ERR;
    }
    pthread_mutex_unlock(&s_handle_lock);
    return sz;
}

void HLock(Handle h)
{
    if (h == NULL) {
        s_mem_err = EDEN_NO_ERR;
        return;
    }
    pthread_mutex_lock(&s_handle_lock);
    eden_handle_entry_t *entry = handle_find_locked(h);
    if (entry != NULL) {
        entry->locked = 1;
        s_mem_err     = EDEN_NO_ERR;
    } else {
        s_mem_err = (OSErr)EDEN_NIL_HANDLE_ERR;
    }
    pthread_mutex_unlock(&s_handle_lock);
}

void HUnlock(Handle h)
{
    if (h == NULL) {
        s_mem_err = EDEN_NO_ERR;
        return;
    }
    pthread_mutex_lock(&s_handle_lock);
    eden_handle_entry_t *entry = handle_find_locked(h);
    if (entry != NULL) {
        entry->locked = 0;
        s_mem_err     = EDEN_NO_ERR;
    } else {
        s_mem_err = (OSErr)EDEN_NIL_HANDLE_ERR;
    }
    pthread_mutex_unlock(&s_handle_lock);
}

/* =========================================================================
 * CarbonCore File Manager & Alias Manager:
 * FSPathMakeRef, FSGetVolumeParms, FSNewAlias, FSCopyAliasInfo
 * ========================================================================= */
OSStatus FSPathMakeRef(const UInt8 *path, FSRef *ref, Boolean *isDirectory)
{
    return FSPathMakeRefWithOptions(path, kFSPathMakeRefDefaultOptions, ref, isDirectory);
}

static pthread_mutex_t s_voldev_lock = PTHREAD_MUTEX_INITIALIZER;
static char            s_root_voldev[128];

OSStatus FSGetVolumeParms(FSVolumeRefNum volume, GetVolParmsInfoBuffer *buffer, ByteCount bufferSize)
{
    if (buffer == NULL) {
        return paramErr;
    }
    if (volume != (FSVolumeRefNum)-100) {
        return EDEN_NSV_ERR;
    }
    if (bufferSize == 0) {
        return EDEN_NO_ERR;
    }

    struct statfs sfs;
    memset(&sfs, 0, sizeof(sfs));
    if (statfs("/", &sfs) != 0) {
        return errno_to_osstatus(errno);
    }

    const char *dev = sfs.f_mntfromname;
    if (strncmp(dev, "/dev/", 5) == 0) {
        dev += 5;
    }
    pthread_mutex_lock(&s_voldev_lock);
    strlcpy(s_root_voldev, (dev[0] != '\0') ? dev : "disk0", sizeof(s_root_voldev));
    pthread_mutex_unlock(&s_voldev_lock);

    GetVolParmsInfoBuffer full;
    memset(&full, 0, sizeof(full));
    full.vMVersion = 5;
    full.vMAttrib  = (1 << bHasFolderLock) | (1 << bSupportsAsyncRequests);
    full.vMExtendedAttributes = (1 << bSupportsHFSPlusAPIs) | (1 << bSupports2TBFiles) |
                                (1 << bSupportsLongNames) | (1 << bSupportsMultiScriptNames);
    if ((sfs.f_flags & MNT_REMOVABLE) != 0) {
        full.vMExtendedAttributes |= (1 << bIsEjectable);
    }
    full.vMDeviceID = (void *)s_root_voldev;
    long max_name   = pathconf("/", _PC_NAME_MAX);
    full.vMMaxNameLength = (max_name > 0) ? (UniCharCount)max_name : 255UL;

    size_t copy_len = (bufferSize < sizeof(full)) ? (size_t)bufferSize : sizeof(full);
    memcpy(buffer, &full, copy_len);
    return EDEN_NO_ERR;
}

#define EDEN_ALIAS_MAGIC 0x4544414CU /* 'EDAL' */

typedef struct {
    AliasRecord header;
    uint32_t    magic;
    uint32_t    path_len;
    uint32_t    vol_name_len;
    uint32_t    parent_dir_id;
    uint32_t    node_id;
    UTCDateTime vol_create_date;
    UTCDateTime target_create_date;
    uint16_t    filesystem_id;
    uint16_t    signature;
    uint8_t     is_directory;
    uint8_t     vol_is_boot;
    uint8_t     vol_is_automounted;
    uint8_t     vol_is_ejectable;
    uint8_t     vol_has_persistent_ids;
    uint8_t     reserved[3];
} eden_alias_payload_t;

static void fill_hfsunistr255_from_utf8(HFSUniStr255 *dst, const char *utf8)
{
    memset(dst, 0, sizeof(*dst));
    if (utf8 == NULL || utf8[0] == '\0') {
        return;
    }
    CFStringRef cf = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (cf == NULL) {
        return;
    }
    CFIndex len = CFStringGetLength(cf);
    if (len > 255) {
        len = 255;
    }
    dst->length = (UInt16)len;
    if (len > 0) {
        CFStringGetCharacters(cf, CFRangeMake(0, len), dst->unicode);
    }
    CFRelease(cf);
}

OSErr FSNewAlias(const FSRef *fromFile, const FSRef *target, AliasHandle *inAlias)
{
    (void)fromFile;
    if (target == NULL || inAlias == NULL) {
        return (OSErr)paramErr;
    }
    *inAlias = NULL;

    char     path[PATH_MAX];
    uint32_t flags = 0;
    int      rc    = fsref_extract_path(target, path, sizeof(path), &flags);
    if (rc != 0) {
        return (OSErr)rc;
    }

    struct stat st;
    int         noFollow = (flags & EDEN_FSREF_FLAG_NOFOLLOW) != 0;
    if ((noFollow ? lstat(path, &st) : stat(path, &st)) != 0) {
        return (OSErr)errno_to_osstatus(errno);
    }

    char parentBuf[PATH_MAX];
    strlcpy(parentBuf, path, sizeof(parentBuf));
    const char *parentPath = dirname(parentBuf);
    uint32_t    parentId   = 0;
    struct stat pst;
    if (parentPath != NULL && stat(parentPath, &pst) == 0) {
        parentId = (uint32_t)pst.st_ino;
    }

    struct statfs sfs;
    memset(&sfs, 0, sizeof(sfs));
    int has_sfs = (statfs(path, &sfs) == 0);

    const char *volName = "EdenOS";
    char        mntCopy[PATH_MAX];
    if (has_sfs && sfs.f_mntonname[0] != '\0' && strcmp(sfs.f_mntonname, "/") != 0) {
        strlcpy(mntCopy, sfs.f_mntonname, sizeof(mntCopy));
        const char *mbase = basename(mntCopy);
        if (mbase != NULL && mbase[0] != '\0' && strcmp(mbase, "/") != 0) {
            volName = mbase;
        }
    }

    size_t path_len     = strlen(path);
    size_t vol_name_len = strlen(volName);
    size_t total        = sizeof(eden_alias_payload_t) + path_len + 1U + vol_name_len + 1U;

    uint8_t *raw = (uint8_t *)calloc(1, total);
    if (raw == NULL) {
        return (OSErr)EDEN_MEM_FULL_ERR;
    }

    eden_alias_payload_t payload;
    memset(&payload, 0, sizeof(payload));
    payload.header.userType  = 0;
    payload.header.aliasSize = (unsigned short)((total <= 65535U) ? total : 65535U);
    payload.magic            = EDEN_ALIAS_MAGIC;
    payload.path_len         = (uint32_t)path_len;
    payload.vol_name_len     = (uint32_t)vol_name_len;
    payload.parent_dir_id    = parentId;
    payload.node_id          = (uint32_t)st.st_ino;
    payload.target_create_date = unix_time_to_utcdatetime(
        st.st_birthtimespec.tv_sec ? st.st_birthtimespec.tv_sec : st.st_mtime);
    struct stat rootSt;
    if (stat("/", &rootSt) == 0) {
        payload.vol_create_date = unix_time_to_utcdatetime(
            rootSt.st_birthtimespec.tv_sec ? rootSt.st_birthtimespec.tv_sec : rootSt.st_mtime);
    }
    payload.filesystem_id          = 0;
    payload.signature              = 0x482BU; /* 'H+' */
    payload.is_directory           = S_ISDIR(st.st_mode) ? 1U : 0U;
    payload.vol_is_boot            = (!has_sfs || strcmp(sfs.f_mntonname, "/") == 0) ? 1U : 0U;
    payload.vol_is_automounted     = (has_sfs && (sfs.f_flags & MNT_AUTOMOUNTED) != 0) ? 1U : 0U;
    payload.vol_is_ejectable       = (has_sfs && (sfs.f_flags & MNT_REMOVABLE) != 0) ? 1U : 0U;
    payload.vol_has_persistent_ids = 1U;

    memcpy(raw, &payload, sizeof(payload));
    memcpy(raw + sizeof(payload), path, path_len + 1U);
    memcpy(raw + sizeof(payload) + path_len + 1U, volName, vol_name_len + 1U);

    OSErr err = PtrToHand(raw, (Handle *)inAlias, (long)total);
    free(raw);
    return err;
}

OSErr FSCopyAliasInfo(AliasHandle        inAlias,
                      HFSUniStr255      *targetName,
                      HFSUniStr255      *volumeName,
                      CFStringRef       *pathString,
                      FSAliasInfoBitmap *whichInfo,
                      FSAliasInfo       *info)
{
    if (inAlias == NULL || *inAlias == NULL) {
        return (OSErr)paramErr;
    }
    Size sz = GetHandleSize((Handle)inAlias);
    if (sz < (Size)sizeof(eden_alias_payload_t)) {
        return (OSErr)paramErr;
    }

    const uint8_t       *raw = (const uint8_t *)(*inAlias);
    eden_alias_payload_t payload;
    memcpy(&payload, raw, sizeof(payload));
    if (payload.magic != EDEN_ALIAS_MAGIC) {
        return (OSErr)paramErr;
    }
    size_t needed = sizeof(payload) + (size_t)payload.path_len + 1U + (size_t)payload.vol_name_len + 1U;
    if (needed > (size_t)sz) {
        return (OSErr)paramErr;
    }

    const char *path    = (const char *)(raw + sizeof(payload));
    const char *volName = (const char *)(raw + sizeof(payload) + payload.path_len + 1U);
    if (path[payload.path_len] != '\0' || volName[payload.vol_name_len] != '\0') {
        return (OSErr)paramErr;
    }

    if (targetName != NULL) {
        if (strcmp(path, "/") == 0) {
            fill_hfsunistr255_from_utf8(targetName, volName);
        } else {
            char baseBuf[PATH_MAX];
            strlcpy(baseBuf, path, sizeof(baseBuf));
            const char *base = basename(baseBuf);
            fill_hfsunistr255_from_utf8(targetName, (base != NULL) ? base : path);
        }
    }
    if (volumeName != NULL) {
        fill_hfsunistr255_from_utf8(volumeName, volName);
    }
    if (pathString != NULL) {
        *pathString = CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
    }
    if (info != NULL) {
        memset(info, 0, sizeof(*info));
        info->volumeCreateDate           = payload.vol_create_date;
        info->targetCreateDate           = payload.target_create_date;
        info->parentDirID                = payload.parent_dir_id;
        info->nodeID                     = payload.node_id;
        info->filesystemID               = payload.filesystem_id;
        info->signature                  = payload.signature;
        info->volumeIsBootVolume         = payload.vol_is_boot ? 1 : 0;
        info->volumeIsAutomounted        = payload.vol_is_automounted ? 1 : 0;
        info->volumeIsEjectable          = payload.vol_is_ejectable ? 1 : 0;
        info->volumeHasPersistentFileIDs = payload.vol_has_persistent_ids ? 1 : 0;
        info->isDirectory                = payload.is_directory ? 1 : 0;
    }
    if (whichInfo != NULL) {
        *whichInfo = kFSAliasInfoVolumeCreateDate | kFSAliasInfoTargetCreateDate |
                     kFSAliasInfoIsDirectory | kFSAliasInfoIDs | kFSAliasInfoFSInfo |
                     kFSAliasInfoVolumeFlags;
    }
    return EDEN_NO_ERR;
}

static OSErr alias_extract_path_from_handle(AliasHandle inAlias, char *path,
                                            size_t pathCap, eden_alias_payload_t *outPayload)
{
    if (inAlias == NULL || *inAlias == NULL || path == NULL || pathCap == 0) {
        return (OSErr)paramErr;
    }
    Size sz = GetHandleSize((Handle)inAlias);
    if (sz < (Size)sizeof(eden_alias_payload_t)) {
        return (OSErr)paramErr;
    }
    const uint8_t *raw = (const uint8_t *)(*inAlias);
    eden_alias_payload_t payload;
    memcpy(&payload, raw, sizeof(payload));
    if (payload.magic != EDEN_ALIAS_MAGIC) {
        return (OSErr)paramErr;
    }
    size_t needed = sizeof(payload) + (size_t)payload.path_len + 1U +
                    (size_t)payload.vol_name_len + 1U;
    if (needed > (size_t)sz) {
        return (OSErr)paramErr;
    }
    const char *storedPath = (const char *)(raw + sizeof(payload));
    if (storedPath[payload.path_len] != '\0') {
        return (OSErr)paramErr;
    }
    if (strlcpy(path, storedPath, pathCap) >= pathCap) {
        return (OSErr)(-2110);
    }
    if (outPayload != NULL) {
        *outPayload = payload;
    }
    return EDEN_NO_ERR;
}

OSErr FSResolveAliasWithMountFlags(const FSRef *fromFile, AliasHandle inAlias,
                                   FSRef *target, Boolean *wasChanged,
                                   unsigned long mountFlags)
{
    (void)fromFile;
    (void)mountFlags;
    if (inAlias == NULL || *inAlias == NULL || target == NULL) {
        return (OSErr)paramErr;
    }
    char path[PATH_MAX];
    OSErr err = alias_extract_path_from_handle(inAlias, path, sizeof(path), NULL);
    if (err != EDEN_NO_ERR) {
        return err;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return (OSErr)errno_to_osstatus(errno);
    }
    OSStatus rc = FSPathMakeRef((const UInt8 *)path, target, NULL);
    if (rc != EDEN_NO_ERR) {
        return (OSErr)rc;
    }
    if (wasChanged != NULL) {
        /* A resolved alias is rewritten with refreshed target identity. */
        *wasChanged = true;
    }
    return EDEN_NO_ERR;
}

static Boolean alias_file_load_handle(const char *path, Handle *outHandle)
{
    *outHandle = NULL;
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size < (off_t)sizeof(eden_alias_payload_t)) {
        return false;
    }
    size_t cap = (size_t)st.st_size;
    if (cap > 65535U) {
        cap = 65535U;
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return false;
    }
    uint8_t *data = (uint8_t *)malloc(cap);
    if (data == NULL) {
        close(fd);
        return false;
    }
    ssize_t n = read(fd, data, cap);
    close(fd);
    if (n <= 0 || (size_t)n < sizeof(eden_alias_payload_t)) {
        free(data);
        return false;
    }
    eden_alias_payload_t payload;
    memcpy(&payload, data, sizeof(payload));
    if (payload.magic != EDEN_ALIAS_MAGIC ||
        (size_t)sizeof(payload) + (size_t)payload.path_len + 1U +
            (size_t)payload.vol_name_len + 1U > (size_t)n) {
        free(data);
        return false;
    }
    OSErr err = PtrToHand(data, outHandle, (long)n);
    free(data);
    return (err == EDEN_NO_ERR && *outHandle != NULL);
}

OSErr FSResolveAliasFileWithMountFlags(FSRef *theRef, Boolean resolveAliasChains,
                                       Boolean *targetIsFolder, Boolean *wasAliased,
                                       unsigned long mountFlags)
{
    if (theRef == NULL) {
        return (OSErr)paramErr;
    }
    if (wasAliased != NULL) {
        *wasAliased = false;
    }
    char path[PATH_MAX];
    uint32_t flags = 0;
    int rc = fsref_extract_path(theRef, path, sizeof(path), &flags);
    if (rc != 0) {
        return (OSErr)rc;
    }
    struct stat lst;
    if ((flags & EDEN_FSREF_FLAG_NOFOLLOW) ? lstat(path, &lst) : stat(path, &lst)) {
        return (OSErr)errno_to_osstatus(errno);
    }

    Handle aliasHandle = NULL;
    Boolean aliased = alias_file_load_handle(path, &aliasHandle);
    if (!aliased) {
        struct stat st;
        if (stat(path, &st) != 0) {
            st = lst;
        }
        if (targetIsFolder != NULL) {
            *targetIsFolder = S_ISDIR(st.st_mode) ? true : false;
        }
        return EDEN_NO_ERR;
    }

    FSRef cur = *theRef;
    OSErr err = EDEN_NO_ERR;
    int chain = 0;
    for (;;) {
        FSRef next;
        Boolean changed = false;
        err = FSResolveAliasWithMountFlags(NULL, (AliasHandle)aliasHandle,
                                           &next, &changed, mountFlags);
        if (err != EDEN_NO_ERR) {
            break;
        }
        cur = next;
        if (!resolveAliasChains || ++chain >= 16) {
            break;
        }
        if (aliasHandle != NULL) {
            DisposeHandle(aliasHandle);
            aliasHandle = NULL;
        }
        char nextPath[PATH_MAX];
        uint32_t f = 0;
        if (fsref_extract_path(&cur, nextPath, sizeof(nextPath), &f) != 0) {
            break;
        }
        if (!alias_file_load_handle(nextPath, &aliasHandle)) {
            break;
        }
    }
    if (aliasHandle != NULL) {
        DisposeHandle(aliasHandle);
    }
    if (err != EDEN_NO_ERR) {
        return err;
    }
    *theRef = cur;
    if (wasAliased != NULL) {
        *wasAliased = true;
    }
    if (targetIsFolder != NULL) {
        char outPath[PATH_MAX];
        uint32_t f = 0;
        struct stat st;
        if (fsref_extract_path(&cur, outPath, sizeof(outPath), &f) == 0 &&
            stat(outPath, &st) == 0) {
            *targetIsFolder = S_ISDIR(st.st_mode) ? true : false;
        } else {
            *targetIsFolder = false;
        }
    }
    return EDEN_NO_ERR;
}

static int fsvol_take_bytes(const uint8_t *buf, size_t total, size_t *off,
                            void *dst, size_t n)
{
    if (off == NULL || buf == NULL || *off > total || n > total - *off) {
        return 0;
    }
    if (dst != NULL && n > 0) {
        memcpy(dst, buf + *off, n);
    }
    *off += n;
    return 1;
}

typedef struct eden_fsvol_attr {
    int have;
    struct timespec crtime;
    struct timespec modtime;
    uint32_t signature;
    uint64_t size;
    uint64_t spacefree;
    uint64_t spaceavail;
    uint64_t minallocation;
    uint64_t allocationclump;
    uint32_t ioblocksize;
    uint32_t filecount;
    uint32_t dircount;
    uint32_t mountflags;
    uint32_t capabilities[4];
    uint32_t capabilities_valid[4];
    char name[PATH_MAX];
    int have_name;
} eden_fsvol_attr_t;

static void fsvol_read_root_attrs(eden_fsvol_attr_t *out)
{
    memset(out, 0, sizeof(*out));
    struct attrlist al;
    memset(&al, 0, sizeof(al));
    al.bitmapcount = ATTR_BIT_MAP_COUNT;
    al.commonattr = ATTR_CMN_CRTIME | ATTR_CMN_MODTIME;
    al.volattr = ATTR_VOL_INFO | ATTR_VOL_SIGNATURE | ATTR_VOL_SIZE |
                 ATTR_VOL_SPACEFREE | ATTR_VOL_SPACEAVAIL |
                 ATTR_VOL_MINALLOCATION | ATTR_VOL_ALLOCATIONCLUMP |
                 ATTR_VOL_IOBLOCKSIZE | ATTR_VOL_FILECOUNT |
                 ATTR_VOL_DIRCOUNT | ATTR_VOL_NAME |
                 ATTR_VOL_MOUNTFLAGS | ATTR_VOL_CAPABILITIES;
    uint8_t buf[1024];
    memset(buf, 0, sizeof(buf));
    if (getattrlist("/", &al, buf, sizeof(buf), 0) != 0) {
        return;
    }
    uint32_t total = 0;
    memcpy(&total, buf, sizeof(total));
    if (total < sizeof(total) || total > sizeof(buf)) {
        return;
    }
    size_t off = sizeof(total);
    size_t ar_off = 0;
    int32_t name_offset = 0;
    uint32_t name_length = 0;
    int ok = 1;
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->crtime, sizeof(out->crtime));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->modtime, sizeof(out->modtime));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->signature, sizeof(out->signature));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->size, sizeof(out->size));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->spacefree, sizeof(out->spacefree));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->spaceavail, sizeof(out->spaceavail));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->minallocation,
                                sizeof(out->minallocation));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->allocationclump,
                                sizeof(out->allocationclump));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->ioblocksize,
                                sizeof(out->ioblocksize));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->filecount, sizeof(out->filecount));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->dircount, sizeof(out->dircount));
    ar_off = off;
    ok = ok && fsvol_take_bytes(buf, total, &off, &name_offset, sizeof(name_offset));
    ok = ok && fsvol_take_bytes(buf, total, &off, &name_length, sizeof(name_length));
    ok = ok && fsvol_take_bytes(buf, total, &off, &out->mountflags, sizeof(out->mountflags));
    ok = ok && fsvol_take_bytes(buf, total, &off, out->capabilities,
                                sizeof(out->capabilities));
    ok = ok && fsvol_take_bytes(buf, total, &off, out->capabilities_valid,
                                sizeof(out->capabilities_valid));
    if (!ok) {
        return;
    }
    if (name_offset >= 0 && name_length > 0 && name_length < sizeof(out->name)) {
        size_t name_off = ar_off + (size_t)name_offset;
        if (name_off < total && (size_t)name_length <= total - name_off) {
            memcpy(out->name, buf + name_off, name_length);
            out->name[name_length] = '\0';
            size_t len = strnlen(out->name, name_length);
            out->name[len] = '\0';
            out->have_name = 1;
        }
    }
    out->have = 1;
}

OSErr FSGetVolumeInfo(FSVolumeRefNum volume, ItemCount volumeIndex,
                      FSVolumeRefNum *actualVolume, UInt32 whichInfo,
                      FSVolumeInfo *info, HFSUniStr255 *volumeName,
                      FSRef *rootDirectory)
{
    if (volume != (FSVolumeRefNum)0 && volume != (FSVolumeRefNum)-100) {
        return (OSErr)EDEN_NSV_ERR;
    }
    if (volumeIndex > 1) {
        return (OSErr)EDEN_NSV_ERR;
    }
    if (volume == (FSVolumeRefNum)0 && volumeIndex == 0) {
        return (OSErr)EDEN_NSV_ERR;
    }
    if (volume != (FSVolumeRefNum)0 && volumeIndex != 0 && volumeIndex != 1) {
        return (OSErr)EDEN_NSV_ERR;
    }

    eden_fsvol_attr_t vol;
    fsvol_read_root_attrs(&vol);
    struct stat rootSt;
    struct statfs sfs;
    int haveRoot = (stat("/", &rootSt) == 0);
    int haveSfs = (statfs("/", &sfs) == 0);

    if (actualVolume != NULL) {
        *actualVolume = (FSVolumeRefNum)-100;
    }
    if (volumeName != NULL) {
        /* Volume name is real kernel metadata from ATTR_VOL_NAME; never invent one. */
        if (vol.have && vol.have_name) {
            fill_hfsunistr255_from_utf8(volumeName, vol.name);
        } else {
            volumeName->length = 0;
        }
    }
    if (rootDirectory != NULL) {
        OSStatus rc = FSPathMakeRef((const UInt8 *)"/", rootDirectory, NULL);
        if (rc != EDEN_NO_ERR) {
            return (OSErr)rc;
        }
    }

    if (info != NULL) {
        memset(info, 0, sizeof(*info));

        if (whichInfo & kFSVolInfoCreateDate) {
            time_t t = 0;
            if (vol.have) {
                t = vol.crtime.tv_sec;
            } else if (haveRoot) {
                t = rootSt.st_birthtimespec.tv_sec;
                if (t == 0) {
                    t = rootSt.st_mtimespec.tv_sec;
                }
            }
            info->createDate = unix_time_to_utcdatetime(t);
        }
        if (whichInfo & kFSVolInfoModDate) {
            time_t t = 0;
            if (vol.have) {
                t = vol.modtime.tv_sec;
            } else if (haveRoot) {
                t = rootSt.st_mtimespec.tv_sec;
            }
            info->modifyDate = unix_time_to_utcdatetime(t);
        }
        /* backupDate, checkedDate, nextAllocation, nextCatalogID, finderInfo,
         * driveNumber and driverRefNum have no real source here: leave zero. */

        if (whichInfo & kFSVolInfoFileCount) {
            info->fileCount = (vol.have) ? vol.filecount : 0U;
        }
        if (whichInfo & kFSVolInfoDirCount) {
            info->folderCount = (vol.have) ? vol.dircount : 0U;
        }
        if (whichInfo & kFSVolInfoSizes) {
            if (vol.have) {
                info->totalBytes = vol.size;
                info->freeBytes = vol.spacefree;
            } else if (haveSfs) {
                uint64_t bs = (uint64_t)sfs.f_bsize;
                info->totalBytes = (uint64_t)sfs.f_blocks * bs;
                info->freeBytes = (uint64_t)sfs.f_bfree * bs;
            }
        }
        if (whichInfo & kFSVolInfoBlocks) {
            if (vol.have && vol.minallocation > 0 && vol.minallocation <= UINT32_MAX) {
                info->blockSize = (UInt32)vol.minallocation;
                info->totalBlocks = (UInt32)(vol.size / vol.minallocation);
                info->freeBlocks = (UInt32)(vol.spacefree / vol.minallocation);
            } else if (haveSfs) {
                info->blockSize = (UInt32)sfs.f_bsize;
                info->totalBlocks = (UInt32)sfs.f_blocks;
                info->freeBlocks = (UInt32)sfs.f_bfree;
            }
        }
        if (whichInfo & (kFSVolInfoRsrcClump | kFSVolInfoDataClump)) {
            uint64_t clump = vol.have ? vol.allocationclump : 0;
            if (clump <= UINT32_MAX) {
                if (whichInfo & kFSVolInfoRsrcClump) {
                    info->rsrcClumpSize = (UInt32)clump;
                }
                if (whichInfo & kFSVolInfoDataClump) {
                    info->dataClumpSize = (UInt32)clump;
                }
            }
        }
        if (whichInfo & kFSVolInfoFlags) {
            uint16_t flags = 0;
            /* This function serves the root/default volume. */
            flags |= (uint16_t)kFSVolFlagDefaultVolumeMask;
            if (vol.have) {
                if (vol.mountflags & MNT_RDONLY) {
                    flags |= (uint16_t)kFSVolFlagSoftwareLockedMask;
                }
                if ((vol.capabilities[VOL_CAPABILITIES_FORMAT] &
                     VOL_CAP_FMT_JOURNAL_ACTIVE) != 0U &&
                    (vol.capabilities_valid[VOL_CAPABILITIES_FORMAT] &
                     VOL_CAP_FMT_JOURNAL_ACTIVE) != 0U) {
                    flags |= (uint16_t)kFSVolFlagJournalingActiveMask;
                }
            } else if (haveSfs) {
                if (sfs.f_flags & MNT_RDONLY) {
                    flags |= (uint16_t)kFSVolFlagSoftwareLockedMask;
                }
                if (sfs.f_flags & MNT_JOURNALED) {
                    flags |= (uint16_t)kFSVolFlagJournalingActiveMask;
                }
            }
            info->flags = flags;
        }
        if (whichInfo & kFSVolInfoFSInfo) {
            if (vol.have) {
                info->signature = (UInt16)(vol.signature & 0xFFFFU);
            }
            if (haveSfs) {
                info->filesystemID = (UInt16)sfs.f_fsid.val[0];
            }
        }
    }
    return EDEN_NO_ERR;
}

/* =========================================================================
 * CarbonCore Debugging: GetMacOSStatusCommentString
 * ========================================================================= */
const char *GetMacOSStatusCommentString(OSStatus err)
{
    switch (err) {
    case 0:    return "Call succeeded with no error";
    case -34:  return "disk full";
    case -35:  return "no such volume";
    case -36:  return "I/O error (bummers)";
    case -39:  return "End of file";
    case -43:  return "File not found";
    case -48:  return "duplicate filename (rename)";
    case -50:  return "error in user parameter list";
    case -54:  return "permissions error (on file open)";
    case -108: return "Not enough room in heap zone /";
    case -109: return "Master Pointer was NIL in HandleZone or other";
    case -111: return "WhichZone failed (applied to free block)";
    case -116: return "Size Check failed";
    case -117: return "trying to move a locked block (MoveHHi)";
    case -120: return "Directory not found";
    case -128: return "User canceled";
    default:   return "";
    }
}

/* =========================================================================
 * CarbonCore File/Folder Manager: FSRefMakePath, FSCompareFSRefs, FSFindFolder
 * ========================================================================= */
_Static_assert(sizeof(LSLaunchFSRefSpec) == 44, "LSLaunchFSRefSpec must be 44 bytes");
_Static_assert(offsetof(LSLaunchFSRefSpec, numDocs) == 8, "LSLaunchFSRefSpec.numDocs offset mismatch");
_Static_assert(offsetof(LSLaunchFSRefSpec, itemRefs) == 16, "LSLaunchFSRefSpec.itemRefs offset mismatch");
_Static_assert(offsetof(LSLaunchFSRefSpec, passThruParams) == 24, "LSLaunchFSRefSpec.passThruParams offset mismatch");
_Static_assert(offsetof(LSLaunchFSRefSpec, launchFlags) == 32, "LSLaunchFSRefSpec.launchFlags offset mismatch");
_Static_assert(offsetof(LSLaunchFSRefSpec, asyncRefCon) == 36, "LSLaunchFSRefSpec.asyncRefCon offset mismatch");

#define EDEN_DIFF_VOL_ERR             (-1303)
#define EDEN_FS_REFS_DIFFERENT_ERR    (-1420)
#define EDEN_PATH_TOO_LONG_ERR        (-2110)
#define EDEN_LS_APP_NOT_FOUND_ERR     (-10814)
#define EDEN_LS_ATTR_NOT_FOUND_ERR    (-10817)

OSStatus FSRefMakePath(const FSRef *ref, UInt8 *path, UInt32 maxPathSize)
{
    if (ref == NULL || path == NULL || maxPathSize == 0) {
        return paramErr;
    }
    char buf[PATH_MAX];
    int  rc = fsref_extract_path(ref, buf, sizeof(buf), NULL);
    if (rc != 0) {
        return rc;
    }
    size_t len = strlen(buf);
    if (len + 1U > (size_t)maxPathSize) {
        return EDEN_PATH_TOO_LONG_ERR;
    }
    memcpy(path, buf, len + 1U);
    return EDEN_NO_ERR;
}

OSErr FSCompareFSRefs(const FSRef *ref1, const FSRef *ref2)
{
    if (ref1 == NULL || ref2 == NULL) {
        return (OSErr)paramErr;
    }
    char     p1[PATH_MAX];
    char     p2[PATH_MAX];
    uint32_t f1 = 0;
    uint32_t f2 = 0;
    int      rc = fsref_extract_path(ref1, p1, sizeof(p1), &f1);
    if (rc != 0) {
        return (OSErr)rc;
    }
    rc = fsref_extract_path(ref2, p2, sizeof(p2), &f2);
    if (rc != 0) {
        return (OSErr)rc;
    }
    struct stat st1;
    struct stat st2;
    if (((f1 & EDEN_FSREF_FLAG_NOFOLLOW) ? lstat(p1, &st1) : stat(p1, &st1)) != 0) {
        return (OSErr)errno_to_osstatus(errno);
    }
    if (((f2 & EDEN_FSREF_FLAG_NOFOLLOW) ? lstat(p2, &st2) : stat(p2, &st2)) != 0) {
        return (OSErr)errno_to_osstatus(errno);
    }
    if (st1.st_dev != st2.st_dev) {
        return (OSErr)EDEN_DIFF_VOL_ERR;
    }
    if (st1.st_ino == st2.st_ino) {
        return EDEN_NO_ERR;
    }
    return (OSErr)EDEN_FS_REFS_DIFFERENT_ERR;
}

static int eden_mkdir_p(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    if (strlcpy(tmp, path, sizeof(tmp)) >= sizeof(tmp)) {
        return -1;
    }
    size_t len = strlen(tmp);
    if (len == 0) {
        return -1;
    }
    if (len > 1 && tmp[len - 1] == '/') {
        tmp[len - 1] = '\0';
    }
    for (char *p = tmp + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, mode);
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

OSErr FSFindFolder(FSVolumeRefNum vRefNum, OSType folderType, Boolean createFolder, FSRef *foundRef)
{
    if (foundRef == NULL) {
        return (OSErr)paramErr;
    }

    const char *home = getenv("HOME");
    if (home == NULL || home[0] == '\0') {
        home = "/tmp";
    }

    int is_system = (vRefNum == (FSVolumeRefNum)kSystemDomain);
    int is_local  = (vRefNum == (FSVolumeRefNum)kLocalDomain);
    int is_user   = !is_system && !is_local;

    char target[PATH_MAX];
    target[0] = '\0';

    switch (folderType) {
    case kDesktopFolderType:
        snprintf(target, sizeof(target), "%s/Desktop", home);
        break;
    case kDocumentsFolderType:
        snprintf(target, sizeof(target), "%s/Documents", home);
        break;
    case kApplicationSupportFolderType:
        if (is_system) {
            strlcpy(target, "/System/Library/Application Support", sizeof(target));
        } else if (is_local) {
            strlcpy(target, "/Library/Application Support", sizeof(target));
        } else {
            snprintf(target, sizeof(target), "%s/Library/Application Support", home);
        }
        break;
    case kPreferencesFolderType:
        if (is_system) {
            strlcpy(target, "/System/Library/Preferences", sizeof(target));
        } else if (is_local) {
            strlcpy(target, "/Library/Preferences", sizeof(target));
        } else {
            snprintf(target, sizeof(target), "%s/Library/Preferences", home);
        }
        break;
    case kCachedDataFolderType:
        if (is_system) {
            strlcpy(target, "/System/Library/Caches", sizeof(target));
        } else if (is_local) {
            strlcpy(target, "/Library/Caches", sizeof(target));
        } else {
            snprintf(target, sizeof(target), "%s/Library/Caches", home);
        }
        break;
    case kTemporaryFolderType: {
        const char *tmp = getenv("TMPDIR");
        struct stat st;
        if (tmp != NULL && tmp[0] != '\0' && stat(tmp, &st) == 0 && S_ISDIR(st.st_mode)) {
            strlcpy(target, tmp, sizeof(target));
        } else {
            strlcpy(target, "/tmp", sizeof(target));
        }
        break;
    }
    case kDomainLibraryFolderType:
        if (is_system) {
            strlcpy(target, "/System/Library", sizeof(target));
        } else if (is_local) {
            strlcpy(target, "/Library", sizeof(target));
        } else {
            snprintf(target, sizeof(target), "%s/Library", home);
        }
        break;
    case kApplicationsFolderType:
        if (is_system) {
            strlcpy(target, "/System/Applications", sizeof(target));
        } else if (is_user && vRefNum == (FSVolumeRefNum)kUserDomain) {
            snprintf(target, sizeof(target), "%s/Applications", home);
        } else {
            strlcpy(target, "/Applications", sizeof(target));
        }
        break;
    case kTrashFolderType:
        snprintf(target, sizeof(target), "%s/.Trash", home);
        break;
    case kUsersFolderType:
        strlcpy(target, "/Users", sizeof(target));
        break;
    case kCurrentUserFolderType:
        strlcpy(target, home, sizeof(target));
        break;
    default:
        return (OSErr)-43; /* fnfErr */
    }

    if (createFolder) {
        (void)eden_mkdir_p(target, 0755);
    }

    return (OSErr)FSPathMakeRef((const UInt8 *)target, foundRef, NULL);
}

/* =========================================================================
 * LaunchServices, UTType, Metadata & Private SPIs (firefox & vscodium)
 * ========================================================================= */
const CFStringRef kLSItemDisplayName      = CFSTR("LSItemDisplayName");
const CFStringRef kLSItemExtension        = CFSTR("LSItemExtension");
const CFStringRef kLSItemContentType      = CFSTR("LSItemContentType");
const CFStringRef kLSItemIsInvisible      = CFSTR("LSItemIsInvisible");
const CFStringRef kUTTagClassNSPboardType = CFSTR("com.apple.nspboard-type");
const CFStringRef kMDItemWhereFroms       = CFSTR("kMDItemWhereFroms");
const CFStringRef kMDItemContentModificationDate = CFSTR("kMDItemContentModificationDate");
const CFStringRef kMDItemContentType      = CFSTR("kMDItemContentType");
const CFStringRef kMDItemContentTypeTree  = CFSTR("kMDItemContentTypeTree");
const CFStringRef kMDItemDisplayName      = CFSTR("kMDItemDisplayName");
const CFStringRef kMDItemFSName           = CFSTR("kMDItemFSName");
const CFStringRef kMDItemFSSize           = CFSTR("kMDItemFSSize");
const CFStringRef kMDItemKind             = CFSTR("kMDItemKind");
const CFStringRef kMDItemPath             = CFSTR("kMDItemPath");
const CFStringRef kMDItemCFBundleIdentifier = CFSTR("kMDItemCFBundleIdentifier");
const CFStringRef kMDQueryScopeHome       = CFSTR("kMDQueryScopeHome");
const CFStringRef kMDQueryScopeComputer   = CFSTR("kMDQueryScopeComputer");
const CFStringRef kMDQueryScopeNetwork    = CFSTR("kMDQueryScopeNetwork");
const CFStringRef kMDQueryScopeAllIndexed = CFSTR("kMDQueryScopeAllIndexed");
const CFStringRef kMDQueryScopeComputerIndexed = CFSTR("kMDQueryScopeComputerIndexed");
const CFStringRef kMDQueryScopeNetworkIndexed = CFSTR("kMDQueryScopeNetworkIndexed");
const CFStringRef kMDQueryProgressNotification = CFSTR("kMDQueryProgressNotification");
const CFStringRef kMDQueryDidFinishNotification = CFSTR("kMDQueryDidFinishNotification");
const CFStringRef kMDQueryDidUpdateNotification = CFSTR("kMDQueryDidUpdateNotification");
const CFStringRef kMDQueryUpdateAddedItems = CFSTR("kMDQueryUpdateAddedItems");
const CFStringRef kMDQueryUpdateChangedItems = CFSTR("kMDQueryUpdateChangedItems");
const CFStringRef kMDQueryUpdateRemovedItems = CFSTR("kMDQueryUpdateRemovedItems");

/* Externs provided by re-exported LaunchServices subframework (LSRegistry.c). */
extern const CFStringRef kUTTagClassFilenameExtension;
extern const CFStringRef kUTTagClassMIMEType;
extern CFStringRef       UTTypeCreatePreferredIdentifierForTag(CFStringRef inTagClass,
                                                               CFStringRef inTag,
                                                               CFStringRef inConformingToUTI);
extern OSStatus          LSFindApplicationForInfo(OSType      inCreator,
                                                  CFStringRef inBundleID,
                                                  CFStringRef inName,
                                                  FSRef      *outAppRef,
                                                  CFURLRef   *outAppURL);

typedef struct eden_ls_launch_url_spec {
    CFURLRef        appURL;
    void           *asyncRefCon;
    CFArrayRef      itemURLs;
    OptionBits      launchFlags;
    const void     *passThruParams;
    CFArrayRef      taskArgs;
    CFDictionaryRef taskEnv;
} eden_ls_launch_url_spec_t;

extern OSStatus LSOpenFromURLSpec(const eden_ls_launch_url_spec_t *inLaunchSpec,
                                  CFURLRef                        *outLaunchedURL);

OSStatus LSCopyItemAttribute(const FSRef *inItem,
                             OptionBits   inRoles,
                             CFStringRef  inAttributeName,
                             CFTypeRef   *outValue)
{
    (void)inRoles;
    if (inItem == NULL || inAttributeName == NULL || outValue == NULL) {
        return paramErr;
    }
    *outValue = NULL;

    char     path[PATH_MAX];
    uint32_t flags = 0;
    int      rc    = fsref_extract_path(inItem, path, sizeof(path), &flags);
    if (rc != 0) {
        return rc;
    }

    struct stat st;
    if (((flags & EDEN_FSREF_FLAG_NOFOLLOW) ? lstat(path, &st) : stat(path, &st)) != 0) {
        return errno_to_osstatus(errno);
    }

    char baseBuf[PATH_MAX];
    strlcpy(baseBuf, path, sizeof(baseBuf));
    const char *base = basename(baseBuf);
    if (base == NULL) {
        base = path;
    }

    if (CFEqual(inAttributeName, kLSItemDisplayName)) {
        *outValue = CFStringCreateWithCString(kCFAllocatorDefault, base, kCFStringEncodingUTF8);
        return EDEN_NO_ERR;
    }
    if (CFEqual(inAttributeName, kLSItemExtension)) {
        const char *dot = strrchr(base, '.');
        if (dot != NULL && dot != base && dot[1] != '\0') {
            *outValue = CFStringCreateWithCString(kCFAllocatorDefault, dot + 1, kCFStringEncodingUTF8);
        }
        return EDEN_NO_ERR;
    }
    if (CFEqual(inAttributeName, kLSItemContentType)) {
        if (S_ISDIR(st.st_mode)) {
            *outValue = CFRetain(CFSTR("public.folder"));
            return EDEN_NO_ERR;
        }
        const char *dot = strrchr(base, '.');
        if (dot != NULL && dot != base && dot[1] != '\0') {
            CFStringRef ext = CFStringCreateWithCString(kCFAllocatorDefault, dot + 1, kCFStringEncodingUTF8);
            if (ext != NULL) {
                CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, ext, NULL);
                CFRelease(ext);
                if (uti != NULL) {
                    *outValue = uti;
                    return EDEN_NO_ERR;
                }
            }
        }
        *outValue = CFRetain(CFSTR("public.data"));
        return EDEN_NO_ERR;
    }
    if (CFEqual(inAttributeName, kLSItemIsInvisible)) {
        *outValue = (base[0] == '.') ? kCFBooleanTrue : kCFBooleanFalse;
        return EDEN_NO_ERR;
    }
    return EDEN_LS_ATTR_NOT_FOUND_ERR;
}

/* UTTypeCopyDescription is provided by re-exported LaunchServices (LSRegistry.c). */

OSStatus LSCopyApplicationForMIMEType(CFStringRef inMIMEType, OptionBits inRoleMask, CFURLRef *outAppURL)
{
    if (inMIMEType == NULL || outAppURL == NULL) {
        return paramErr;
    }
    *outAppURL = NULL;

    CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, inMIMEType, NULL);
    if (uti == NULL) {
        return EDEN_LS_APP_NOT_FOUND_ERR;
    }
    CFStringRef bundleID = LSCopyDefaultRoleHandlerForContentType(uti, inRoleMask);
    CFRelease(uti);
    if (bundleID == NULL) {
        return EDEN_LS_APP_NOT_FOUND_ERR;
    }
    OSStatus st = LSFindApplicationForInfo(0, bundleID, NULL, NULL, outAppURL);
    CFRelease(bundleID);
    if (st != EDEN_NO_ERR || *outAppURL == NULL) {
        return EDEN_LS_APP_NOT_FOUND_ERR;
    }
    return EDEN_NO_ERR;
}

OSStatus LSGetApplicationForInfo(OSType      inType,
                                 OSType      inCreator,
                                 CFStringRef inExtension,
                                 OptionBits  inRoleMask,
                                 FSRef      *outAppRef,
                                 CFURLRef   *outAppURL)
{
    (void)inType;
    if (outAppRef != NULL) {
        memset(outAppRef, 0, sizeof(*outAppRef));
    }
    if (outAppURL != NULL) {
        *outAppURL = NULL;
    }

    CFStringRef bundleID = NULL;
    if (inExtension != NULL) {
        CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, inExtension, NULL);
        if (uti != NULL) {
            bundleID = LSCopyDefaultRoleHandlerForContentType(uti, inRoleMask);
            CFRelease(uti);
        }
    }
    if (bundleID == NULL && inCreator == 0) {
        return EDEN_LS_APP_NOT_FOUND_ERR;
    }

    CFURLRef appURL = NULL;
    OSStatus st     = LSFindApplicationForInfo(inCreator, bundleID, NULL, outAppRef, &appURL);
    if (bundleID != NULL) {
        CFRelease(bundleID);
    }
    if (st != EDEN_NO_ERR || appURL == NULL) {
        if (appURL != NULL) {
            CFRelease(appURL);
        }
        return EDEN_LS_APP_NOT_FOUND_ERR;
    }

    if (outAppRef != NULL) {
        UInt8 appPath[PATH_MAX];
        if (CFURLGetFileSystemRepresentation(appURL, true, appPath, (CFIndex)sizeof(appPath))) {
            (void)FSPathMakeRef(appPath, outAppRef, NULL);
        }
    }
    if (outAppURL != NULL) {
        *outAppURL = appURL;
    } else {
        CFRelease(appURL);
    }
    return EDEN_NO_ERR;
}

OSStatus LSOpenFromRefSpec(const LSLaunchFSRefSpec *inLaunchSpec, FSRef *outLaunchedRef)
{
    if (inLaunchSpec == NULL) {
        return paramErr;
    }
    if (inLaunchSpec->appRef == NULL && (inLaunchSpec->numDocs == 0 || inLaunchSpec->itemRefs == NULL)) {
        return paramErr;
    }

    CFURLRef          appURL   = NULL;
    CFMutableArrayRef itemURLs = NULL;
    UInt8             pathBuf[PATH_MAX];

    if (inLaunchSpec->appRef != NULL) {
        OSStatus rc = FSRefMakePath(inLaunchSpec->appRef, pathBuf, (UInt32)sizeof(pathBuf));
        if (rc != EDEN_NO_ERR) {
            return rc;
        }
        struct stat st;
        Boolean     isDir = (stat((const char *)pathBuf, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
        appURL            = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, pathBuf, (CFIndex)strlen((const char *)pathBuf), isDir);
        if (appURL == NULL) {
            return EDEN_MEM_FULL_ERR;
        }
    }

    if (inLaunchSpec->numDocs > 0 && inLaunchSpec->itemRefs != NULL) {
        itemURLs = CFArrayCreateMutable(kCFAllocatorDefault, (CFIndex)inLaunchSpec->numDocs, &kCFTypeArrayCallBacks);
        if (itemURLs == NULL) {
            if (appURL != NULL) {
                CFRelease(appURL);
            }
            return EDEN_MEM_FULL_ERR;
        }
        for (ItemCount i = 0; i < inLaunchSpec->numDocs; i++) {
            OSStatus rc = FSRefMakePath(&inLaunchSpec->itemRefs[i], pathBuf, (UInt32)sizeof(pathBuf));
            if (rc != EDEN_NO_ERR) {
                CFRelease(itemURLs);
                if (appURL != NULL) {
                    CFRelease(appURL);
                }
                return rc;
            }
            struct stat st;
            Boolean     isDir = (stat((const char *)pathBuf, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
            CFURLRef    u     = CFURLCreateFromFileSystemRepresentation(
                kCFAllocatorDefault, pathBuf, (CFIndex)strlen((const char *)pathBuf), isDir);
            if (u != NULL) {
                CFArrayAppendValue(itemURLs, u);
                CFRelease(u);
            }
        }
    }

    eden_ls_launch_url_spec_t urlSpec;
    memset(&urlSpec, 0, sizeof(urlSpec));
    urlSpec.appURL         = appURL;
    urlSpec.itemURLs       = itemURLs;
    urlSpec.passThruParams = inLaunchSpec->passThruParams;
    urlSpec.launchFlags    = inLaunchSpec->launchFlags;
    urlSpec.asyncRefCon    = inLaunchSpec->asyncRefCon;

    CFURLRef launchedURL = NULL;
    OSStatus st          = LSOpenFromURLSpec(&urlSpec, (outLaunchedRef != NULL) ? &launchedURL : NULL);

    if (outLaunchedRef != NULL && launchedURL != NULL) {
        if (CFURLGetFileSystemRepresentation(launchedURL, true, pathBuf, (CFIndex)sizeof(pathBuf))) {
            (void)FSPathMakeRef(pathBuf, outLaunchedRef, NULL);
        }
    }
    if (launchedURL != NULL) {
        CFRelease(launchedURL);
    }
    if (itemURLs != NULL) {
        CFRelease(itemURLs);
    }
    if (appURL != NULL) {
        CFRelease(appURL);
    }
    return st;
}

void _CSCheckFixDisable(void)
{
    /* Intentional no-op matching macOS CoreServices private SPI. */
}

typedef struct eden_block_literal {
    void *isa;
    int   flags;
    int   reserved;
    void (*invoke)(void *, CFDictionaryRef);
    void *descriptor;
} eden_block_literal_t;

OSStatus _LSSetApplicationLaunchServicesServerConnectionStatus(uint64_t flags, void *block)
{
    (void)flags;
    if (block != NULL) {
        eden_block_literal_t *lit = (eden_block_literal_t *)block;
        if (lit->invoke != NULL) {
            lit->invoke(block, NULL);
        }
    }
    return EDEN_NO_ERR;
}
