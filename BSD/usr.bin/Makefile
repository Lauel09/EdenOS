MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

SUBDIR = apply basename chown chpass chroot comm cut date dirname env false find getopt grep 
SUBDIR += head kill killall login mktemp patch pfetch printf sed sw_vers 
SUBDIR += tail tee time touch true uname users whereis which who xargs yes
#SUBDIR += fetch id sort

.include <bsd.subdir.mk>
