# C2: Apple open-source Citrus libiconv as /usr/lib/libiconv.2.dylib, with its
# i18n modules (/usr/lib/i18n) and csmapper/esdb data (/usr/share/i18n).
# The build is driven by the private-tree helper so it never runs a full
# `bmake Libraries` rebuild of the LLVM toolchain in a worktree.
MK_WERROR = no

all:
	sh ${.CURDIR}/../../tools/tests/C2-build-libiconv.sh

install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags:
	@:

.PHONY: all install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags
