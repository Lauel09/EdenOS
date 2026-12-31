# SPDX-License-Identifier: MPL-2.0
# Accelerate.framework -- Apple macOS umbrella topology:
#   Accelerate.framework/Versions/A/Accelerate (cur 4.0.0, compat 1.0.0, pure umbrella)
#     -> Frameworks/vImage.framework/Versions/A/vImage (cur 627.1.1, compat 1.0.0)
#     -> Frameworks/vecLib.framework/Versions/A/vecLib (cur 1121.0.0, compat 1.0.0, pure sub-umbrella)
#          -> libBLAS.dylib          (cur 1.0.0, compat 1.0.0, dual LP64+ILP64 OpenBLAS)
#          -> libLAPACK.dylib        (cur 1.0.0, compat 1.0.0, dual LP64+ILP64 OpenBLAS C_LAPACK)
#          -> libvDSP.dylib          (cur 1.0.0, compat 1.0.0, vDSP + PocketFFT)
#          -> libvMisc.dylib         (cur 1.0.0, compat 1.0.0, placeholder slot)
#          -> libLinearAlgebra.dylib (cur 1.0.0, compat 1.0.0, placeholder slot)
#          -> libSparse.dylib        (cur 1.0.0, compat 1.0.0, placeholder slot)
#          -> libSparseBLAS.dylib    (cur 1.0.0, compat 1.0.0, placeholder slot)
#          -> libQuadrature.dylib    (cur 1.0.0, compat 1.0.0, placeholder slot)
#          -> libBNNS.dylib          (cur 1.0.0, compat 1.0.0, placeholder slot)

FRAMEWORK = Accelerate
FMWK_VERSION = A
SLF = /System/Library/Frameworks

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
TARGET_TRIPLE = aarch64-apple-darwin
CLANG_ARCH = arm64
MATH_MEDIA_ARCH = arm64
ARCH_EXTRA_CFLAGS =
.else
TARGET_TRIPLE = x86_64-apple-darwin
CLANG_ARCH = x86_64
MATH_MEDIA_ARCH = amd64
ARCH_EXTRA_CFLAGS = -mno-avx -mno-avx2 -mno-fma
.endif

SDK_USE = ${EDEN_SDKROOT:U${SDKROOT}}
MIN_VER = ${MACOS_VERSION_MIN:U11.0}
.if defined(LD) && !empty(LD)
LD_PATH_FLAG = --ld-path=${LD}
.else
LD_PATH_FLAG =
.endif

_ACCEL_BUILD_ROOT = ${ROOT_BINARY_DIR:U${.CURDIR:H:H:H}/build}
THIRD_PARTY_MATH_MEDIA ?= ${_ACCEL_BUILD_ROOT}/third_party/math-media-${MATH_MEDIA_ARCH}
THIRD_PARTY_ACCEL_DEPS ?= ${_ACCEL_BUILD_ROOT}/third_party/accelerate-deps-${MATH_MEDIA_ARCH}
THIRD_PARTY_VIMAGE_DEPS ?= ${_ACCEL_BUILD_ROOT}/third_party/vimage-deps-${MATH_MEDIA_ARCH}
OPENBLAS_LP64  = ${THIRD_PARTY_MATH_MEDIA}/lib/libopenblas_lp64.a
OPENBLAS_ILP64 = ${THIRD_PARTY_MATH_MEDIA}/lib/libopenblas_ilp64.a
POCKETFFT_LIB  = ${THIRD_PARTY_MATH_MEDIA}/lib/libpocketfft.a
SLEEF_LIB      = ${THIRD_PARTY_ACCEL_DEPS}/lib/libsleef.a
EIGEN_INC      = ${THIRD_PARTY_ACCEL_DEPS}/include/eigen3
LIBYUV_LIB     = ${THIRD_PARTY_VIMAGE_DEPS}/lib/libyuv.a
LIBYUV_INC     = ${THIRD_PARTY_VIMAGE_DEPS}/include

.if defined(MAKEOBJDIRPREFIX) && !empty(MAKEOBJDIRPREFIX) && "${.OBJDIR}" == "${.CURDIR}"
BUILD_OUT = ${MAKEOBJDIRPREFIX}${.CURDIR}
.else
BUILD_OUT = ${.OBJDIR}
.endif

