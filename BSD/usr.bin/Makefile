MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

# W3 userland sprint: explicit core set (no ssh/curl/sudo/fetch: networking
# and crypto are not ready).  Everything here builds against the sysroot
# Libsystem with no -undefined dynamic_lookup.
# sort is deferred: FreeBSD sort needs <md5.h>/libmd, absent from the SDK
# (Apple sort uses CommonCrypto).  See Docs/handoff/W3.md.
SUBDIR = basename cut dirname env false find grep head hexdump id killall \
         printenv printf sed sw_vers tail tee time touch true uname which \
         xargs yes

.include <bsd.subdir.mk>
