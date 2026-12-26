/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Unit tests for Frameworks/DiskArbitration/DADiskProbe.c:
 *   - da_perform_eject failure paths (open, DKIOCEJECT, non-ejectable, boot disk, busy unmount, missing disk)
 *   - da_perform_unmount whole-disk and root-volume boot-disk protection
 *   - Valid eject and whole-disk unmount flows
 */

#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/disk.h>
#include <sys/mount.h>

#define DA_UNIT_TEST 1
#include "DADisk.h"
#include "DADissenter.h"
#include "DiskArbitration.h"

/* Pull in real DADiskProbe.c implementation directly with test ops seam. */
#include "DADiskProbe.c"

typedef struct {
    struct statfs mounts[8];
    int mount_count;
    bool root_statfs_ok;
    struct statfs root_statfs;

    bool fail_getfsstat_count;
    bool fail_getfsstat_fill;
    bool fail_calloc;
    bool fail_root_resolve;

    bool disk_exists;
    bool disk_ejectable;

    int fail_unmount_errno;
    char fail_unmount_path[PATH_MAX];
    int unmount_calls;
    char unmounted_paths[8][PATH_MAX];
    int rmdir_calls;

    int open_return_fd;
    int open_errno;
    int open_calls;
    char last_open_path[128];

    int ioctl_return;
    int ioctl_errno;
    int ioctl_calls;
    unsigned long last_ioctl_req;

    int close_calls;
} test_env_t;

static test_env_t g_env;

static void env_reset(void) {
    memset(&g_env, 0, sizeof(g_env));
    g_env.disk_exists = true;
    g_env.disk_ejectable = true;
    g_env.open_return_fd = 42;
}

static void env_add_mount(const char *from, const char *on) {
    if (g_env.mount_count >= 8)
        return;
    struct statfs *sf = &g_env.mounts[g_env.mount_count++];
    memset(sf, 0, sizeof(*sf));
    snprintf(sf->f_mntfromname, sizeof(sf->f_mntfromname), "%s", from);
    snprintf(sf->f_mntonname, sizeof(sf->f_mntonname), "%s", on);
    if (strcmp(on, "/") == 0) {
        g_env.root_statfs_ok = true;
        g_env.root_statfs = *sf;
    }
}

static int test_getfsstat(struct statfs *buf, int bufsize, int flags) {
    (void)flags;
    if (!buf) {
        if (g_env.fail_getfsstat_count) {
            errno = EIO;
            return -1;
        }
        return g_env.mount_count;
    }
    if (g_env.fail_getfsstat_fill) {
        errno = EIO;
        return -1;
    }
    int cap = bufsize / (int)sizeof(struct statfs);
    int n = (g_env.mount_count < cap) ? g_env.mount_count : cap;
    for (int i = 0; i < n; i++) {
        buf[i] = g_env.mounts[i];
    }
    return n;
}

static void *test_calloc(size_t count, size_t size) {
    if (g_env.fail_calloc) {
        errno = ENOMEM;
        return NULL;
    }
    return calloc(count, size);
}

static int test_statfs(const char *path, struct statfs *buf) {
    if (strcmp(path, "/") == 0 && g_env.root_statfs_ok) {
        *buf = g_env.root_statfs;
        return 0;
    }
    errno = ENOENT;
    return -1;
}

static bool test_resolve_mount_bsd(const char *mntfromname, const char *mntonname, char *out,
                                   size_t out_size) {
    if (mntfromname && da_normalize_bsd_name(mntfromname, out, out_size)) {
        return true;
    }
    /* Simulate XNU "root_device" resolving to disk0s2 when mounted at "/" */
    if (!g_env.fail_root_resolve && mntfromname && strcmp(mntfromname, "root_device") == 0 &&
        mntonname && strcmp(mntonname, "/") == 0) {
        snprintf(out, out_size, "disk0s2");
        return true;
    }
    return false;
}

static int test_unmount(const char *dir, int flags) {
    (void)flags;
    if (g_env.unmount_calls < 8) {
        snprintf(g_env.unmounted_paths[g_env.unmount_calls], PATH_MAX, "%s", dir);
    }
    g_env.unmount_calls++;
    if (g_env.fail_unmount_errno != 0 &&
        (g_env.fail_unmount_path[0] == '\0' || strcmp(g_env.fail_unmount_path, dir) == 0)) {
        errno = g_env.fail_unmount_errno;
        return -1;
    }
    /* Remove unmounted entry from active mount table */
    for (int i = 0; i < g_env.mount_count; i++) {
        if (strcmp(g_env.mounts[i].f_mntonname, dir) == 0) {
            for (int j = i + 1; j < g_env.mount_count; j++) {
                g_env.mounts[j - 1] = g_env.mounts[j];
            }
            g_env.mount_count--;
            break;
        }
    }
    return 0;
}