ACCEL_FW    = ${BUILD_OUT}/Accelerate.framework
ACCEL_VER   = ${ACCEL_FW}/Versions/A
SUBFWS_DIR  = ${ACCEL_VER}/Frameworks
VIMAGE_FW   = ${SUBFWS_DIR}/vImage.framework
VIMAGE_VER  = ${VIMAGE_FW}/Versions/A
VECLIB_FW   = ${SUBFWS_DIR}/vecLib.framework
VECLIB_VER  = ${VECLIB_FW}/Versions/A

ACCEL_INAME  = ${SLF}/Accelerate.framework/Versions/A/Accelerate
VIMAGE_INAME = ${SLF}/Accelerate.framework/Versions/A/Frameworks/vImage.framework/Versions/A/vImage
VECLIB_INAME = ${SLF}/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/vecLib
VECLIB_DIR_INAME = ${SLF}/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A

DYLIB_FILE_FLAGS = \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libBLAS.dylib:${VECLIB_VER}/libBLAS.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libLAPACK.dylib:${VECLIB_VER}/libLAPACK.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libvDSP.dylib:${VECLIB_VER}/libvDSP.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libvMisc.dylib:${VECLIB_VER}/libvMisc.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libLinearAlgebra.dylib:${VECLIB_VER}/libLinearAlgebra.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libSparse.dylib:${VECLIB_VER}/libSparse.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libSparseBLAS.dylib:${VECLIB_VER}/libSparseBLAS.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libQuadrature.dylib:${VECLIB_VER}/libQuadrature.dylib \
	-Wl,-dylib_file,${VECLIB_DIR_INAME}/libBNNS.dylib:${VECLIB_VER}/libBNNS.dylib \
	-Wl,-dylib_file,${VECLIB_INAME}:${VECLIB_VER}/vecLib \
	-Wl,-dylib_file,${VIMAGE_INAME}:${VIMAGE_VER}/vImage

COMMON_CFLAGS = -arch ${CLANG_ARCH} --target=${TARGET_TRIPLE} \
	--sysroot=${SDK_USE} -mmacos-version-min=${MIN_VER} \
	-O2 -fPIC -fno-common ${ARCH_EXTRA_CFLAGS} \
	-Wno-incompatible-sysroot -Wno-nullability-completeness

COMMON_CXXFLAGS = ${COMMON_CFLAGS} -std=c++17 -stdlib=libc++ \
	-isystem ${SDK_USE}/usr/include/c++/v1 \
	-fvisibility=hidden -fvisibility-inlines-hidden

COMMON_LDFLAGS = -arch ${CLANG_ARCH} --target=${TARGET_TRIPLE} \
	--sysroot=${SDK_USE} -mmacos-version-min=${MIN_VER} \
	${LD_PATH_FLAG} -Wl,-no_warn_inits \
	-L${SDK_USE}/usr/lib/system -L${SYSROOT_DIR}/usr/lib

PLACEHOLDER_LIBS = libBNNS

VIMAGE_HEADERS = vImage.h vImage_Types.h vImage_Utilities.h Alpha.h Conversion.h Convolution.h Geometry.h Histogram.h Transform.h
VIMAGE_SRCS    = vImage_buffer vImage_alpha vImage_geometry vImage_convert_yuv vImage_convolve vImage_histogram
VECLIB_HEADERS = vecLib.h lapack_version.h lapack_types.h thread_api.h cblas.h lapack.h vDSP.h vForce.h
VECLIB_LA_HEADERS = LinearAlgebra.h base.h object.h matrix.h vector.h arithmetic.h norms.h linear_systems.h splat.h
VECLIB_SPARSE_HEADERS = Sparse.h Types.h BLAS.h Solve.h
VECLIB_QUAD_HEADERS = Quadrature.h Integration.h

.PHONY: all build-accelerate fmwk-install-hook clean

all: build-accelerate .WAIT fmwk-install-hook

