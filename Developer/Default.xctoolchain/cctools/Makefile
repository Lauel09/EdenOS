CFLAGS += -D__APPLE_CPP__ -D__LITTLE_ENDIAN__
.export CFLAGS

SUBDIR = libmacho libstuff misc man
# ld64 needs Darwin system headers, so Linux hosts link with lld instead
# (llvm/Makefile installs it under the ld64 name).
.if "${.MAKE.OS}" != "Linux"
SUBDIR += ld64
.endif

.include <bsd.subdir.mk>
