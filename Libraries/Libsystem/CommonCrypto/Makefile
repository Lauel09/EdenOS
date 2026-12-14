# Build Apple's CommonCrypto dylib at its install path, on top of the
# corecrypto digest API in libSystem (corecrypto_stubs.c).  The digest bridge
# is ravyn-original glue (X4CommonDigest.c) implementing Apple's public ABI.
#
# Apple: MacOSX.sdk/usr/lib/system/libcommonCrypto.tbd -> install-name
#        /usr/lib/system/libcommonCrypto.dylib, re-exported by libSystem.B.
MK_WERROR = no
LIB = commonCrypto
SRCS = X4CommonDigest.c Z7CommonCorecrypto.c C10CommonCrypto.c D3GCM.c D3CAST.c D3BLOWFISH.c D3SPI.c D3KDF.c D4BN.c D3RSA.c D4EC.c D4BNapi.c D4DH.c B14ccder.c B14shims.c C71CommonCrypto.c C71CommonNumerics.c
# Apple's corecrypto ABI headers are vendored in Kernel/Extensions; include
# them read-only to keep our struct layouts in sync with the SDK's ABI.
CFLAGS += -O2 -w -fno-common --sysroot=${RAVYN_SDKROOT} \
	-I${ROOT_SOURCE_DIR}/Kernel/Extensions/corecrypto/include \
	-mmacos-version-min=${MACOS_VERSION_MIN} -Wno-incompatible-sysroot
LDFLAGS += -fuse-ld=${LD} --sysroot=${RAVYN_SDKROOT} \
	-mmacos-version-min=${MACOS_VERSION_MIN}

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/X4CommonDigest.o: ${.CURDIR}/X4CommonDigest.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/Z7CommonCorecrypto.o: ${.CURDIR}/Z7CommonCorecrypto.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/C10CommonCrypto.o: ${.CURDIR}/C10CommonCrypto.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D3GCM.o: ${.CURDIR}/D3GCM.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D3CAST.o: ${.CURDIR}/D3CAST.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D3BLOWFISH.o: ${.CURDIR}/D3BLOWFISH.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D3SPI.o: ${.CURDIR}/D3SPI.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D3KDF.o: ${.CURDIR}/D3KDF.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D4BN.o: ${.CURDIR}/D4BN.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D3RSA.o: ${.CURDIR}/D3RSA.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D4EC.o: ${.CURDIR}/D4EC.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D4BNapi.o: ${.CURDIR}/D4BNapi.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/D4DH.o: ${.CURDIR}/D4DH.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/B14ccder.o: ${.CURDIR}/B14ccder.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/B14shims.o: ${.CURDIR}/B14shims.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/C71CommonCrypto.o: ${.CURDIR}/C71CommonCrypto.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/C71CommonNumerics.o: ${.CURDIR}/C71CommonNumerics.c
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.ALLSRC}

${.OBJDIR}/lib${LIB}.dylib: ${.OBJDIR}/X4CommonDigest.o ${.OBJDIR}/Z7CommonCorecrypto.o ${.OBJDIR}/C10CommonCrypto.o ${.OBJDIR}/D3GCM.o ${.OBJDIR}/D3CAST.o ${.OBJDIR}/D3BLOWFISH.o ${.OBJDIR}/D3SPI.o ${.OBJDIR}/D3KDF.o ${.OBJDIR}/D4BN.o ${.OBJDIR}/D3RSA.o ${.OBJDIR}/D4EC.o ${.OBJDIR}/D4BNapi.o ${.OBJDIR}/D4DH.o ${.OBJDIR}/B14ccder.o ${.OBJDIR}/B14shims.o ${.OBJDIR}/C71CommonCrypto.o ${.OBJDIR}/C71CommonNumerics.o
	${CC} -shared -dylib -umbrella System ${LDFLAGS} -o ${.TARGET} ${.ALLSRC} \
	  -Wl,-install_name,/usr/lib/system/libcommonCrypto.dylib \
	  -Wl,-current_version,60165 -Wl,-compatibility_version,1.0.0 \
	  -L${RAVYN_SDKROOT}/usr/lib/system -lSystem
	mkdir -p ${RAVYN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/system/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
