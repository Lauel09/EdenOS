MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

# W3 userland sprint: mv remains disabled here.  See Docs/handoff/W3.md.
# C22: dd/stty enabled with Darwin API guards (capsicum, mtio/disklabel,
# O_DIRECT/FIODTYPE, VERASE2).
# C22: cp enabled with Darwin API guards in cp.c/utils.c (O_SEARCH,
# copy_file_range, mkfifoat/mknodat/chflagsat, ACL_TYPE_NFS4).
# Y4 userland round 3: ed (scripted POSIX editor) enabled.
SUBDIR = cat chmod cp date dd df echo ed expr hostname kill launchctl link ln ls mkdir \
         pax pkill ps pwd realpath rm rmdir rvlog sh sleep sync stty test unlink wait4path

.include <bsd.subdir.mk>
