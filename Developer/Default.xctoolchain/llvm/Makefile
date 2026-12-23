CC := ${HOST_CC}
CXX := ${HOST_CXX}

# The toolchain shim headers must not shadow the macOS SDK while building
# LLVM, even though they stay on the global path for cctools.
CFLAGS := ${CFLAGS:N-I*Default.xctoolchain/include}
CXXFLAGS := ${CXXFLAGS:N-I*Default.xctoolchain/include}

# bmake exports its own jobserver as MAKEFLAGS="-j N -J fd,fd"; GNU make
# rejects -J outright ("invalid option -- J").  Clear the inherited flags and
# pass -j explicitly instead; gmake then starts its own jobserver for children.

# LLVM is the long pole; build it with every available core instead of
# serially.  .MAKE.JOBS carries an explicit -j from the top-level build.
.if defined(.MAKE.JOBS) && !empty(.MAKE.JOBS)
LLVM_BUILD_JOBS = ${.MAKE.JOBS}
.else
LLVM_BUILD_JOBS != (sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
.endif

all: ${TOOLS}/clang

.if "${.MAKE.OS}" != "Darwin"
CFLAGS = -UHAVE_MACH_MACH_H -UAPPLE -U__APPLE__ -UHAVE_DECL_ARC4RANDOM
CXXFLAGS = ${CFLAGS} -U_GLIBCXX_USE_CXX11_ABI -D_GLIBCXX_USE_CXX11_ABI=0
.endif

${TOOLCHAIN}/usr/lib/libLLVM.a ${TOOLCHAIN}/usr/lib/libtapi.dylib \
${TOOLS}/clang ${TOOLS}/clang++: ${TOOLCHAIN}/usr/libexec/migcom ${.CURDIR}/Makefile
	cmake -S ${.CURDIR}/llvm -B ${.OBJDIR}/../llvm_host -Wno-dev \
	-DCMAKE_BUILD_TYPE=Release \
	-C${.CURDIR}/clang/cmake/caches/Apple-stage1.cmake \
	-DCMAKE_C_COMPILER=${HOST_CC} \
	-DCMAKE_CXX_COMPILER=${HOST_CXX} \
	"-DCMAKE_C_FLAGS=${CFLAGS}" \
	"-DCMAKE_CXX_FLAGS=${CXXFLAGS}" \
	-DCMAKE_CXX_STANDARD=17 \
	-DCMAKE_CXX_STANDARD_REQUIRED=ON \
	-DCMAKE_INSTALL_PREFIX=${TOOLCHAIN}/usr \
	-DCLANG_VENDOR="Apple" \
	-DLLVM_BOOTSTRAP_DEFAULT_TARGET_TRIPLE=${CpuArch}-apple-darwin \
	-DLLVM_DEFAULT_TARGET_TRIPLE=${CpuArch}-apple-darwin \
	-DLLVM_TARGETS_TO_BUILD="X86;AArch64" \
	-DLLVM_ENABLE_LTO=OFF \
	-DLLVM_APPEND_VC_REV=OFF \
	-DLLVM_ENABLE_PROJECTS="clang;tapi;lld" \
	-DLLVM_BUILD_RUNTIMES=ON \
	-DLLVM_BOOTSTRAP_ENABLE_LIBCXX=ON \
	-DLLVM_ENABLE_LIBCXX=OFF \
	-DLLVM_ENABLE_ZLIB=FORCE_ON \
	-DLLVM_ENABLE_ZSTD=OFF \
	-DLLVM_ENABLE_LIBXML2=OFF \
	-DLLVM_ENABLE_TERMINFO=OFF \
	-DLLVM_BUILD_DOCS=OFF \
	-DLLVM_BUILD_TOOLS=OFF \
	-DLLVM_INCLUDE_TESTS=OFF \
	-DLLVM_INCLUDE_BENCHMARKS=OFF \
	-DLLVM_BUILD_EXAMPLES=OFF \
	-DLLVM_ENABLE_WARNINGS=OFF \
	-DLLVM_ENABLE_BINDINGS=OFF \
	-DLLVM_INSTALL_TOOLCHAIN_ONLY=ON \
	-DLLVM_INSTALL_BINUTILS_SYMLINKS=ON \
	-DLLVM_TOOL_LLVM_INSTALL_NAME_TOOL_BUILD=ON \
	-DCLANG_BUILD_TOOLS=ON \
	-DCLANG_BUILD_UTILS=ON \
	-DCLANG_ENABLE_STATIC_ANALYZER=OFF \
	-DCLANG_ENABLE_ARCMT=OFF \
	-DCLANG_ENABLE_FORMAT=OFF \
	-DCLANG_INCLUDE_TESTS=OFF \
	-DTAPI_INCLUDE_TESTS=OFF
	CC=${HOST_CC} CXX=${HOST_CXX} MAKEFLAGS= cmake --build ${.OBJDIR}/../llvm_host -j${LLVM_BUILD_JOBS} \
	   --target clang lld tapi dsymutil libtapi clang-resource-headers \
	   llvm-ar llvm-nm llvm-ranlib llvm-strip llvm-lipo \
	   llvm-libtool-darwin llvm-objdump llvm-otool
	cp -Rf ${.OBJDIR}/../llvm_host/bin ${TOOLCHAIN}/usr/
	cp -Rf ${.OBJDIR}/../llvm_host/lib/clang ${TOOLCHAIN}/usr/lib/
	cp -Rf ${.OBJDIR}/../llvm_host/lib/lib* ${TOOLCHAIN}/usr/lib/
.for tool in ar nm ranlib objdump libtool-darwin otool
	ln -sf llvm-${tool} ${TOOLCHAIN}/usr/bin/${tool}
.endfor
	ln -sf lld ${TOOLCHAIN}/usr/bin/ld64.lld
.if "${.MAKE.OS}" == "Linux"
	# lld picks its Mach-O driver from the name it is run as: "ld64" does,
	# "ld" would select ELF, so ld has to be a wrapper rather than a link.
	ln -sf lld ${TOOLCHAIN}/usr/bin/ld64
	rm -f ${TOOLCHAIN}/usr/bin/ld
	printf '#!/bin/sh\nexec "$$(dirname "$$0")/ld64.lld" "$$@"\n' > ${TOOLCHAIN}/usr/bin/ld
	chmod 755 ${TOOLCHAIN}/usr/bin/ld
.else
	ln -sf ld64 ${TOOLCHAIN}/usr/bin/ld
.endif
	ln -sf clang ${TOOLCHAIN}/usr/bin/cc
	ln -sf clang ${TOOLCHAIN}/usr/bin/c89
	ln -sf clang ${TOOLCHAIN}/usr/bin/c99
	ln -sf clang++ ${TOOLCHAIN}/usr/bin/c++
