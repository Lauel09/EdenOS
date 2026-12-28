/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #219: diskarbitrationd caller checks and normal-user mount limits. */

#include "da_auth.h"

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>

/* Subset of DiskArbitration.c key definitions needed by da_auth.c. */
const CFStringRef kDADiskDescriptionMediaRemovableKey = CFSTR("DAMediaRemovable");
const CFStringRef kDADiskDescriptionMediaEjectableKey = CFSTR("DAMediaEjectable");
const CFStringRef kDADiskDescriptionDeviceInternalKey = CFSTR("DADeviceInternal");

static int g_fails = 0;
static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static CFDictionaryRef make_desc(bool internal, bool removable, bool ejectable) {
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(dict, kDADiskDescriptionDeviceInternalKey,
                         internal ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(dict, kDADiskDescriptionMediaRemovableKey,
                         removable ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(dict, kDADiskDescriptionMediaEjectableKey,
                         ejectable ? kCFBooleanTrue : kCFBooleanFalse);
    return dict;
}

static int32_t run_check(da_auth_peer_t peer, da_auth_op_t op, CFDictionaryRef desc,
                         const char *path, uint32_t options, const char *const *args, size_t nargs,
                         uid_t owner) {
    char msg[256] = "";
    return da_auth_check_operation(&peer, op, desc, path, options, args, nargs, owner, msg,
                                   sizeof(msg));
}

int main(void) {
    da_auth_peer_t console_user = {
        .uid = 501,
        .gid = 20,
        .is_admin = false,
        .is_console_user = true,
    };
    da_auth_peer_t other_user = {
        .uid = 502,
        .gid = 20,
        .is_admin = false,
        .is_console_user = false,
    };
    da_auth_peer_t admin = {
        .uid = 0,
        .gid = 0,
        .is_admin = true,
        .is_console_user = false,
    };
    CFDictionaryRef removable = make_desc(false, true, true);
    CFDictionaryRef internal = make_desc(true, false, false);
    const char *mount_args[1] = {"noowners"};

    check("root_is_admin", da_auth_is_admin(0, 0));
    check("nobody_is_not_admin", !da_auth_is_admin(65534, 65534));

    /* Console marker: only a root-owned regular file, never a symlink or FIFO. */
    char tmpdir[] = "/tmp/da-auth-marker.XXXXXX";
    if (!mkdtemp(tmpdir))
        return 2;
    char marker[256], symlinkpath[256], fifopath[256], dirmarker[256];
    snprintf(marker, sizeof(marker), "%s/loginwindow.ready", tmpdir);
    snprintf(symlinkpath, sizeof(symlinkpath), "%s/marker-link", tmpdir);
    snprintf(fifopath, sizeof(fifopath), "%s/marker-fifo", tmpdir);
    snprintf(dirmarker, sizeof(dirmarker), "%s/marker-dir", tmpdir);
    int mfd = open(marker, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    const char *marker_text = "ready=1 pid=1 user=eden\n";
    bool marker_ok =
        mfd >= 0 && write(mfd, marker_text, strlen(marker_text)) == (ssize_t)strlen(marker_text);
    if (mfd >= 0)
        close(mfd);
    bool link_ok = symlink(marker, symlinkpath) == 0;
    bool fifo_ok = mkfifo(fifopath, 0600) == 0;
    bool dir_ok = mkdir(dirmarker, 0700) == 0;
    check("console_marker_user_owned_refused",
          marker_ok && da_auth_console_uid_from_path(marker) == (uid_t)-1);
    check("console_marker_symlink_refused",
          link_ok && da_auth_console_uid_from_path(symlinkpath) == (uid_t)-1);
    check("console_marker_fifo_refused",
          fifo_ok && da_auth_console_uid_from_path(fifopath) == (uid_t)-1);
    check("console_marker_dir_refused",
          dir_ok && da_auth_console_uid_from_path(dirmarker) == (uid_t)-1);
    check("console_marker_missing_refused",
          da_auth_console_uid_from_path("/tmp/no-such-loginwindow.ready") == (uid_t)-1);
    unlink(marker);
    unlink(symlinkpath);
    unlink(fifopath);
    rmdir(dirmarker);
    rmdir(tmpdir);

    int sv[2];
    bool socket_ok = (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    da_auth_peer_t live_peer;
    bool got_peer = socket_ok && da_auth_peer_from_socket(sv[1], &live_peer);
    check("socket_peer_uid",
          socket_ok && got_peer && live_peer.uid == getuid() && live_peer.gid == getgid());
    if (socket_ok) {
        close(sv[0]);
        close(sv[1]);
    }

    /* Disk Utility and DiskImageMounter use default mount settings. */
    check("console_mount_removable_default",
          run_check(console_user, DA_AUTH_OP_MOUNT, removable, NULL, kDADiskMountOptionDefault,
                    NULL, 0, 0) == kDAReturnSuccess);
    check("disk_utility_mount_default",
          run_check(console_user, DA_AUTH_OP_MOUNT, removable, "", kDADiskMountOptionDefault, NULL,
                    0, 0) == kDAReturnSuccess);

    check("console_mount_internal_refused",
          run_check(console_user, DA_AUTH_OP_MOUNT, internal, NULL, kDADiskMountOptionDefault, NULL,
                    0, 0) == kDAReturnNotPermitted);
    check("console_mount_custom_path_refused",
          run_check(console_user, DA_AUTH_OP_MOUNT, removable, "/tmp/custom",
                    kDADiskMountOptionDefault, NULL, 0, 0) == kDAReturnNotPermitted);
    check("console_mount_options_refused",
          run_check(console_user, DA_AUTH_OP_MOUNT, removable, NULL, kDADiskMountOptionWhole, NULL,
                    0, 0) == kDAReturnNotPermitted);
    check("console_mount_args_refused",
          run_check(console_user, DA_AUTH_OP_MOUNT, removable, NULL, kDADiskMountOptionDefault,
                    mount_args, 1, 0) == kDAReturnNotPermitted);

    check("console_unmount_removable",
          run_check(console_user, DA_AUTH_OP_UNMOUNT, removable, NULL, kDADiskUnmountOptionDefault,
                    NULL, 0, 0) == kDAReturnSuccess);
    check("console_unmount_whole_removable",
          run_check(console_user, DA_AUTH_OP_UNMOUNT, removable, NULL, kDADiskUnmountOptionWhole,
                    NULL, 0, 0) == kDAReturnSuccess);
    check("console_unmount_force_refused",
          run_check(console_user, DA_AUTH_OP_UNMOUNT, removable, NULL, kDADiskUnmountOptionForce,
                    NULL, 0, 0) == kDAReturnNotPermitted);
    check("console_unmount_internal_refused",
          run_check(console_user, DA_AUTH_OP_UNMOUNT, internal, NULL, kDADiskUnmountOptionDefault,
                    NULL, 0, 0) == kDAReturnNotPermitted);
    check("console_eject_removable",
          run_check(console_user, DA_AUTH_OP_EJECT, removable, NULL, kDADiskEjectOptionDefault,
                    NULL, 0, 0) == kDAReturnSuccess);
    check("console_eject_internal_refused",
          run_check(console_user, DA_AUTH_OP_EJECT, internal, NULL, kDADiskEjectOptionDefault, NULL,
                    0, 0) == kDAReturnNotPermitted);

    /* Another logged-in user or a disk mounted by another user needs admin. */
    check("other_user_mount_refused",
          run_check(other_user, DA_AUTH_OP_MOUNT, removable, NULL, kDADiskMountOptionDefault, NULL,
                    0, 0) == kDAReturnNotPermitted);
    check("other_user_unmount_refused",
          run_check(other_user, DA_AUTH_OP_UNMOUNT, removable, NULL, kDADiskUnmountOptionDefault,
                    NULL, 0, 0) == kDAReturnNotPermitted);
    check("other_user_eject_refused",
          run_check(other_user, DA_AUTH_OP_EJECT, removable, NULL, kDADiskEjectOptionDefault, NULL,
                    0, 0) == kDAReturnNotPermitted);
    check("other_users_disk_refused",
          run_check(console_user, DA_AUTH_OP_UNMOUNT, removable, NULL, kDADiskUnmountOptionDefault,
                    NULL, 0, 777) == kDAReturnNotPermitted);

    /* Administrators can manage internal disks, paths and options. */
    check("admin_mount_internal_custom",
          run_check(admin, DA_AUTH_OP_MOUNT, internal, "/tmp/custom", kDADiskMountOptionWhole,
                    mount_args, 1, 777) == kDAReturnSuccess);
    check("admin_unmount_force",
          run_check(admin, DA_AUTH_OP_UNMOUNT, internal, NULL, kDADiskUnmountOptionForce, NULL, 0,
                    0) == kDAReturnSuccess);
    check("admin_eject_internal",
          run_check(admin, DA_AUTH_OP_EJECT, internal, NULL, kDADiskEjectOptionDefault, NULL, 0,
                    0) == kDAReturnSuccess);

    CFRelease(removable);
    CFRelease(internal);
    printf("da_auth_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
