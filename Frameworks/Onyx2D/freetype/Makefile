.include <src.opts.mk>

SUBDIR =
MK_WERROR=no
_FT_ARCH = ${TARGET_ARCH:Uarm64}
CFLAGS+= -arch ${_FT_ARCH} -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	-B${TOOLS} -fuse-ld=${LD} -I${ROOT_SOURCE_DIR}/Libraries/zlib \
	-I${ROOT_SOURCE_DIR}/BSD/lib/libpng -I${.OBJDIR:H}/png

all: libfreetype.a
libfreetype.a:
	cmake -S ${.CURDIR} -B ${.OBJDIR} -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_OSX_ARCHITECTURES=${_FT_ARCH} \
		-DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
		-DCMAKE_C_FLAGS="${CFLAGS}" \
		-DCMAKE_C_COMPILER=${CC} \
		-DCMAKE_CXX_COMPILER=${CXX} \
		-DCMAKE_SYSTEM_NAME=Darwin \
		-DCMAKE_SYSROOT=${EDEN_SDKROOT} \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=/usr \
		-DBUILD_SHARED_LIBS=OFF \
		-DFT_DISABLE_BZIP2=TRUE \
		-DFT_DISABLE_HARFBUZZ=TRUE \
		-DFT_DISABLE_BROTLI=TRUE \
		-DSKIP_INSTALL_ALL=TRUE \
		-DZLIB_FOUND=TRUE -DPNG_FOUND=TRUE \
		-DZLIB_INCLUDE_DIR="${ROOT_SOURCE_DIR}/Libraries/zlib" \
		-DZLIB_LIBRARY="${EDEN_SDKROOT}/usr/lib/libz.tbd" \
		-DPNG_LIBRARY="${.OBJDIR:H}/png/libpng.a" \
		-DPNG_LIBRARY_RELEASE="${.OBJDIR:H}/png/libpng.a" \
		-DPNG_PNG_INCLUDE_DIR="${ROOT_SOURCE_DIR}/BSD/lib/libpng"
	env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL cmake --build ${.OBJDIR} -j 8

install:
includes:
clean:

.include <bsd.lib.mk>