static int test_rmdir(const char *path) {
    (void)path;
    g_env.rmdir_calls++;
    return 0;
}

static CFDictionaryRef test_probe_desc(const char *bsd_name) {
    if (!g_env.disk_exists)
        return NULL;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 8, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    dict_set_cstr(dict, kDADiskDescriptionMediaBSDNameKey, bsd_name);
    CFDictionarySetValue(dict, kDADiskDescriptionMediaEjectableKey,
                         g_env.disk_ejectable ? kCFBooleanTrue : kCFBooleanFalse);
    return dict;
}

static int test_open_rdev(const char *path, int oflag) {
    (void)oflag;
    g_env.open_calls++;
    snprintf(g_env.last_open_path, sizeof(g_env.last_open_path), "%s", path);
    if (g_env.open_return_fd < 0) {
        errno = g_env.open_errno;
        return -1;
    }
    return g_env.open_return_fd;
}

static int test_ioctl_eject(int fd, unsigned long req) {
    (void)fd;
    g_env.ioctl_calls++;
    g_env.last_ioctl_req = req;
    if (g_env.ioctl_return != 0) {
        errno = g_env.ioctl_errno;
        return -1;
    }
    return 0;
}

static int test_close(int fd) {
    (void)fd;
    g_env.close_calls++;
    return 0;
}

static const da_eject_unmount_ops_t kTestOps = {
    .getfsstat_fn = test_getfsstat,
    .statfs_fn = test_statfs,
    .resolve_mount_bsd_fn = test_resolve_mount_bsd,
    .calloc_fn = test_calloc,
    .unmount_fn = test_unmount,
    .rmdir_fn = test_rmdir,
    .probe_desc_fn = test_probe_desc,
    .open_rdev_fn = test_open_rdev,
    .ioctl_eject_fn = test_ioctl_eject,
    .close_fn = test_close,
};

static int g_fails = 0;

