/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * fuse_chan.c - /dev/fuse channel lifecycle and mount(2)/unmount(2) bridge
 * for EdenOS EdenFUSE.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <unistd.h>

#include <fuse/fuse_common.h>
#include <fuse/fuse_kernel.h>

#define FUSE_CHAN_BUFSIZE (131072u + 4096u)

struct fuse_chan {
    int    fd;
    int    minor;
    int    mounted;
    size_t bufsize;
    char   mountpoint[1024];
};

struct fuse_chan *
fuse_mount(const char *mountpoint, struct fuse_args *args)
{
    if (!mountpoint || mountpoint[0] == '\0') {
        errno = EINVAL;
        return NULL;
    }

    int fd = open("/dev/fuse", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        return NULL;
    }

    int minor_unit = -1;
    if (ioctl(fd, EDENFUSE_IOC_GET_MINOR, &minor_unit) < 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return NULL;
    }

    struct edenfuse_mount_args margs;
    memset(&margs, 0, sizeof(margs));
    margs.magic     = EDENFUSE_MOUNT_MAGIC;
    margs.fd        = fd;
    margs.minor     = minor_unit;
    margs.max_read  = 65536;
    margs.max_write = 65536;
    strlcpy(margs.fsname, "edenfuse", sizeof(margs.fsname));

    int mntflags = 0;
    if (args && args->argc > 0 && args->argv) {
        for (int i = 0; i < args->argc; i++) {
            const char *a = args->argv[i];
            if (!a) continue;
            if (strcmp(a, "-o") == 0 && i + 1 < args->argc && args->argv[i + 1]) {
                const char *opt = args->argv[++i];
                if (strstr(opt, "ro") != NULL &&
                    (strcmp(opt, "ro") == 0 || strstr(opt, ",ro") != NULL || strncmp(opt, "ro,", 3) == 0)) {
                    mntflags |= MNT_RDONLY;
                }
                const char *fsn = strstr(opt, "fsname=");
                if (fsn) {
                    fsn += 7;
                    const char *comma = strchr(fsn, ',');
                    size_t len = comma ? (size_t)(comma - fsn) : strlen(fsn);
                    if (len >= sizeof(margs.fsname)) len = sizeof(margs.fsname) - 1;
                    memcpy(margs.fsname, fsn, len);
                    margs.fsname[len] = '\0';
                }
            }
        }
    }

    if (mount("fuse", mountpoint, mntflags, &margs) < 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return NULL;
    }

    struct fuse_chan *ch = calloc(1, sizeof(*ch));
    if (!ch) {
        unmount(mountpoint, MNT_FORCE);
        close(fd);
        errno = ENOMEM;
        return NULL;
    }

    ch->fd = fd;
    ch->minor = minor_unit;
    ch->mounted = 1;
    ch->bufsize = FUSE_CHAN_BUFSIZE;
    strlcpy(ch->mountpoint, mountpoint, sizeof(ch->mountpoint));
    return ch;
}

void
fuse_unmount(const char *mountpoint, struct fuse_chan *ch)
{
    const char *mp = mountpoint;
    if (ch) {
        if ((!mp || mp[0] == '\0') && ch->mountpoint[0] != '\0') {
            mp = ch->mountpoint;
        }
        if (ch->fd >= 0) {
            close(ch->fd);
            ch->fd = -1;
        }
        if (ch->mounted && mp && mp[0] != '\0') {
            (void)unmount(mp, 0);
            ch->mounted = 0;
        }
        free(ch);
    } else if (mp && mp[0] != '\0') {
        (void)unmount(mp, 0);
    }
}

int
fuse_chan_fd(struct fuse_chan *ch)
{
    return ch ? ch->fd : -1;
}

size_t
fuse_chan_bufsize(struct fuse_chan *ch)
{
    return ch ? ch->bufsize : FUSE_CHAN_BUFSIZE;
}

int
fuse_version(void)
{
    return FUSE_VERSION;
}

int
fuse_daemonize(int foreground)
{
    if (foreground) {
        return 0;
    }
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid > 0) {
        _exit(0);
    }
    if (setsid() < 0) {
        return -1;
    }
    (void)chdir("/");
    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
        dup2(devnull, STDIN_FILENO);
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        if (devnull > STDERR_FILENO) close(devnull);
    }
    return 0;
}
