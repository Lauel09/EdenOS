# C2: Apple open-source libxml2 2.9.13 as /usr/lib/libxml2.2.dylib.
# The build is driven by the private-tree helper so it never runs a full
# `bmake Libraries` rebuild of the LLVM toolchain in a worktree.
MK_WERROR = no

all:
	sh ${.CURDIR}/../../tools/tests/C2-build-libxml2.sh

install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags:
	@:

.PHONY: all install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags
