/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Caller authorization policy for diskarbitrationd requests. */

#include "da_auth.h"

#include <DiskArbitration/DiskArbitration.h>

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

static void set_msg(char *msg, size_t msg_size, const char *text) {
    if (msg && msg_size > 0) {
        snprintf(msg, msg_size, "%s", text);
    }
}

static gid_t admin_gid(void) {
    struct group *gr = getgrnam("admin");
    return gr ? gr->gr_gid : (gid_t)-1;
}

bool da_auth_is_admin(uid_t uid, gid_t gid) {
    if (uid == 0) {
        return true;
    }
    gid_t agid = admin_gid();
    if (agid == (gid_t)-1) {
        return false;
    }
    if (gid == agid) {
        return true;
    }
    struct passwd *pw = getpwuid(uid);
    if (!pw || !pw->pw_name) {
        return false;
    }
    int groups[256];
    int ngroups = (int)(sizeof(groups) / sizeof(groups[0]));
    if (getgrouplist(pw->pw_name, (int)pw->pw_gid, groups, &ngroups) < 0) {
        ngroups = (int)(sizeof(groups) / sizeof(groups[0]));
    }
    for (int i = 0; i < ngroups; i++) {
        if (groups[i] == (int)agid) {
            return true;
        }
    }
    return false;
}

uid_t da_auth_console_uid_from_path(const char *path) {
    if (!path || path[0] != '/') {
        return (uid_t)-1;
    }
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        return (uid_t)-1;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != 0) {
        close(fd);
        return (uid_t)-1;
    }
    FILE *f = fdopen(fd, "r");
    if (!f) {
        close(fd);
        return (uid_t)-1;
    }
    char line[512];
    uid_t result = (uid_t)-1;
    if (fgets(line, sizeof(line), f) != NULL) {
        char *u = strstr(line, "user=");
        if (u) {
            u += 5;
            char *end = strpbrk(u, " \t\r\n");
            if (end) {
                *end = '\0';
            }
            if (u[0] != '\0' && strcmp(u, "root") != 0) {
                struct passwd *pw = getpwnam(u);
                if (pw) {
                    result = pw->pw_uid;
                }
            }
        }
    }
    fclose(f);
    return result;
}

uid_t da_auth_console_uid(void) {
    return da_auth_console_uid_from_path("/var/run/loginwindow.ready");
}

bool da_auth_peer_from_socket(int fd, da_auth_peer_t *out_peer) {
    if (!out_peer) {
        return false;
    }
    memset(out_peer, 0, sizeof(*out_peer));
    uid_t uid = (uid_t)-1;
    gid_t gid = (gid_t)-1;
    if (getpeereid(fd, &uid, &gid) != 0) {
        return false;
    }
    out_peer->uid = uid;
    out_peer->gid = gid;
    out_peer->is_admin = da_auth_is_admin(uid, gid);
    uid_t console = da_auth_console_uid();
    out_peer->is_console_user = (console != (uid_t)-1 && console == uid);
    return true;
}

static bool disk_is_removable(CFDictionaryRef desc) {
    if (!desc || CFGetTypeID(desc) != CFDictionaryGetTypeID()) {
        return false;
    }
    CFTypeRef removable = CFDictionaryGetValue(desc, kDADiskDescriptionMediaRemovableKey);
    CFTypeRef ejectable = CFDictionaryGetValue(desc, kDADiskDescriptionMediaEjectableKey);
    return removable == kCFBooleanTrue || ejectable == kCFBooleanTrue;
}

int32_t da_auth_check_operation(const da_auth_peer_t *peer, da_auth_op_t op, CFDictionaryRef desc,
                                const char *mount_path, uint32_t options, const char *const *args,
                                size_t num_args, uid_t disk_owner_uid, char *status_msg,
                                size_t status_msg_size) {
    if (status_msg && status_msg_size > 0) {
        status_msg[0] = '\0';
    }
    if (!peer) {
        set_msg(status_msg, status_msg_size, "Unable to verify caller");
        return kDAReturnNotPermitted;
    }
    if (peer->is_admin) {
        return kDAReturnSuccess;
    }
    if (!peer->is_console_user) {
        set_msg(status_msg, status_msg_size,
                "Only the logged-in user or an administrator can manage disks");
        return kDAReturnNotPermitted;
    }
    if (!desc) {
        set_msg(status_msg, status_msg_size, "Disk not found");
        return kDAReturnNotFound;
    }
    if (!disk_is_removable(desc)) {
        set_msg(status_msg, status_msg_size,
                "Internal disks can only be managed by an administrator");
        return kDAReturnNotPermitted;
    }
    if (disk_owner_uid != 0 && disk_owner_uid != peer->uid) {
        set_msg(status_msg, status_msg_size,
                "Disks mounted by another user can only be managed by an administrator");
        return kDAReturnNotPermitted;
    }

    switch (op) {
    case DA_AUTH_OP_MOUNT:
        if (options != kDADiskMountOptionDefault) {
            set_msg(status_msg, status_msg_size, "Mount options require an administrator");
            return kDAReturnNotPermitted;
        }
        if (num_args != 0 || (args && args[0] && args[0][0] != '\0')) {
            set_msg(status_msg, status_msg_size, "Mount options require an administrator");
            return kDAReturnNotPermitted;
        }
        if (mount_path && mount_path[0] != '\0') {
            set_msg(status_msg, status_msg_size, "Custom mount points require an administrator");
            return kDAReturnNotPermitted;
        }
        return kDAReturnSuccess;

    case DA_AUTH_OP_UNMOUNT:
        if ((options & ~(uint32_t)kDADiskUnmountOptionWhole) != 0) {
            set_msg(status_msg, status_msg_size, "Unmount options require an administrator");
            return kDAReturnNotPermitted;
        }
        return kDAReturnSuccess;

    case DA_AUTH_OP_EJECT:
        if (options != kDADiskEjectOptionDefault) {
            set_msg(status_msg, status_msg_size, "Eject options require an administrator");
            return kDAReturnNotPermitted;
        }
        return kDAReturnSuccess;

    default:
        set_msg(status_msg, status_msg_size, "Unsupported operation");
        return kDAReturnUnsupported;
    }
}
