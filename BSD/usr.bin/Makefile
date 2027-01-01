MK_TESTS = no
CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

# W3 userland sprint: explicit core set (no ssh/curl/sudo/fetch: networking
# and crypto are not ready).  Everything here builds against the sysroot
# Libsystem with no -undefined dynamic_lookup.
# X1 userland round 2: text/file tools ported from Apple open source
# (text_cmds/file_cmds/awk), with BSD-3-Clause/Lucent license headers retained.
# Y4 userland round 3: md5/shasum (CommonCrypto) and sort (libmd shim onto
# CommonCrypto) enabled; Apple uses CommonCrypto for all three.
# A9 sprint 6: logger/notifyutil promoted to real BSD leaf Makefiles (Z5
# request) so `bmake world` builds and installs them; bsdtar is /usr/bin/tar;
# man/mandoc render the tools' man pages.
SUBDIR = apptrace awk basename bsdtar cmp codesign comm cut dirname ditto du env false find fold fs_usage grep head \
         diff hexdump id install join killall latency log logger lsbom man md5 mkbom mkfifo nc nice nl notifyutil paste \
         patch pkgbuild powermetrics printenv printf productbuild rev sc_usage security sed shasum sort spindump split stat strings su sudo sw_vers \
         sysdiagnose tail tee time touch tr true uname uniq wc which xargs xattr xxd yes
# mandoc is a compiled leaf; keep it separate from the SCRIPTS-only man leaf.
SUBDIR += mandoc

.include <bsd.subdir.mk>
