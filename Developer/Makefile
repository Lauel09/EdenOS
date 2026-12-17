# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - Developer Toolchain
# ------------------------------------------------------------------------

HOST_CC ?= /usr/bin/cc
HOST_CXX ?= /usr/bin/c++
HOST_AR ?= /usr/bin/ar
.export HOST_CC HOST_AR HOST_CXX

SUBDIR = EdenOS.platform
.if ${MK_TOOLCHAIN:Uyes} == "yes"
SUBDIR += Default.xctoolchain
.endif
SUBDIR += EdenOS.sdk

.include <bsd.subdir.mk>
