# SPDX-License-Identifier: MPL-2.0
# GN-free CMake build for upstream PDFium (BSD-3-Clause / Apache-2.0) on EdenOS.
#
# Configuration:
#   - V8 disabled (PDF_ENABLE_V8=OFF)
#   - XFA disabled (PDF_ENABLE_XFA=OFF)
#   - Skia disabled (PDF_USE_SKIA=OFF), using internal permissive AGG + JBIG2 + OpenJPEG glue
#   - Zero duplicate vendoring: links EdenOS in-tree FreeType 2.14.3, libpng, libjpeg-turbo,
#     zlib, ICU, LittleCMS 2, and newly staged OpenJPEG 2.5.4.

cmake_minimum_required(VERSION 3.18)
project(eden_pdfium LANGUAGES C CXX)

option(PDF_ENABLE_V8 "Enable V8 JS engine" OFF)
option(PDF_ENABLE_XFA "Enable XFA forms" OFF)
option(PDF_USE_SKIA "Enable Skia renderer" OFF)

if(NOT DEFINED PDFIUM_SRC_DIR)
    message(FATAL_ERROR "PDFIUM_SRC_DIR must point to pdfium source tree")
endif()
if(NOT DEFINED EDEN_SYSROOT)
    message(FATAL_ERROR "EDEN_SYSROOT must point to target sysroot-{arm64,amd64}")
endif()
if(NOT DEFINED EDEN_REPO_ROOT)
    message(FATAL_ERROR "EDEN_REPO_ROOT must point to EdenOS repo root")