static void check(const char *name, bool cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    da_test_set_eject_unmount_ops(&kTestOps);
    char msg[256];

    /* 1. Refuse non-ejectable disk before unmounting any volume */
    env_reset();
    g_env.disk_ejectable = false;
    env_add_mount("/dev/disk0s2", "/");
    env_add_mount("/dev/disk1s1", "/Volumes/InternalData");
    msg[0] = '\0';
    int32_t rc = da_perform_eject("disk1", 0, msg, sizeof(msg));
    check("eject_non_ejectable_rc", rc == kDAReturnUnsupported);
    check("eject_non_ejectable_no_unmount", g_env.unmount_calls == 0);
    check("eject_non_ejectable_no_open", g_env.open_calls == 0 && g_env.ioctl_calls == 0);
    check("eject_non_ejectable_msg", strstr(msg, "not ejectable") != NULL);

    /* 2. Refuse ejecting boot disk (even if marked ejectable) BEFORE unmounting sibling EFI */
    env_reset();
    g_env.disk_ejectable = true;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("root_device", "/"); /* resolves to disk0s2 */
    msg[0] = '\0';
    rc = da_perform_eject("disk0", 0, msg, sizeof(msg));
    check("eject_boot_disk_rc", rc == kDAReturnBusy);
    check("eject_boot_disk_sibling_untouched", g_env.unmount_calls == 0);
    check("eject_boot_disk_no_open", g_env.open_calls == 0 && g_env.ioctl_calls == 0);
    check("eject_boot_disk_msg", strstr(msg, "root volume") != NULL);

    /* 3. Refuse ejecting a sibling partition on the boot disk before unmounting anything */
    env_reset();
    g_env.disk_ejectable = true;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("/dev/disk0s2", "/");
    msg[0] = '\0';
    rc = da_perform_eject("disk0s1", 0, msg, sizeof(msg));
    check("eject_boot_partition_rc", rc == kDAReturnBusy);
    check("eject_boot_partition_sibling_untouched", g_env.unmount_calls == 0);

    /* 4. Refuse whole-disk unmount on boot disk BEFORE unmounting sibling volume */
    env_reset();
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("root_device", "/");
    msg[0] = '\0';
    rc = da_perform_unmount("disk0", 0, msg, sizeof(msg));
    check("unmount_whole_boot_disk_rc", rc == kDAReturnBusy);
    check("unmount_whole_boot_disk_sibling_untouched", g_env.unmount_calls == 0);

    /* 4b. Refuse kDADiskUnmountOptionWhole passed with sibling partition of boot disk */
    env_reset();
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("/dev/disk0s2", "/");
    msg[0] = '\0';
    rc = da_perform_unmount("disk0s1", kDADiskUnmountOptionWhole, msg, sizeof(msg));
    check("unmount_whole_opt_boot_sibling_rc", rc == kDAReturnBusy);
    check("unmount_whole_opt_boot_sibling_untouched", g_env.unmount_calls == 0);

    /* 5. Refuse direct single-partition unmount of root volume (even with force) */
    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    msg[0] = '\0';
    rc = da_perform_unmount("disk0s2", kDADiskUnmountOptionForce, msg, sizeof(msg));
    check("unmount_root_single_rc", rc == kDAReturnBusy);
    check("unmount_root_single_no_unmount", g_env.unmount_calls == 0);

    /* 6. open() failure returns real error (EACCES -> kDAReturnNotPermitted, ENOENT -> kDAReturnNotFound) */
    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    env_add_mount("/dev/disk2s1", "/Volumes/USB");
    g_env.open_return_fd = -1;
    g_env.open_errno = EACCES;
    msg[0] = '\0';
    rc = da_perform_eject("disk2", 0, msg, sizeof(msg));
    check("eject_open_eacces_rc", rc == kDAReturnNotPermitted);
    check("eject_open_eacces_no_ioctl", g_env.ioctl_calls == 0 && g_env.close_calls == 0);
    check("eject_open_eacces_msg", strstr(msg, "/dev/rdisk2") != NULL);

    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    g_env.open_return_fd = -1;
    g_env.open_errno = ENOENT;
    msg[0] = '\0';
    rc = da_perform_eject("disk2", 0, msg, sizeof(msg));
    check("eject_open_enoent_rc", rc == kDAReturnNotFound);

    /* 7. DKIOCEJECT ioctl failure returns real error and closes fd */
    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    env_add_mount("/dev/disk2s1", "/Volumes/USB");
    g_env.ioctl_return = -1;
    g_env.ioctl_errno = ENOTTY;
    msg[0] = '\0';
    rc = da_perform_eject("disk2", 0, msg, sizeof(msg));
    check("eject_ioctl_enotty_rc", rc == kDAReturnUnsupported);
    check("eject_ioctl_enotty_closed_fd", g_env.ioctl_calls == 1 && g_env.close_calls == 1);
    check("eject_ioctl_enotty_req", g_env.last_ioctl_req == (unsigned long)DKIOCEJECT);

    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    g_env.ioctl_return = -1;
    g_env.ioctl_errno = EIO;
    msg[0] = '\0';
    rc = da_perform_eject("disk2", 0, msg, sizeof(msg));
    check("eject_ioctl_eio_rc", rc == kDAReturnError);
    check("eject_ioctl_eio_closed_fd", g_env.close_calls == 1);

    /* 8. Missing disk fails with kDAReturnNotFound */
    env_reset();
    g_env.disk_exists = false;
    msg[0] = '\0';
    rc = da_perform_eject("disk99", 0, msg, sizeof(msg));
    check("eject_missing_disk_rc", rc == kDAReturnNotFound);
    check("eject_missing_disk_no_unmount", g_env.unmount_calls == 0);

    /* 9. Busy volume unmount aborts eject before open/ioctl */
    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    env_add_mount("/dev/disk2s1", "/Volumes/BusyVol");
    g_env.fail_unmount_errno = EBUSY;
    msg[0] = '\0';
    rc = da_perform_eject("disk2", 0, msg, sizeof(msg));
    check("eject_busy_unmount_rc", rc == kDAReturnBusy);
    check("eject_busy_unmount_no_open", g_env.open_calls == 0 && g_env.ioctl_calls == 0);

    /* 10. Valid ejectable non-boot disk unmounts all volumes, opens /dev/rdisk2, runs DKIOCEJECT */
    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    env_add_mount("/dev/disk2s1", "/Volumes/ScratchA");
    env_add_mount("/dev/disk2s2", "/Volumes/ScratchB");
    msg[0] = '\0';
    rc = da_perform_eject("disk2", 0, msg, sizeof(msg));
    check("eject_valid_rc", rc == kDAReturnSuccess);
    check("eject_valid_unmounted_both", g_env.unmount_calls == 2);
    check("eject_valid_open_ioctl_close",
          g_env.open_calls == 1 && strcmp(g_env.last_open_path, "/dev/rdisk2") == 0 &&
              g_env.ioctl_calls == 1 && g_env.last_ioctl_req == (unsigned long)DKIOCEJECT &&
              g_env.close_calls == 1);

    /* 11. Valid whole-disk unmount on non-boot disk */
    env_reset();
    env_add_mount("/dev/disk0s2", "/");
    env_add_mount("/dev/disk2s1", "/Volumes/ScratchA");
    env_add_mount("/dev/disk2s2", "/Volumes/ScratchB");
    msg[0] = '\0';
    rc = da_perform_unmount("disk2", 0, msg, sizeof(msg));
    check("unmount_whole_valid_rc", rc == kDAReturnSuccess);
    check("unmount_whole_valid_unmounted_both", g_env.unmount_calls == 2);

    /* 12. Fail closed when root disk cannot be identified (unresolvable root_device + EFI sibling) */
    env_reset();
    g_env.disk_ejectable = true;
    g_env.fail_root_resolve = true;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("root_device", "/");
    msg[0] = '\0';
    rc = da_perform_eject("disk0", 0, msg, sizeof(msg));
    check("eject_unknown_root_refused", rc != kDAReturnSuccess);
    check("eject_unknown_root_no_unmount", g_env.unmount_calls == 0);
    check("eject_unknown_root_no_open_ioctl", g_env.open_calls == 0 && g_env.ioctl_calls == 0);
    check("eject_unknown_root_msg", strstr(msg, "Cannot identify root disk") != NULL);

    msg[0] = '\0';
    rc = da_perform_unmount("disk0", 0, msg, sizeof(msg));
    check("unmount_whole_unknown_root_refused", rc != kDAReturnSuccess);
    check("unmount_whole_unknown_root_no_unmount", g_env.unmount_calls == 0);

    /* 13. Fail closed when statfs("/") fails and "/" is absent from getfsstat */
    env_reset();
    g_env.disk_ejectable = true;
    g_env.root_statfs_ok = false;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    msg[0] = '\0';
    rc = da_perform_eject("disk0", 0, msg, sizeof(msg));
    check("eject_statfs_fail_refused", rc != kDAReturnSuccess);
    check("eject_statfs_fail_no_unmount_or_ioctl",
          g_env.unmount_calls == 0 && g_env.open_calls == 0 && g_env.ioctl_calls == 0);

    msg[0] = '\0';
    rc = da_perform_unmount("disk0", 0, msg, sizeof(msg));
    check("unmount_whole_statfs_fail_refused", rc != kDAReturnSuccess);
    check("unmount_whole_statfs_fail_no_unmount", g_env.unmount_calls == 0);

    /* 14. Fail closed when getfsstat fails on count query or fill query */
    env_reset();
    g_env.disk_ejectable = true;
    g_env.fail_getfsstat_count = true;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("/dev/disk0s2", "/");
    msg[0] = '\0';
    rc = da_perform_eject("disk0", 0, msg, sizeof(msg));
    check("eject_getfsstat_count_fail_refused", rc != kDAReturnSuccess);
    check("eject_getfsstat_count_fail_untouched",
          g_env.unmount_calls == 0 && g_env.open_calls == 0 && g_env.ioctl_calls == 0);

    msg[0] = '\0';
    rc = da_perform_unmount("disk0", 0, msg, sizeof(msg));
    check("unmount_whole_getfsstat_count_fail_refused", rc != kDAReturnSuccess);
    check("unmount_whole_getfsstat_count_fail_untouched", g_env.unmount_calls == 0);

    env_reset();
    g_env.disk_ejectable = true;
    g_env.fail_getfsstat_fill = true;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("/dev/disk0s2", "/");
    msg[0] = '\0';
    rc = da_perform_eject("disk0", 0, msg, sizeof(msg));
    check("eject_getfsstat_fill_fail_refused", rc != kDAReturnSuccess);
    check("eject_getfsstat_fill_fail_untouched",
          g_env.unmount_calls == 0 && g_env.open_calls == 0 && g_env.ioctl_calls == 0);

    msg[0] = '\0';
    rc = da_perform_unmount("disk0", 0, msg, sizeof(msg));
    check("unmount_whole_getfsstat_fill_fail_refused", rc != kDAReturnSuccess);
    check("unmount_whole_getfsstat_fill_fail_untouched", g_env.unmount_calls == 0);

    /* 15. Fail closed when allocation fails */
    env_reset();
    g_env.disk_ejectable = true;
    g_env.fail_calloc = true;
    env_add_mount("/dev/disk0s1", "/Volumes/EFI");
    env_add_mount("/dev/disk0s2", "/");
    msg[0] = '\0';
    rc = da_perform_eject("disk0", 0, msg, sizeof(msg));
    check("eject_alloc_fail_rc", rc == kDAReturnNoResources);
    check("eject_alloc_fail_untouched",
          g_env.unmount_calls == 0 && g_env.open_calls == 0 && g_env.ioctl_calls == 0);

    msg[0] = '\0';
    rc = da_perform_unmount("disk0", 0, msg, sizeof(msg));
    check("unmount_whole_alloc_fail_rc", rc == kDAReturnNoResources);
    check("unmount_whole_alloc_fail_untouched", g_env.unmount_calls == 0);

    printf("SUMMARY: fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
