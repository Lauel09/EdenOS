# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - Darwin Base System
# ------------------------------------------------------------------------

DERIVED_DATA_DIR = ${.OBJDIR}
MK_WERROR = no
CXXLIB = ${EDEN_SDKROOT}/usr/lib/libc++.1.dylib
RTLIB = ${EDEN_SDKROOT}/usr/lib/system/libcompiler_rt.dylib
RTLIB2 = ${SYSROOT_DIR}/usr/lib/system/libcompiler_rt.dylib

# Build libdyld.dylib early: Libsystem re-exports it.  The static
# /usr/lib/dyld executable is a separate nested target and links against the
# startup archives produced by Libsystem, so schedule it after Libsystem.
SUBDIR = CrashReporterClient MiscLibs objc4 dyld Libsystem \
	openbsm/libbsm ICU zlib HarfBuzz libpcap libbom libsandbox \
	libpmenergy libpmsample libaprutil dyld/dyld \
	../CoreServices/WindowServer/mtdev \
	../CoreServices/WindowServer/libevdev \
	../CoreServices/WindowServer/libinput
# Preserve this edge when a caller opts into SUBDIR_PARALLEL.
SUBDIR_DEPEND_dyld/dyld = Libsystem
SUBDIR_DEPEND_openbsm/libbsm = Libsystem
SUBDIR_DEPEND_libsandbox = Libsystem
SUBDIR_DEPEND_libpcap = Libsystem
SUBDIR_DEPEND_libpmenergy = Libsystem
SUBDIR_DEPEND_libpmsample = Libsystem libpmenergy
SUBDIR_DEPEND_libaprutil = Libsystem
SUBDIR_DEPEND_../CoreServices/WindowServer/libinput = ../CoreServices/WindowServer/mtdev ../CoreServices/WindowServer/libevdev MiscLibs
# objc4 includes <unwind.h> and links libc++; dyld links -upward-lcompiler_rt.
all_subdir_${DIRPRFX}objc4: libunwind libcxx_dylib
all_subdir_${DIRPRFX}dyld: compiler_rt
# ICU links libc++ and compiler-rt, which the Libraries `all' target builds.
all_subdir_${DIRPRFX}ICU: libcxx_dylib compiler_rt
# CoreText links the static HarfBuzz, which is C++.
all_subdir_${DIRPRFX}HarfBuzz: libcxx_dylib
# objc4 on x86_64 sets SUPPORT_ALT_HANDLERS=1 and includes <libunwind.h>.
all_subdir_${DIRPRFX}objc4: libunwind
# dyld links -lcompiler_rt; the SDK ships no libcompiler_rt.tbd.
all_subdir_${DIRPRFX}dyld: compiler_rt

# Don't try to link Foundation or System
MK_OBJC_RUNTIME = no

all: libffi libcxx_dylib compiler_rt libiconv_c2 libxml2_c2

# C2: build libiconv and libxml2 via the archived helper scripts (moved to
# tools/tests/legacy/ in 100341b9d) with ROOT_SOURCE_DIR anchored cleanly.
libffi: Libsystem
	TARGET_ARCH=${TARGET_ARCH} ROOT_BINARY_DIR=${ROOT_BINARY_DIR} \
	  SYSROOT_DIR=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT} \
	  sh ${ROOT_SOURCE_DIR}/tools/build-libffi.sh --arch ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}

libiconv_c2: Libsystem
	sed 's|^cd .*|cd "${ROOT_SOURCE_DIR}"|' \
	  "${ROOT_SOURCE_DIR}/tools/tests/legacy/C2-build-libiconv.sh" | \
	  TARGET_ARCH=${TARGET_ARCH} ROOT_BINARY_DIR=${ROOT_BINARY_DIR} \
	  SYSROOT_DIR=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT} \
	  TOOLCHAIN=${TOOLCHAIN} bash -e

