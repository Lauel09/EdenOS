/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific FSGetVolumeInfo behavior (#183): values come from the real
 * root volume and fields without a real source stay zero.
 */
#include <CoreServices/CoreServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

static int date_nonzero(const UTCDateTime *d) {
    return d->highSeconds != 0 || d->lowSeconds != 0 || d->fraction != 0;
}

int main(void) {
    setbuf(stdout, NULL);
    FSVolumeInfo vi;
    memset(&vi, 0xAA, sizeof(vi));
    HFSUniStr255 name;
    memset(&name, 0, sizeof(name));
    FSRef root;
    memset(&root, 0, sizeof(root));
    FSVolumeRefNum actual = 0;
    OSStatus st = FSGetVolumeInfo(kFSInvalidVolumeRefNum, 1, &actual,
                                  kFSVolInfoGettableInfo, &vi, &name, &root);
    ck("st", (long)st, 0);
    ck("actual_nonzero", actual != 0 ? 1 : 0, 1);
    ck("name_pos", name.length > 0 ? 1 : 0, 1);
    UInt8 path[1024];
    memset(path, 0, sizeof(path));
    ck("root_path", FSRefMakePath(&root, path, sizeof(path)) == 0 &&
                    strcmp((char *)path, "/") == 0 ? 1 : 0, 1);

    ck("total_pos", vi.totalBytes > 0 ? 1 : 0, 1);
    ck("free_le_total", vi.freeBytes <= vi.totalBytes ? 1 : 0, 1);
    ck("blocksize_pos", vi.blockSize > 0 ? 1 : 0, 1);
    ck("totalblocks_pos", vi.totalBlocks > 0 ? 1 : 0, 1);
    ck("freeblocks_le_total", vi.freeBlocks <= vi.totalBlocks ? 1 : 0, 1);
    ck("create_date_pos", date_nonzero(&vi.createDate), 1);
    ck("modify_date_pos", date_nonzero(&vi.modifyDate), 1);
    ck("signature_pos", vi.signature != 0 ? 1 : 0, 1);
    ck("default_flag", (vi.flags & kFSVolFlagDefaultVolumeMask) != 0 ? 1 : 0, 1);
    UInt16 known = kFSVolFlagDefaultVolumeMask | kFSVolFlagFilesOpenMask |
                   kFSVolFlagHardwareLockedMask | kFSVolFlagJournalingActiveMask |
                   kFSVolFlagSoftwareLockedMask;
    ck("flags_known_only", (vi.flags & (UInt16)~known) == 0 ? 1 : 0, 1);
    struct statfs sfs;
    int have_sfs = (statfs("/", &sfs) == 0);
    ck("statfs", have_sfs ? 1 : 0, 1);
    if (have_sfs) {
        int ro = (sfs.f_flags & MNT_RDONLY) != 0;
        int flag_ro = (vi.flags & kFSVolFlagSoftwareLockedMask) != 0;
        ck("readonly_flag_matches", flag_ro == ro ? 1 : 0, 1);
    }

    /* Fields with no real source must be zero. */
    ck("backup_date_zero", date_nonzero(&vi.backupDate) == 0 ? 1 : 0, 1);
    ck("checked_date_zero", date_nonzero(&vi.checkedDate) == 0 ? 1 : 0, 1);
    ck("next_alloc_zero", vi.nextAllocation, 0);
    ck("next_catalog_zero", vi.nextCatalogID, 0);
    int fi_zero = 1;
    for (size_t i = 0; i < sizeof(vi.finderInfo); i++)
        if (vi.finderInfo[i] != 0) fi_zero = 0;
    ck("finder_info_zero", fi_zero, 1);
    ck("drive_number_zero", vi.driveNumber, 0);
    ck("driver_refnum_zero", vi.driverRefNum, 0);

    ck("bad_index", (long)FSGetVolumeInfo(kFSInvalidVolumeRefNum, 9999, NULL,
                                           kFSVolInfoNone, NULL, NULL, NULL), -35);
    ck("bad_volume", (long)FSGetVolumeInfo((FSVolumeRefNum)9999, 0, NULL,
                                            kFSVolInfoNone, NULL, NULL, NULL), -35);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-FSVOL-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
