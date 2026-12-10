MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

# W3 userland sprint: cp/dd/mv/stty remain disabled here: the FreeBSD ports
# use APIs the Apple SDK lacks (O_SEARCH, copy_file_range, mkfifoat,
# humanize_number, VERASE2, ACL_TYPE_NFS4).  See Docs/handoff/W3.md.
# Y4 userland round 3: ed (scripted POSIX editor) enabled.
SUBDIR = cat chmod date echo ed expr hostname kill launchctl ln ls mkdir \
         pkill ps pwd realpath rm rmdir rvlog sh sleep test

.include <bsd.subdir.mk>
