# B3: real Apple libarchive (apple-oss-distributions/libarchive, BSD-2 /
# Apple copyright headers retained under contrib/libarchive/).  Builds
# /usr/lib/libarchive.2.dylib with the Apple install name and dylib versions
# (compat 9.0.0, current 9.2.0 -- verified with otool -L /usr/bin/tar on host).
#
# The compile/link recipe lives in tools/tests/B3-build.sh so it is identical
# under `bmake world` and the per-component helper.

all:
	sh ${.CURDIR}/../../../tools/tests/B3-build.sh libarchive

# world's subdir phase calls these on every SUBDIR; the build above installs
# straight into SYSROOT_DIR, so they are no-ops here.
install realinstall installdirs clean cleandir cleandepend cleanobj \
obj objlink tags:
	@:

.PHONY: all install realinstall clean