build-accelerate:
	mkdir -p "${BUILD_OUT}/obj" \
		"${ACCEL_VER}/Headers" "${ACCEL_VER}/Modules" "${ACCEL_VER}/Resources" \
		"${VIMAGE_VER}/Headers" "${VIMAGE_VER}/Modules" "${VIMAGE_VER}/Resources" \
		"${VECLIB_VER}/Headers/LinearAlgebra" \
		"${VECLIB_VER}/Headers/Sparse" \
		"${VECLIB_VER}/Headers/Quadrature" \
		"${VECLIB_VER}/Modules" "${VECLIB_VER}/Resources"
	# 1. Stage headers & bundle symlinks
	cp -f "${.CURDIR}/Accelerate.h" "${ACCEL_VER}/Headers/Accelerate.h"
.for h in ${VIMAGE_HEADERS}
	cp -f "${.CURDIR}/vImage/${h}" "${VIMAGE_VER}/Headers/${h}"
.endfor
.for h in ${VECLIB_HEADERS}
	cp -f "${.CURDIR}/vecLib/${h}" "${VECLIB_VER}/Headers/${h}"
.endfor
.for h in ${VECLIB_LA_HEADERS}
	cp -f "${.CURDIR}/vecLib/LinearAlgebra/${h}" "${VECLIB_VER}/Headers/LinearAlgebra/${h}"
.endfor
.for h in ${VECLIB_SPARSE_HEADERS}
	cp -f "${.CURDIR}/vecLib/Sparse/${h}" "${VECLIB_VER}/Headers/Sparse/${h}"
.endfor
.for h in ${VECLIB_QUAD_HEADERS}
	cp -f "${.CURDIR}/vecLib/Quadrature/${h}" "${VECLIB_VER}/Headers/Quadrature/${h}"
.endfor
	# Backward-compatibility forwarding headers inside Accelerate.framework/Headers
	printf '/* SPDX-License-Identifier: MPL-2.0 */\n#include <vecLib/vDSP.h>\n' > "${ACCEL_VER}/Headers/vDSP.h"
	printf '/* SPDX-License-Identifier: MPL-2.0 */\n#include <vImage/vImage.h>\n' > "${ACCEL_VER}/Headers/vImage.h"
	printf '/* SPDX-License-Identifier: MPL-2.0 */\n#include <vecLib/cblas.h>\n' > "${ACCEL_VER}/Headers/cblas.h"
	# Standard framework symlinks
	ln -sfn A "${VIMAGE_FW}/Versions/Current"
	ln -sfn Versions/Current/Headers "${VIMAGE_FW}/Headers"
	ln -sfn Versions/Current/Modules "${VIMAGE_FW}/Modules"
	ln -sfn Versions/Current/Resources "${VIMAGE_FW}/Resources"
	ln -sfn Versions/Current/vImage "${VIMAGE_FW}/vImage"
	ln -sfn A "${VECLIB_FW}/Versions/Current"
	ln -sfn Versions/Current/Headers "${VECLIB_FW}/Headers"
	ln -sfn Versions/Current/Modules "${VECLIB_FW}/Modules"
	ln -sfn Versions/Current/Resources "${VECLIB_FW}/Resources"
	ln -sfn Versions/Current/vecLib "${VECLIB_FW}/vecLib"
	ln -sfn A "${ACCEL_FW}/Versions/Current"
	ln -sfn Versions/Current/Headers "${ACCEL_FW}/Headers"
	ln -sfn Versions/Current/Modules "${ACCEL_FW}/Modules"
	ln -sfn Versions/Current/Resources "${ACCEL_FW}/Resources"
	ln -sfn Versions/Current/Frameworks "${ACCEL_FW}/Frameworks"
	ln -sfn Versions/Current/Accelerate "${ACCEL_FW}/Accelerate"
	touch "${ACCEL_VER}/Resources/Info.plist" \
		"${VIMAGE_VER}/Resources/Info.plist" \
		"${VECLIB_VER}/Resources/Info.plist"
	printf 'framework module Accelerate {\n    umbrella header "Accelerate.h"\n    export *\n    module * { export * }\n}\n' \
		> "${ACCEL_VER}/Modules/module.modulemap"
	printf 'framework module vecLib {\n    umbrella header "vecLib.h"\n    export *\n    module * { export * }\n}\n' \
		> "${VECLIB_VER}/Modules/module.modulemap"
	printf 'framework module vImage {\n    umbrella header "vImage.h"\n    export *\n    module * { export * }\n}\n' \
		> "${VIMAGE_VER}/Modules/module.modulemap"
	# 2. Compile shared empty.o for pure umbrellas & placeholder slots
	${CC} ${COMMON_CFLAGS} -c "${.CURDIR}/vecLib/empty.c" -o "${BUILD_OUT}/obj/empty.o"
	# 3. Build vImage.framework/Versions/A/vImage (cur 627.1.1, compat 1.0.0, libyuv BSD-3-Clause)