endif()
if(NOT DEFINED EDEN_ONYX2D_OBJDIR)
    message(FATAL_ERROR "EDEN_ONYX2D_OBJDIR must point to Onyx2D objdir containing libfreetype.a/libjpeg.a/libpng.a")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(SHIM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shims")
set(PDFIUM_SRC "${PDFIUM_SRC_DIR}")

# Collect PDFium sources (excluding tests, fuzzers, Win/Android/Apple/Skia/V8/XFA/Brotli/libyuv/Rust/PartitionAlloc)
file(GLOB_RECURSE PDFIUM_CORE_FXCRT "${PDFIUM_SRC}/core/fxcrt/*.cpp")
file(GLOB_RECURSE PDFIUM_CORE_FDRM "${PDFIUM_SRC}/core/fdrm/*.cpp")
file(GLOB_RECURSE PDFIUM_CORE_FXCODEC "${PDFIUM_SRC}/core/fxcodec/*.cpp")
file(GLOB_RECURSE PDFIUM_CORE_FXGE "${PDFIUM_SRC}/core/fxge/*.cpp")
file(GLOB_RECURSE PDFIUM_CORE_FPDFAPI "${PDFIUM_SRC}/core/fpdfapi/*.cpp")
file(GLOB_RECURSE PDFIUM_CORE_FPDFDOC "${PDFIUM_SRC}/core/fpdfdoc/*.cpp")
file(GLOB_RECURSE PDFIUM_CORE_FPDFTEXT "${PDFIUM_SRC}/core/fpdftext/*.cpp")
file(GLOB_RECURSE PDFIUM_FPDFSDK "${PDFIUM_SRC}/fpdfsdk/*.cpp")
file(GLOB PDFIUM_AGG "${PDFIUM_SRC}/third_party/agg23/*.cpp")
file(GLOB PDFIUM_BIGINT "${PDFIUM_SRC}/third_party/bigint/*.cpp")

set(PDFIUM_FXJS_STUB
    "${PDFIUM_SRC}/fxjs/cjs_event_context_stub.cpp"
    "${PDFIUM_SRC}/fxjs/cjs_runtimestub.cpp"
    "${PDFIUM_SRC}/fxjs/ijs_runtime.cpp"
)

set(PDFIUM_ALL_SRCS
    ${PDFIUM_CORE_FXCRT}
    "${PDFIUM_SRC}/core/fxcrt/debug/alias.cc"
    ${PDFIUM_CORE_FDRM}
    ${PDFIUM_CORE_FXCODEC}
    "${PDFIUM_SRC}/core/fxcodec/jpeg/jpeg_common.c"
    ${PDFIUM_CORE_FXGE}
    ${PDFIUM_CORE_FPDFAPI}
    ${PDFIUM_CORE_FPDFDOC}
    ${PDFIUM_CORE_FPDFTEXT}
    ${PDFIUM_FPDFSDK}
    ${PDFIUM_FXJS_STUB}
    ${PDFIUM_AGG}
    ${PDFIUM_BIGINT}
)

set(PDFIUM_FILTERED_SRCS "")
foreach(src ${PDFIUM_ALL_SRCS})
    file(RELATIVE_PATH rel "${PDFIUM_SRC}" "${src}")
    if(rel MATCHES "(_unittest|_embeddertest|_pixeltest|_fuzzer|fuzzer|testing/|_test\\.cpp|test_support|fake_time_test|(^|/)test_)")
        continue()
    endif()
    if(rel MATCHES "(_windows|_win|win32/|android/|apple/|skia/|fpdfxfa/|brotli/|libyuv|rust_|skrifa/|fontations|fx_memory_pa\\.cpp|code_point_view\\.cpp|codec_memory_sk_stream\\.cpp|libjpeg_jpeg_context\\.cpp|cpdf_fontsubsetter\\.cpp|core/fxcrt/css/|progressive_decoder|bmp/|gif/|tiff/|png/|jpx_decode_utils_unittest)")
        continue()
    endif()
    # Keep libpng_png_context? Only needed if XFA progressive decoder is enabled; exclude all XFA-only image decoders.
    list(APPEND PDFIUM_FILTERED_SRCS "${src}")
endforeach()
list(APPEND PDFIUM_FILTERED_SRCS "${SHIM_DIR}/cpdf_fontsubsetter_stub.cpp")

# Minimal Abseil-CPP sources required by PDFium's flat_hash_set / flat_hash_map / InlinedVector
set(ABSL_ROOT "${PDFIUM_SRC}/third_party/abseil-cpp")
set(ABSL_SRCS
    "${ABSL_ROOT}/absl/base/internal/raw_logging.cc"
    "${ABSL_ROOT}/absl/base/internal/throw_delegate.cc"
    "${ABSL_ROOT}/absl/base/internal/low_level_alloc.cc"
    "${ABSL_ROOT}/absl/base/internal/spinlock.cc"
    "${ABSL_ROOT}/absl/base/internal/spinlock_wait.cc"
    "${ABSL_ROOT}/absl/base/internal/sysinfo.cc"
    "${ABSL_ROOT}/absl/base/internal/cycleclock.cc"
    "${ABSL_ROOT}/absl/base/internal/unscaledcycleclock.cc"
    "${ABSL_ROOT}/absl/base/internal/thread_identity.cc"
    "${ABSL_ROOT}/absl/base/log_severity.cc"
    "${ABSL_ROOT}/absl/container/internal/raw_hash_set.cc"
    "${ABSL_ROOT}/absl/container/internal/hashtablez_sampler.cc"
    "${ABSL_ROOT}/absl/container/internal/hashtablez_sampler_force_weak_definition.cc"
    "${ABSL_ROOT}/absl/hash/internal/hash.cc"
    "${ABSL_ROOT}/absl/hash/internal/low_level_hash.cc"
    "${ABSL_ROOT}/absl/hash/internal/city.cc"
    "${ABSL_ROOT}/absl/profiling/internal/exponential_biased.cc"
    "${ABSL_ROOT}/absl/synchronization/mutex.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/create_thread_identity.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/futex_waiter.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/per_thread_sem.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/pthread_waiter.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/sem_waiter.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/stdcpp_waiter.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/waiter_base.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/graphcycles.cc"
    "${ABSL_ROOT}/absl/synchronization/internal/kernel_timeout.cc"
    "${ABSL_ROOT}/absl/time/clock.cc"
    "${ABSL_ROOT}/absl/time/duration.cc"
    "${ABSL_ROOT}/absl/time/time.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/civil_time_detail.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_fixed.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_format.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_if.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_impl.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_info.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_libc.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_lookup.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/time_zone_posix.cc"
    "${ABSL_ROOT}/absl/time/internal/cctz/src/zone_info_source.cc"
    "${ABSL_ROOT}/absl/numeric/int128.cc"
    "${ABSL_ROOT}/absl/debugging/stacktrace.cc"
)
# Filter to only files that exist in this abseil revision
set(ABSL_EXISTING_SRCS "")
foreach(f ${ABSL_SRCS})
    if(EXISTS "${f}")
        list(APPEND ABSL_EXISTING_SRCS "${f}")
    endif()
endforeach()

set(HWY_SRCS "")

add_library(pdfium_objs OBJECT
    ${PDFIUM_FILTERED_SRCS}
    ${ABSL_EXISTING_SRCS}
    ${HWY_SRCS}
)

target_compile_definitions(pdfium_objs PRIVATE
    COMPONENT_BUILD
    FPDF_IMPLEMENTATION
    FPDFSDK_EXPORTS
    PDF_ENABLE_FREETYPE
    PDF_USE_AGG
    USE_SYSTEM_LIBJPEG
    USE_SYSTEM_ZLIB
    USE_SYSTEM_LIBPNG
    USE_SYSTEM_LCMS2
    USE_SYSTEM_ICUUC
    U_DISABLE_RENAMING=1
    USE_SYSTEM_LIBOPENJPEG2
    OPJ_STATIC=0
    PNG_PREFIX
    HWY_COMPILE_ONLY_STATIC=1
    NDEBUG
)

target_include_directories(pdfium_objs PRIVATE
    "${SHIM_DIR}"
    "${PDFIUM_SRC}"
    "${PDFIUM_SRC}/third_party/abseil-cpp"
    "${PDFIUM_SRC}/third_party/dragonbox/src/include"
    "${PDFIUM_SRC}/third_party/fast_float/src/include"
    "${PDFIUM_SRC}/third_party/highway/src"
    "${EDEN_REPO_ROOT}/Frameworks/Onyx2D/freetype/include"
    "${EDEN_REPO_ROOT}/BSD/lib/libjpeg"
    "${EDEN_ONYX2D_OBJDIR}/jpeg"
    "${EDEN_REPO_ROOT}/BSD/lib/libpng"
    "${EDEN_ONYX2D_OBJDIR}/png"
    "${EDEN_REPO_ROOT}/Libraries/zlib"
    "${EDEN_SYSROOT}/usr/include/openjpeg-2.5"
    "${EDEN_SYSROOT}/usr/include"
)

target_compile_options(pdfium_objs PRIVATE
    -O2
    -fPIC
    -fvisibility=hidden
    -fno-exceptions
    -fno-rtti
    -Wno-deprecated-declarations
    -Wno-unused-function
    -Wno-unused-variable
    -Wno-unused-const-variable
    -Wno-unused-private-field
    -Wno-sign-compare
    -Wno-unknown-pragmas
    -Wno-switch
    -Wno-missing-field-initializers
    -Wno-implicit-fallthrough
    -Wno-nullability-completeness
    -Wno-c++20-extensions
    -Wno-incompatible-sysroot
    -Wno-unqualified-std-cast-call
)

# Static archive
add_library(pdfium_static STATIC $<TARGET_OBJECTS:pdfium_objs>)
set_target_properties(pdfium_static PROPERTIES OUTPUT_NAME pdfium)

# Shared library (/usr/lib/libpdfium.dylib) linked against EdenOS sysroot + in-tree libs
add_library(pdfium_shared SHARED $<TARGET_OBJECTS:pdfium_objs>)
set_target_properties(pdfium_shared PROPERTIES
    OUTPUT_NAME pdfium
    INSTALL_NAME_DIR "/usr/lib"
    BUILD_WITH_INSTALL_NAME_DIR ON
)

target_link_libraries(pdfium_shared PRIVATE
    "${EDEN_ONYX2D_OBJDIR}/freetype/libfreetype.a"
    "${EDEN_ONYX2D_OBJDIR}/jpeg/libjpeg.a"
    "${EDEN_ONYX2D_OBJDIR}/png/libpng.a"
    "${EDEN_SYSROOT}/usr/lib/libopenjp2.7.dylib"
    "${EDEN_SYSROOT}/usr/lib/liblcms2.2.dylib"
    "${EDEN_SYSROOT}/usr/lib/libicucore.A.dylib"
    "${EDEN_SYSROOT}/usr/lib/libz.1.dylib"
    "${EDEN_SYSROOT}/usr/lib/libc++.1.dylib"
    "${EDEN_SYSROOT}/usr/lib/libc++abi.dylib"
    "${EDEN_SYSROOT}/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"
)
