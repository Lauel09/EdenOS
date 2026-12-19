/*
 * mount_virtiofs.c - Mount utility for the EdenOS VirtIO-FS / VirtIO-9P
 * shared filesystem (IOVirtIOFS.kext).
 *
 * Usage: mount_virtiofs [-o options] <tag> <mountpoint>
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <unistd.h>

#include "IOVirtIOFS.h"

static void usage(void) {
    fprintf(stderr, "usage: mount_virtiofs [-o options] <tag> <mountpoint>\n");
    exit(1);
}

static void parse_options(const char *optstr, int *mntflags) {
    char *copy = strdup(optstr);
    if (!copy) {
        perror("strdup");
        exit(1);
    }
    char *saveptr = NULL;
    for (char *tok = strtok_r(copy, ",", &saveptr);
         tok != NULL;
         tok = strtok_r(NULL, ",", &saveptr)) {
        if (strcmp(tok, "ro") == 0 || strcmp(tok, "rdonly") == 0) {
            *mntflags |= MNT_RDONLY;
        } else if (strcmp(tok, "rw") == 0) {
            *mntflags &= ~MNT_RDONLY;
        } else if (strcmp(tok, "noexec") == 0) {
            *mntflags |= MNT_NOEXEC;
        } else if (strcmp(tok, "nosuid") == 0) {
            *mntflags |= MNT_NOSUID;
        } else if (strcmp(tok, "nodev") == 0) {
            *mntflags |= MNT_NODEV;
        } else if (strcmp(tok, "sync") == 0) {
            *mntflags |= MNT_SYNCHRONOUS;
        } else if (strcmp(tok, "async") == 0) {
            *mntflags |= MNT_ASYNC;
        } else if (strcmp(tok, "noatime") == 0) {
            *mntflags |= MNT_NOATIME;
        } else if (strcmp(tok, "union") == 0) {
            *mntflags |= MNT_UNION;
        } else if (strcmp(tok, "update") == 0) {
            *mntflags |= MNT_UPDATE;
        } else {
            fprintf(stderr, "mount_virtiofs: ignoring unknown option '%s'\n", tok);
        }
    }
    free(copy);
}

int main(int argc, char **argv) {
    int mntflags = 0;
    int ch;

    while ((ch = getopt(argc, argv, "o:")) != -1) {
        switch (ch) {
        case 'o':
            parse_options(optarg, &mntflags);
            break;
        default:
            usage();
        }
    }
    argc -= optind;
    argv += optind;

    if (argc != 2) {
        usage();
    }

    const char *tag = argv[0];
    const char *mntpath = argv[1];

    if (tag[0] == '\0' || strlen(tag) >= VIRTIOFS_TAG_MAX) {
        fprintf(stderr, "mount_virtiofs: invalid tag '%s' (max %d chars)\n",
                tag, VIRTIOFS_TAG_MAX - 1);
        return 1;
    }

    char real_mnt[PATH_MAX];
    if (!realpath(mntpath, real_mnt)) {
        fprintf(stderr, "mount_virtiofs: %s: %s\n", mntpath, strerror(errno));
        return 1;
    }

    struct virtiofs_mount_args args;
    memset(&args, 0, sizeof(args));
    args.magic = VIRTIOFS_MOUNT_MAGIC;
    args.flags = (uint32_t)mntflags;
    strlcpy(args.tag, tag, sizeof(args.tag));

    if (mount("virtiofs", real_mnt, mntflags, &args) != 0) {
        fprintf(stderr, "mount_virtiofs: mount('%s' -> '%s') failed: %s\n",
                tag, real_mnt, strerror(errno));
        return 1;
    }

    return 0;
}