.for s in ${VIMAGE_SRCS}
	${CC} ${COMMON_CFLAGS} -F"${SUBFWS_DIR}" -I"${.CURDIR}/vImage" -I"${LIBYUV_INC}" \
		-c "${.CURDIR}/vImage/${s}.c" -o "${BUILD_OUT}/obj/${s}.o"
.endfor
	${CC} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VIMAGE_VER}/vImage" \
		"${BUILD_OUT}/obj/vImage_buffer.o" \
		"${BUILD_OUT}/obj/vImage_alpha.o" \
		"${BUILD_OUT}/obj/vImage_geometry.o" \
		"${BUILD_OUT}/obj/vImage_convert_yuv.o" \
		"${BUILD_OUT}/obj/vImage_convolve.o" \
		"${BUILD_OUT}/obj/vImage_histogram.o" \
		"${LIBYUV_LIB}" \
		-Wl,-exported_symbols_list,"${.CURDIR}/vImage/exports.txt" \
		-Wl,-install_name,"${VIMAGE_INAME}" \
		-Wl,-current_version,627.1.1 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 4. Generate BLAS & LAPACK alias tables + export lists
	python3 "${.CURDIR}/vecLib/gen_lapack_aliases.py" \
		--lp64 "${OPENBLAS_LP64}" --ilp64 "${OPENBLAS_ILP64}" \
		--arch "${CLANG_ARCH}" --mode blas \
		--out-asm "${BUILD_OUT}/obj/blas_aliases.S" \
		--out-exports "${BUILD_OUT}/obj/blas_exports.txt"
	python3 "${.CURDIR}/vecLib/gen_lapack_aliases.py" \
		--lp64 "${OPENBLAS_LP64}" --ilp64 "${OPENBLAS_ILP64}" \
		--arch "${CLANG_ARCH}" --mode lapack \
		--out-asm "${BUILD_OUT}/obj/lapack_aliases.S" \
		--out-exports "${BUILD_OUT}/obj/lapack_exports.txt"
	# 5. Build vecLib/libBLAS.dylib (cur 1.0.0, compat 1.0.0)
	${CC} ${COMMON_CFLAGS} -c "${.CURDIR}/vecLib/libBLAS/apple_blas_shims.c" \
		-o "${BUILD_OUT}/obj/apple_blas_shims.o"
	${CC} ${COMMON_CFLAGS} -c "${BUILD_OUT}/obj/blas_aliases.S" \
		-o "${BUILD_OUT}/obj/blas_aliases.o"
	${CC} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/libBLAS.dylib" \
		"${BUILD_OUT}/obj/apple_blas_shims.o" \
		"${BUILD_OUT}/obj/blas_aliases.o" \
		"${OPENBLAS_LP64}" "${OPENBLAS_ILP64}" \
		-Wl,-exported_symbols_list,"${BUILD_OUT}/obj/blas_exports.txt" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libBLAS.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 6. Build vecLib/libLAPACK.dylib (cur 1.0.0, compat 1.0.0)
	${CC} ${COMMON_CFLAGS} -c "${BUILD_OUT}/obj/lapack_aliases.S" \
		-o "${BUILD_OUT}/obj/lapack_aliases.o"
	${CC} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/libLAPACK.dylib" \
		"${BUILD_OUT}/obj/lapack_aliases.o" \
		"${VECLIB_VER}/libBLAS.dylib" \
		"${OPENBLAS_LP64}" "${OPENBLAS_ILP64}" \
		-Wl,-exported_symbols_list,"${BUILD_OUT}/obj/lapack_exports.txt" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libLAPACK.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 7. Build vecLib/libvDSP.dylib (cur 1.0.0, compat 1.0.0)
	${CC} ${COMMON_CFLAGS} -F"${SUBFWS_DIR}" -I"${THIRD_PARTY_MATH_MEDIA}/include" \
		-c "${.CURDIR}/vecLib/libvDSP/vDSP.c" -o "${BUILD_OUT}/obj/vDSP.o"
	${CC} -shared -dylib ${COMMON_LDFLAGS} ${DYLIB_FILE_FLAGS} \
		-o "${VECLIB_VER}/libvDSP.dylib" \
		"${BUILD_OUT}/obj/vDSP.o" \
		"${POCKETFFT_LIB}" \
		"${VECLIB_VER}/libBLAS.dylib" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libvDSP.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 7b. Build vecLib/libvMisc.dylib (cur 1121.0.0, compat 1.0.0, SLEEF BSL-1.0)
	${CC} ${COMMON_CFLAGS} -F"${SUBFWS_DIR}" -I"${THIRD_PARTY_ACCEL_DEPS}/include" \
		-c "${.CURDIR}/vecLib/libvMisc/vForce.c" -o "${BUILD_OUT}/obj/vForce.o"
	${CC} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/libvMisc.dylib" \
		"${BUILD_OUT}/obj/vForce.o" \
		"${SLEEF_LIB}" \
		-Wl,-exported_symbols_list,"${.CURDIR}/vecLib/libvMisc/exports.txt" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libvMisc.dylib" \
		-Wl,-current_version,1121.0.0 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 7c. Build vecLib/libLinearAlgebra.dylib (cur 1.0.0, compat 1.0.0)
	${CC} ${COMMON_CFLAGS} -F"${SUBFWS_DIR}" \
		-c "${.CURDIR}/vecLib/libLinearAlgebra/LinearAlgebra.c" -o "${BUILD_OUT}/obj/LinearAlgebra.o"
	${CC} -shared -dylib ${COMMON_LDFLAGS} ${DYLIB_FILE_FLAGS} \
		-o "${VECLIB_VER}/libLinearAlgebra.dylib" \
		"${BUILD_OUT}/obj/LinearAlgebra.o" \
		"${VECLIB_VER}/libBLAS.dylib" \
		"${VECLIB_VER}/libLAPACK.dylib" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libLinearAlgebra.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 7d. Build vecLib/libSparse.dylib (cur 1.0.0, compat 1.0.0, Eigen 3.4.0 MPL-2.0)
	${CXX} ${COMMON_CXXFLAGS} -DEIGEN_MPL2_ONLY -F"${SUBFWS_DIR}" -I"${EIGEN_INC}" \
		-c "${.CURDIR}/vecLib/libSparse/Sparse.cpp" -o "${BUILD_OUT}/obj/Sparse.o"
	${CXX} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/libSparse.dylib" \
		"${BUILD_OUT}/obj/Sparse.o" \
		-Wl,-exported_symbols_list,"${.CURDIR}/vecLib/libSparse/exports.txt" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libSparse.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lc++ -lm -lSystem
	# 7e. Build vecLib/libSparseBLAS.dylib (cur 1.0.0, compat 1.0.0, Eigen 3.4.0 MPL-2.0)
	${CXX} ${COMMON_CXXFLAGS} -DEIGEN_MPL2_ONLY -F"${SUBFWS_DIR}" -I"${EIGEN_INC}" \
		-c "${.CURDIR}/vecLib/libSparseBLAS/SparseBLAS.cpp" -o "${BUILD_OUT}/obj/SparseBLAS.o"
	${CXX} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/libSparseBLAS.dylib" \
		"${BUILD_OUT}/obj/SparseBLAS.o" \
		-Wl,-exported_symbols_list,"${.CURDIR}/vecLib/libSparseBLAS/exports.txt" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libSparseBLAS.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lc++ -lm -lSystem
	# 7f. Build vecLib/libQuadrature.dylib (cur 1.0.0, compat 1.0.0)
	${CC} ${COMMON_CFLAGS} -F"${SUBFWS_DIR}" \
		-c "${.CURDIR}/vecLib/libQuadrature/Quadrature.c" -o "${BUILD_OUT}/obj/Quadrature.o"
	${CC} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/libQuadrature.dylib" \
		"${BUILD_OUT}/obj/Quadrature.o" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/libQuadrature.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lm -lSystem
	# 8. Build clean placeholder sub-libraries (libBNNS reserved for P8-IMG-5)
