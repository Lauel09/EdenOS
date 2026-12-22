MK_WERROR = no
LIB = icu

CFLAGS =--sysroot=${EDEN_SDKROOT} -fuse-ld=${LD} \
	-mmacos-version-min=${MACOS_VERSION_MIN}
CXXFLAGS =-std=gnu++17 --sysroot=${EDEN_SDKROOT} -fuse-ld=${LD} \
	-mmacos-version-min=${MACOS_VERSION_MIN}
LDFLAGS =--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}
# Libraries for the merged libicucore link only.  They cannot be in LDFLAGS:
# configure's compiler probes run before libicudata.dylib exists.
# arm64 (lane A3): compiler-rt's objdir is under MAKEOBJDIRPREFIX
# (../build/out/arm64-obj), not ../build, and its archive is installed
# into the (arm64) SDK; use the SDK copy there.  x86_64 path unchanged.
ICU_LINK_LIBS = -L${.OBJDIR}/target/lib -licudata -lc++ \
	${EDEN_SDKROOT}/usr/lib/libclang_rt.osx.a

# Apple ships /usr/lib/libicucore.A.dylib with unversioned symbol names, so
# build with renaming disabled to match its ABI (nm -gU must show no _78
# suffix).  Use the shipped little-endian data archive; data-packaging=library
# links it into libicudata.dylib instead of regenerating it from CLDR sources.
EXTRA_FLAGS = --prefix=/usr --localstatedir=/var --sysconfdir=/etc \
	--disable-renaming --disable-samples --disable-tests --disable-extras \
	--with-data-packaging=library

# A cross build needs host ICU tools (genrb, pkgdata, ...).  This includes a
# Darwin host whose architecture differs from the target (arm64 host building
# x86_64), not just non-Darwin hosts.
.if "${.MAKE.OS}" != "Darwin" || "${TARGET_ARCH}" != "${MACHINE}"
NEED_NATIVE_BUILD = yes
CFG_GUESS != sh ${.CURDIR}/source/config.guess
EXTRA_FLAGS += --with-cross-build=${.OBJDIR}/native \
	--host=${CpuArch}-apple-darwin --build=${CFG_GUESS}
.endif

# arm64 (lane A3): on Apple silicon the kernel kills a freshly linked
# in-place Mach-O file whose vnode still carries the stale code-signature
# blob from ld64's write (observed: target/bin/icupkg and the ICU dylibs
# SIGKILL on exec; an identical copy at a new vnode runs, and `codesign
# --force -s -` on the original also fixes it).  Retry the build after
# replacing each Mach-O file with an identical copy.  arm64-only; the
# x86_64 build never executes arm64 host tools.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
ICU_MAKE_TARGET = ok=1; for i in 1 2 3; do \
	  ${GMAKE} -C ${.OBJDIR}/target && { ok=0; break; }; \
	  find ${.OBJDIR}/target -type f \( -perm -111 -o -name '*.dylib*' \) | \
	  while read f; do \
	    file -b "$$f" | grep -q '^Mach-O' || continue; \
	    cp -p "$$f" "$$f.a3new" && mv "$$f.a3new" "$$f"; \
	  done; \
	done; exit $$ok
.else
ICU_MAKE_TARGET = ${GMAKE} -C ${.OBJDIR}/target
.endif

# Prebuilt cache: EDEN_PREBUILT_FROM_SOURCE=1 builds from source.
ICU_VERSION = 78.3
ICU_PREBUILT = BUILD_ROOT=${ROOT_BINARY_DIR}; \
	. ${ROOT_SOURCE_DIR}/tools/lib/prebuilt-cache.sh; \
	recipe=$$(prebuilt_recipe_hash @${.CURDIR} @${DEVEL}/Default.xctoolchain/llvm \
	  @${DEVEL}/Default.xctoolchain/cctools) && \
	pkg=$$(prebuilt_pkg_name icu ${ICU_VERSION} \
	  ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/} $$recipe) || exit 1

all:
	${ICU_PREBUILT}; \
	prebuilt_try_restore $$pkg ${.OBJDIR} || { \
	  ${MAKE} -C ${.CURDIR} libicucore.A.dylib && \
	  prebuilt_pack_paths $$pkg ${.OBJDIR} libicucore.A.dylib 'target/lib/libicudata*'; }
.for dir in ${EDEN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/usr/lib ${dir}/usr/include/unicode
	cp -f ${.OBJDIR}/libicucore.A.dylib ${dir}/usr/lib/
	ln -sf libicucore.A.dylib ${dir}/usr/lib/libicucore.dylib
	cp -RPf ${.OBJDIR}/target/lib/libicudata* ${dir}/usr/lib/
	cp -Rf ${.CURDIR}/source/common/unicode/. ${dir}/usr/include/unicode/
	cp -Rf ${.CURDIR}/source/i18n/unicode/. ${dir}/usr/include/unicode/
.endfor

lib${LIB}.a: ${.CURDIR}/Makefile
.if defined(NEED_NATIVE_BUILD)
	mkdir -p ${.OBJDIR}/native
	cd ${.OBJDIR}/native; CC=${HOST_CC} CXX=${HOST_CXX} \
	  ${.CURDIR}/source/configure --disable-renaming \
	  --disable-samples --disable-tests --disable-extras \
	  && MAKEFLAGS="" ${GMAKE}
.endif
	mkdir -p ${.OBJDIR}/target
	cd ${.OBJDIR}/target; unset MACOSX_DEPLOYMENT_TARGET; \
	  ICU_CROSS_BUILD=1 SDKROOT=${EDEN_SDKROOT} \
	  CFLAGS="${CFLAGS}" CXXFLAGS="${CXXFLAGS}" LDFLAGS="${LDFLAGS}" \
	  CC=${CC} CXX=${CXX} CPP="${CC} -E" LD=${LD} AR=${AR} \
	  STRIP=${STRIP} MAKEFLAGS="" \
	  ${.CURDIR}/source/runConfigureICU MacOSX ${EXTRA_FLAGS}
	unset MACOSX_DEPLOYMENT_TARGET; MAKEFLAGS=; export MAKEFLAGS; \
	  ${ICU_MAKE_TARGET}

libicucore.A.dylib: lib${LIB}.a
	${TOOLS}/install_name_tool -id /usr/lib/libicudata.dylib \
	  ${.OBJDIR}/target/lib/libicudata.dylib
	codesign -f -s - ${.OBJDIR}/target/lib/libicudata.dylib
	for f in ${.OBJDIR}/target/lib/libicudata.*.dylib; do \
	  if [ -f "$$f" ] && [ ! -L "$$f" ]; then \
	    base=$$(basename "$$f"); \
	    ${TOOLS}/install_name_tool -id "/usr/lib/$$base" "$$f"; \
	    codesign -f -s - "$$f"; \
	  fi; \
	done
	${CC} -v -o ${.TARGET} -shared -dylib -Wl,-all_load \
	  -Wl,-install_name,/usr/lib/${.TARGET} \
	  -Wl,-current_version,${ICU_VERSION} -Wl,-compatibility_version,1 \
	  $$(find ${.OBJDIR}/target/common ${.OBJDIR}/target/i18n \
	  ${.OBJDIR}/target/io -name '*.o') ${LDFLAGS} ${ICU_LINK_LIBS}
