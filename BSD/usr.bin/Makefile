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
# X1 userland round 2: text/file tools ported from Apple open source
# (text_cmds/file_cmds/awk), with BSD-3-Clause/Lucent license headers retained.
SUBDIR = awk basename comm cut dirname du env false find fold grep head \
         hexdump id join killall mkfifo nl paste printenv printf rev sed \
         split stat sw_vers tail tee time touch tr true uname uniq wc which \
         xargs yes

.include <bsd.subdir.mk>