libxml2_c2: ICU zlib
	sed 's|^cd .*|cd "${ROOT_SOURCE_DIR}"|' \
	  "${ROOT_SOURCE_DIR}/tools/tests/legacy/C2-build-libxml2.sh" | \
	  TARGET_ARCH=${TARGET_ARCH} ROOT_BINARY_DIR=${ROOT_BINARY_DIR} \
	  SYSROOT_DIR=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT} \
	  TOOLCHAIN=${TOOLCHAIN} bash -e

# ------------------------------------------------------------------------
#                  LLVM BUILTINS AND RUNTIME
# ------------------------------------------------------------------------

RUNTIME_FLAGS = "--sysroot=${EDEN_SDKROOT} -B${TOOLCHAIN}/usr/bin \
	-DXNU_PLATFORM_MacOSX -I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
	-Wno-incompatible-sysroot -Wno-user-defined-literals \
	-Wno-nullability-completeness -Wno-expansion-to-defined \
	-Wno-unused-command-line-argument \
	-mmacosx-version-min=10.13 -fuse-ld=${LD}"

runtime:
	DEVELOPER_DIR=${ROOT_BINARY_DIR}/Developer \
	PATH="${TOOLCHAIN}/usr/bin:${PATH}" \
	SDKROOT=${EDEN_SDKROOT} CFLAGS=${RUNTIME_FLAGS} \
	cmake -S ${DEVEL}/Default.xctoolchain/llvm/compiler-rt \
	-B ${.OBJDIR}/llvm_target/compiler-rt -Wno-dev \
	-C${DEVEL}/Default.xctoolchain/llvm/compiler-rt/cmake/caches/Apple.cmake \
	-DCMAKE_C_COMPILER=${CC} -DCMAKE_CXX_COMPILER=${CXX} \
	-DCMAKE_ASM_COMPILER=${CC} -DCMAKE_C_COMPILER_WORKS=ON \
	-DCMAKE_CXX_COMPILER_WORKS=ON -DCMAKE_SYSROOT=${EDEN_SDKROOT} \
	-DCMAKE_LINKER=${LD} -DCMAKE_SYSTEM_NAME=Darwin \
	-DCMAKE_ASM_COMPILER_TARGET=${CpuArch}-apple-darwin \
	-DCMAKE_C_COMPILER_TARGET=${CpuArch}-apple-darwin \
	-DCMAKE_CXX_COMPILER_TARGET=${CpuArch}-apple-darwin \
	-DCMAKE_C_CFLAGS_INIT=${RUNTIME_FLAGS} -DCMAKE_LIPO=${LIPO} \
	-DCMAKE_LIBTOOL=${TOOLS}/libtool \
	"-DCMAKE_SHARED_LINKER_FLAGS=-L${EDEN_SDKROOT}/usr/lib -L${EDEN_SDKROOT}/usr/lib/system" \
	-DCMAKE_INSTALL_PREFIX=${EDEN_SDKROOT}/usr \
	-DCOMPILER_RT_ENABLE_WERROR=OFF -DCOMPILER_RT_HAS_G_FLAG=ON \
	-DCMAKE_BUILD_TYPE=Release -DLLVM_TARGETS_TO_BUILD=${BuildArch} \
	-DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON -DCOMPILER_RT_OS_DIR=ravynos \
	-DCOMPILER_RT_BUILD_BUILTINS=ON -DCOMPILER_RT_BUILD_SANITIZERS=OFF \
	-DCOMPILER_RT_BUILD_PROFILE=ON -DCOMPILER_RT_BUILD_XRAY=OFF \
	-DCOMPILER_RT_BUILD_LIBFUZZER=OFF -DCOMPILER_RT_BUILD_MEMPROF=OFF \
	-DCOMPILER_RT_BUILD_ORC=OFF -DCOMPILER_RT_EXTERNALIZE_DEBUGINFO=OFF \
	-DCOMPILER_RT_HAS_ATOMIC_KEYWORD=ON -DCOMPILER_RT_EXCLUDE_ATOMIC_BUILTIN=OFF \
	-DDARWIN_macosx_CACHED_SYSROOT=${EDEN_SDKROOT} \
	-DDARWIN_macosx_OVERRIDE_SDK_VERSION=${MACOS_VERSION_MIN} \
	-DDARWIN_osx_SYSROOT=${EDEN_SDKROOT} \
	-DDARWIN_osx_ARCHS=${TARGET_ARCH} \
	-DDARWIN_osx_BUILTIN_ARCHS=${TARGET_ARCH}
	env MAKEFLAGS="" .MAKEFLAGS="" \
		${GMAKE} -C${.OBJDIR}/llvm_target/compiler-rt -j${.MAKE.JOBS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${EDEN_SDKROOT}/usr/local/lib/kernel
	cp -f ${.OBJDIR}/llvm_target/compiler-rt/lib/ravynos/libclang_rt.osx.a \
	  ${EDEN_SDKROOT}/usr/lib/
	cp -f ${.OBJDIR}/llvm_target/compiler-rt/lib/ravynos/libclang_rt.cc_kext.a \
	  ${EDEN_SDKROOT}/usr/local/lib/kernel/libcc_kext.a


# ------------------------------------------------------------------------
#                           LIBUNWIND
# ------------------------------------------------------------------------
LIBUNWIND_FLAGS = -target ${CpuArch}-apple-darwin -isysroot${EDEN_SDKROOT} \
	-DXNU_PLATFORM_MacOSX -I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd -fuse-ld=${LD} \
	-I${EDEN_SDKROOT}/usr/include/c++/v1 \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
	-Wno-incompatible-sysroot -Wno-user-defined-literals \
	-Wno-nullability-completeness -Wno-expansion-to-defined \
	-mmacosx-version-min=${MACOS_VERSION_MIN}
Clang_DIR = ${ROOT_BINARY_DIR}${DEVEL}/Default.xctoolchain/llvm_host/lib/cmake/clang
LLVM_DIR = ${ROOT_BINARY_DIR}${DEVEL}/Default.xctoolchain/llvm_host/lib/cmake/llvm

libunwind: runtime
	DEVELOPER_DIR=${ROOT_BINARY_DIR}/Developer \
	PATH="${TOOLCHAIN}/usr/bin:${PATH}" \
	SDKROOT=${EDEN_SDKROOT} \
	cmake -S ${DEVEL}/Default.xctoolchain/llvm/runtimes \
	-B ${.OBJDIR}/llvm_target/libunwind -Wno-dev \
        -DCMAKE_C_FLAGS="${LIBUNWIND_FLAGS}" \
	-DCMAKE_CXX_FLAGS="${LIBUNWIND_FLAGS}" \
	-DCMAKE_SYSTEM_NAME=Generic -DCMAKE_ASM_FLAGS="${LIBUNWIND_FLAGS}" \
	-DCMAKE_C_COMPILER=${CC} -DCMAKE_CXX_COMPILER=${CXX} \
	-DCMAKE_C_COMPILER_WORKS=ON -DCMAKE_CXX_COMPILER_WORKS=ON \
	-DCMAKE_LINKER=${LD} -DCMAKE_ASM_COMPILER=${CC} \
	-DCMAKE_INSTALL_PREFIX=${EDEN_SDKROOT}/usr -DCMAKE_BUILD_TYPE=Release \
	"-DCMAKE_SHARED_LINKER_FLAGS=-L${EDEN_SDKROOT}/usr/lib/system" \
	-DLLVM_ENABLE_LTO=OFF -DLLVM_INCLUDE_TESTS=OFF \
	-DLLVM_ENABLE_WARNINGS=OFF \
	-DLLVM_ENABLE_RUNTIMES=libunwind \
	-DLIBUNWIND_USE_COMPILER_RT=ON -DLIBUNWIND_INCLUDE_DOCS=OFF \
	-DLIBUNWIND_INCLUDE_TESTS=OFF -DLIBUNWIND_USE_FRAME_HEADER_CACHE=OFF \
	-DLIBUNWIND_REMEMBER_HEAP_ALLOC=OFF \
	-DLIBUNWIND_ENABLE_SHARED=OFF -DLIBUNWIND_WEAK_PTHREAD_LIB=ON \
	-DLIBUNWIND_LIBCXX_PATH=${DEVEL}/Default.xctoolchain/llvm/libcxx
	env MAKEFLAGS="" .MAKEFLAGS="" \
		${GMAKE} -C${.OBJDIR}/llvm_target/libunwind -j${.MAKE.JOBS}
	cp -f ${.OBJDIR}/llvm_target/libunwind/lib/libunwind.a \
		${EDEN_SDKROOT}/usr/lib/
	cp -f ${DEVEL}/Default.xctoolchain/llvm/libunwind/include/unwind.h \
		${DEVEL}/Default.xctoolchain/llvm/libunwind/include/libunwind.h \
		${DEVEL}/Default.xctoolchain/llvm/libunwind/include/unwind_itanium.h \
		${DEVEL}/Default.xctoolchain/llvm/libunwind/include/__libunwind_config.h \
		${EDEN_SDKROOT}/usr/include/


# ------------------------------------------------------------------------
#                             LIBC++
# ------------------------------------------------------------------------

# The SDK's installed c++/v1 headers must not join the search path when
# libcxx itself is rebuilt: clang inserts <sysroot>/usr/include/c++/v1
# after its resource headers, so wrapper include_next chains dead-end
# there (objdir wrapper -> resource stdint.h -> SDK c++/v1 wrapper ->
# nothing; size_t/uint64_t/ldiv_t undefined in cxxabi.h; host probes
# lane A3 arm64, X1 x86_64). It only bites when libcxx is rebuilt with
# the SDK already populated (incremental builds skip it). The recipe
# sets SDKROOT only for the cmake process; the gmake/clang children do
# not inherit it and clang falls back to the host SDK via xcrun, which
# dead-ends the same chains (X1 probe: identical command fails without
# SDKROOT, passes with it). The objdir-generated c++/v1 headers are
# used anyway: drop the SDK dir for arm64 (lane A3); for the other
# arches, whose SDK is long-lived and populated, pass -nostdinc++ and
# an explicit -isysroot (X1 host probe: full libcxxabi TU passes).
LIBCXX_SDK_CXX = -nostdinc++ -isysroot${EDEN_SDKROOT}

LIBCXX_FLAGS = --target=${CpuArch}-apple-darwin \
    -Wno-macro-redefined ${LIBCXX_SDK_CXX} -std=c++23 \
    -I${EDEN_SDKROOT}/usr/local/include -I${EDEN_SDKROOT}/usr/include \
    -DCRT_HAS_128BIT -fuse-ld=${LD} -Wno-unused-command-line-argument \
    -Wno-incompatible-sysroot -Wno-user-defined-literals \
    -Wno-nullability-completeness -Wno-expansion-to-defined

# The SDK headers (notably CrashReporterClient.h) live behind --sysroot, and
# CMake's own scanner misses some __has_include() branches.  Use clang's -MD
# dependency files so a header change recompiles the libc++ objects that use it.
libcxx: libunwind
	PATH="${TOOLCHAIN}/usr/bin:${PATH}" \
	DEVELOPER_DIR=${ROOT_BINARY_DIR}/Developer \
	SDKROOT=${EDEN_SDKROOT} \
	cmake -S ${DEVEL}/Default.xctoolchain/llvm/runtimes \
	-B ${.OBJDIR}/llvm_target/libcxx -Wno-dev \
        -DCMAKE_C_FLAGS="${LIBCXX_FLAGS}" \
        -DCMAKE_CXX_FLAGS="${LIBCXX_FLAGS}" \
        -DCMAKE_OSX_SYSROOT=${EDEN_SDKROOT} -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_C_COMPILER=${CC} -DCMAKE_CXX_COMPILER=${CXX} \
        -DCMAKE_C_COMPILER_WORKS=ON -DCMAKE_CXX_COMPILER_WORKS=ON \
        -DCMAKE_LINKER=${LD} -DCMAKE_ASM_COMPILER=${CC} \
        -DCMAKE_LIBTOOL=${TOOLS}/libtool \
        -DCMAKE_LINK_DEPENDS_USE_LINKER=OFF \
        -DCMAKE_INSTALL_PREFIX=${EDEN_SDKROOT}/usr -DCMAKE_BUILD_TYPE=Release \
        "-DCMAKE_SHARED_LINKER_FLAGS=-nodefaultlibs -Wl,-install_name,/usr/lib/libc++.1.dylib -L${EDEN_SDKROOT}/usr/lib -L${ROOT_BINARY_DIR}/Libraries/llvm_target/libunwind/lib -lunwind -lSystem" \
        -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
	-DCMAKE_DEPENDS_USE_COMPILER=ON \
        -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=OFF \
        -DLLVM_ENABLE_LIBCXX=ON \
        -DLLVM_ENABLE_LTO=OFF -DLLVM_BUILD_DOCS=OFF -DLLVM_INCLUDE_TESTS=OFF \
        -DLLVM_ENABLE_WARNINGS=OFF \
        -DLLVM_ENABLE_RUNTIMES="libcxx;libcxxabi" \
        -DLIBCXX_ENABLE_EXCEPTIONS=ON -DLIBCXX_INCLUDE_TESTS=OFF \
        -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
	-DLIBCXX_USE_COMPILER_RT=ON -DLIBCXX_ENABLE_SHARED=OFF \
        -DLIBCXX_INCLUDE_DOCS=OFF -DLIBCXX_HAS_PTHREAD_API=ON \
        -DLIBCXX_HAS_ATOMIC_LIB=OFF \
	-DLIBCXXABI_USE_LLVM_UNWINDER=OFF \
	-DLIBCXXABI_HAS_PTHREAD_API=ON -DLIBCXXABI_USE_COMPILER_RT=OFF \
	-DLIBCXXABI_INCLUDE_TESTS=OFF -DLIBCXXABI_ENABLE_SHARED=OFF \
        -DLIBCXXABI_SILENT_TERMINATE=ON \
	&& \
	env MAKEFLAGS="" .MAKEFLAGS="" MACOSX_DEPLOYMENT_TARGET="" SDKROOT=${EDEN_SDKROOT} \
		${GMAKE} -C${.OBJDIR}/llvm_target/libcxx -j${.MAKE.JOBS}
	cp -fv ${.OBJDIR}/llvm_target/libcxx/lib/libc++.a \
		${.OBJDIR}/llvm_target/libcxx/lib/libc++abi.a \
		${.OBJDIR}/llvm_target/libcxx/lib/libc++experimental.a \
		${EDEN_SDKROOT}/usr/lib/

RTOBJ = ${.OBJDIR}/llvm_target/compiler-rt/lib/ravynos/libclang_rt.osx.a
# libcompiler_rt.dylib is the complete in-tree implementation
# (Libsystem/libcompiler_rt/builtins.c): compiler-rt compiles its Darwin
# builtins hidden, so a force_load of the archive exports nothing.
RTSRC = ${.CURDIR}/Libsystem/libcompiler_rt/builtins.c
compiler_rt: runtime libunwind libcxx
	@echo compiler_rt dependencies built
	mkdir -p ${RTLIB:H} ${RTOBJ:H} ${RTLIB2:H}
	@echo after mkdir, making compiler_rt dylib
	${CC} -o ${.OBJDIR}/libcompiler_rt.dylib -fuse-ld=${LD} \
	  --sysroot=${EDEN_SDKROOT} -shared -umbrella System \
	  -mmacosx-version-min=${MACOS_VERSION_MIN} \
	  -Wl,-install_name,/usr/lib/system/libcompiler_rt.dylib \
	  -Wl,-current_version,103.3 -Wl,-compatibility_version,1.0.0 \
	  ${RTSRC} \
	  -L${EDEN_SDKROOT}/usr/lib -lSystem -lunwind
	@echo after making dylib, copying to SDK
	cp -f ${.OBJDIR}/libcompiler_rt.dylib ${RTLIB}
	cp -f ${.OBJDIR}/libcompiler_rt.dylib ${RTLIB2}

# libSystem.B re-exports libcompiler_rt and libc++, so those must exist before
# the Libsystem subtree links its umbrella dylib.  The individual libsystem_*
# sub-libraries compiler_rt used to link are built by that subtree and are not
# available yet; the libSystem TBD carries the same symbols.
Libsystem all_subdir_${DIRPRFX}Libsystem: compiler_rt libcxx

# We want a combined libc++ and libc++abi as our dylib. It needs libSystem
# for _dlopen and _dlsym. We do not link directly to libdyld.
# Stage into SYSROOT_DIR as well as the SDK: boot symaudit requires
# /usr/lib/libc++.1.dylib in the sysroot (cf. compiler_rt RTLIB2 above).

# Apple current_version from the host SDK libc++.tbd (macOS 26 SDK);
# compatibility_version stays 1.0.0 as in the .tbd.
LIBCXX_CURRENT_VERSION = 2000.67
CXXOBJ = ${.OBJDIR}/llvm_target/libcxx/lib/libc++.a
CXXABIOBJ = ${.OBJDIR}/llvm_target/libcxx/lib/libc++abi.a
CXXABIDYLIB = ${.OBJDIR}/libc++abi.dylib
# libc++abi's abort_message and libc++'s verbose_abort reference
# CRSetCrashLogMessage.  Its CMake looks for libCrashReporterClient.a under
# <sysroot>/usr/local/lib, which this tree does not populate.  Link the .a
# directly: the .dylib is a System umbrella re-export, and ld refuses a direct
# link to it ("cannot link directly with ...libCrashReporterClient.dylib").
# compiler_rt first: this link uses -lSystem, and libSystem re-exports
# libcompiler_rt.dylib, which compiler_rt is still copying into the SDK when
# both run in parallel (ld: 'file too small (length=0)').
# Host structure (dyld_info -dependents on the macOS host): libc++.1.dylib
# loads /usr/lib/libc++abi.dylib, which loads only libSystem.B.dylib, and
# libc++ re-exports the ABI symbols through libc++ (vendored libcxx
# src/CMakeLists.txt links libcxx-abi-shared PUBLIC and applies
# libc++abi.exp/libc++unexp.exp/notweak.exp/weak.exp).  Mirror that: build
# libc++abi.dylib separately and link it (not force-loaded) into libc++.
libcxxabi_dylib: libcxx CrashReporterClient compiler_rt
	mkdir -p ${CXXLIB:H} ${SYSROOT_DIR}/usr/lib ${CXXABIOBJ:H}
	rm -f ${CXXABIDYLIB}
	${CXX} -std=c++17 -O2 -c ${.CURDIR}/C15-typed-new-delete.cpp -o ${.OBJDIR}/C15-typed-new-delete.o --sysroot=${EDEN_SDKROOT} -mmacosx-version-min=${MACOS_VERSION_MIN}
	${CC} -o ${CXXABIDYLIB} -dylib -shared \
	  -mmacos-version-min=${MACOS_VERSION_MIN} \
	  -fuse-ld=${LD} --sysroot=${EDEN_SDKROOT} \
	  -Wl,-install_name,/usr/lib/libc++abi.dylib \
	  -Wl,-compatibility_version,1.0.0 \
	  -Wl,-current_version,${LIBCXX_CURRENT_VERSION} \
	  -Wl,-force_load,${CXXABIOBJ} \
	  ${.OBJDIR}/C15-typed-new-delete.o ${RTOBJ} -L${EDEN_SDKROOT}/usr/lib \
	  ${EDEN_SDKROOT}/usr/lib/system/libCrashReporterClient.a \
	  -lSystem #2>&1 | grep -v "addend too large"
	cp -f ${CXXABIDYLIB} ${CXXLIB:H}/libc++abi.dylib
	cp -f ${CXXABIDYLIB} ${SYSROOT_DIR}/usr/lib/

libcxx_dylib: libcxxabi_dylib libcxx CrashReporterClient compiler_rt
	mkdir -p ${CXXLIB:H} ${SYSROOT_DIR}/usr/lib ${CXXOBJ:H}
	rm -f ${.OBJDIR}/libc++.1.dylib
	${CXX} -std=c++17 -O2 -c ${.CURDIR}/C15-fromchars.cpp -o ${.OBJDIR}/C15-fromchars.o --sysroot=${EDEN_SDKROOT} -mmacosx-version-min=${MACOS_VERSION_MIN}
	grep -v '^__ZTSNSt3__1' ${DEVEL}/Default.xctoolchain/llvm/libcxx/lib/libc++unexp.exp > ${.OBJDIR}/libc++unexp-c15.exp
	nm ${CXXOBJ} 2>/dev/null | grep -oE '__ZTSNSt3__1[0-9][0-9]+_[A-Za-z0-9_]*' | sort -u > ${.OBJDIR}/zts-all-c15.txt || true
	while read s; do grep -qx "$$s" ${.CURDIR}/libcxx-zts-keep.exp || echo "$$s" >> ${.OBJDIR}/libc++unexp-c15.exp; done < ${.OBJDIR}/zts-all-c15.txt
	${CC} -o ${.OBJDIR}/libc++.1.dylib -dylib -shared \
	  -mmacos-version-min=${MACOS_VERSION_MIN} \
	  -fuse-ld=${LD} --sysroot=${EDEN_SDKROOT} \
	  -Wl,-install_name,/usr/lib/libc++.1.dylib \
	  -Wl,-compatibility_version,1.0.0 \
	  -Wl,-current_version,${LIBCXX_CURRENT_VERSION} \
	  -Wl,-force_load,${.OBJDIR}/llvm_target/libcxx/lib/libc++.a \
	  -Wl,-force_load,${.OBJDIR}/llvm_target/libcxx/lib/libc++experimental.a \
	  ${.OBJDIR}/C15-fromchars.o \
	  -Wl,-reexport_library,${CXXABIDYLIB} \
	  -Wl,-reexported_symbols_list,${DEVEL}/Default.xctoolchain/llvm/libcxx/lib/libc++abi.exp \
	  -Wl,-reexported_symbols_list,${.CURDIR}/libcxxabi-personality.exp \
	  -Wl,-reexported_symbols_list,${DEVEL}/Default.xctoolchain/llvm/libcxxabi/lib/new-delete.exp \
	  -Wl,-reexported_symbols_list,${.CURDIR}/libcxxabi-reexport.exp \
	  -Wl,-unexported_symbols_list,${.OBJDIR}/libc++unexp-c15.exp \
	  -Wl,-force_symbols_not_weak_list,${DEVEL}/Default.xctoolchain/llvm/libcxx/lib/notweak.exp \
	  -Wl,-force_symbols_weak_list,${DEVEL}/Default.xctoolchain/llvm/libcxx/lib/weak.exp \
	  ${RTOBJ} -L${EDEN_SDKROOT}/usr/lib \
	  ${EDEN_SDKROOT}/usr/lib/system/libCrashReporterClient.a \
	  -lSystem #2>&1 | grep -v "addend too large"
	cp -f ${.OBJDIR}/libc++.1.dylib ${CXXLIB}
	cp -f ${.OBJDIR}/libc++.1.dylib ${SYSROOT_DIR}/usr/lib/
	ln -sf libc++.1.dylib ${EDEN_SDKROOT}/usr/lib/libc++.dylib
	ln -sf libc++.1.dylib ${SYSROOT_DIR}/usr/lib/libc++.dylib

#add_dependencies(libdyld libsystem_malloc libsystem_c libsystem_pthread)
#add_dependencies(libSystem
#    xnu_headers libsystem_c libsystem_platform libsystem_pthread
#    libsystem_malloc libdyld libkernel libsystem_darwin
#    compiler_rt

.include <bsd.subdir.mk>