.for p in ${PLACEHOLDER_LIBS}
	${CC} -shared -dylib ${COMMON_LDFLAGS} \
		-o "${VECLIB_VER}/${p}.dylib" "${BUILD_OUT}/obj/empty.o" \
		-Wl,-install_name,"${VECLIB_DIR_INAME}/${p}.dylib" \
		-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
		-lSystem
.endfor
	# 9. Build pure sub-umbrella vecLib.framework/Versions/A/vecLib (cur 1121.0.0, compat 1.0.0)
	${CC} -shared -dylib ${COMMON_LDFLAGS} ${DYLIB_FILE_FLAGS} \
		-o "${VECLIB_VER}/vecLib" "${BUILD_OUT}/obj/empty.o" \
		-Wl,-install_name,"${VECLIB_INAME}" \
		-Wl,-current_version,1121.0.0 -Wl,-compatibility_version,1.0.0 \
		-Wl,-reexport_library,"${VECLIB_VER}/libBLAS.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libLAPACK.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libvDSP.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libvMisc.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libLinearAlgebra.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libSparse.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libSparseBLAS.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libQuadrature.dylib" \
		-Wl,-reexport_library,"${VECLIB_VER}/libBNNS.dylib" \
		-lSystem
	# 10. Build pure umbrella Accelerate.framework/Versions/A/Accelerate (cur 4.0.0, compat 1.0.0)
	${CC} -shared -dylib ${COMMON_LDFLAGS} ${DYLIB_FILE_FLAGS} \
		-F"${SUBFWS_DIR}" \
		-o "${ACCEL_VER}/Accelerate" "${BUILD_OUT}/obj/empty.o" \
		-Wl,-install_name,"${ACCEL_INAME}" \
		-Wl,-current_version,4.0.0 -Wl,-compatibility_version,1.0.0 \
		-Wl,-reexport_framework,vImage \
		-Wl,-reexport_framework,vecLib \
		-lSystem
	# 11. Ad-hoc codesign every Mach-O dylib
	@if command -v codesign >/dev/null 2>&1; then \
		for b in "${VIMAGE_VER}/vImage" \
			"${VECLIB_VER}/libBLAS.dylib" "${VECLIB_VER}/libLAPACK.dylib" \
			"${VECLIB_VER}/libvDSP.dylib" "${VECLIB_VER}/libvMisc.dylib" \
			"${VECLIB_VER}/libLinearAlgebra.dylib" "${VECLIB_VER}/libSparse.dylib" \
			"${VECLIB_VER}/libSparseBLAS.dylib" "${VECLIB_VER}/libQuadrature.dylib" \
			"${VECLIB_VER}/libBNNS.dylib" "${VECLIB_VER}/vecLib" \
			"${ACCEL_VER}/Accelerate"; do \
			codesign -s - --force "$$b" 2>/dev/null || true; \
		done; \
	fi

fmwk-install-hook:
	@for dest in "${SYSROOT_DIR}" "${SDK_USE}"; do \
		[ -n "$$dest" ] || continue; \
		mkdir -p "$$dest/System/Library/Frameworks"; \
		rm -rf "$$dest/System/Library/Frameworks/Accelerate.framework" \
			"$$dest/System/Library/Frameworks/vecLib.framework"; \
		cp -Rf "${ACCEL_FW}" "$$dest/System/Library/Frameworks/Accelerate.framework"; \
		ln -sfn "Accelerate.framework/Versions/A/Frameworks/vecLib.framework" \
			"$$dest/System/Library/Frameworks/vecLib.framework"; \
	done

clean:
	rm -rf "${BUILD_OUT}/obj" "${ACCEL_FW}"
