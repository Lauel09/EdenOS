# SPDX-License-Identifier: MPL-2.0
# EdenOS x86_64 CMake cross-compilation toolchain (Darwin / x86_64-apple-darwin).

set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(EDEN_TARGET_ARCH "x86_64" CACHE STRING "EdenOS target architecture")
set(EDEN_CPU_ARCH "x86_64" CACHE STRING "EdenOS LLVM CPU architecture")
set(EDEN_ARCH_CONFIG "X86_64" CACHE STRING "XNU ARCH_CONFIGS value")
set(EDEN_MACOS_VERSION_MIN "10.15" CACHE STRING "Minimum macOS deployment target")

if(NOT DEFINED EDEN_BUILD_DIR)
    get_filename_component(EDEN_BUILD_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../build" ABSOLUTE)
endif()

set(EDEN_TOOLCHAIN "${EDEN_BUILD_DIR}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    CACHE PATH "Path to Default.xctoolchain")
set(EDEN_SDKROOT "${EDEN_BUILD_DIR}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
    CACHE PATH "Path to x86_64 EdenOS SDK")
set(EDEN_SYSROOT "${EDEN_BUILD_DIR}/sysroot-amd64"
    CACHE PATH "Path to amd64/x86_64 sysroot")
# CMake needs the compiler to exist at configure time.
execute_process(
    COMMAND sh "${CMAKE_CURRENT_LIST_DIR}/../../tools/build/bootstrap-toolchain.sh" "${EDEN_BUILD_DIR}"
    COMMAND_ERROR_IS_FATAL ANY
)

# Resolve an arm64-runnable in-tree clang driver for this Apple Silicon host.
# The packaged llvm-arm64 clang.cfg defaults to x86_64, so it must always be
# invoked with an explicit --target; never let CMake execute the x86_64
# llvm-x86_64 binary or a bare llvm-arm64 clang without a target.
if(NOT DEFINED EDEN_HOST_LIPO OR NOT EXISTS "${EDEN_HOST_LIPO}")
    find_program(EDEN_HOST_LIPO NAMES lipo HINTS /usr/bin NO_CMAKE_FIND_ROOT_PATH)
endif()
if(NOT EDEN_HOST_LIPO)
    message(FATAL_ERROR "lipo is required to validate the arm64-runnable EdenOS clang driver")
endif()
set(EDEN_NATIVE_CLANG "${EDEN_NATIVE_CLANG}" CACHE FILEPATH "arm64-runnable clang driver used for EdenOS cross builds")
set(_eden_native_ok FALSE)
if(EDEN_NATIVE_CLANG)
    execute_process(
        COMMAND "${EDEN_HOST_LIPO}" -archs "${EDEN_NATIVE_CLANG}"
        OUTPUT_VARIABLE _eden_archs
        ERROR_QUIET
        RESULT_VARIABLE _eden_lipo_rc
    )
    if(_eden_lipo_rc EQUAL 0)
        string(STRIP "${_eden_archs}" _eden_archs)
        if(_eden_archs MATCHES "(^|[ \n])arm64e?($|[ \n])")
            set(_eden_native_ok TRUE)
        endif()
    endif()
endif()
if(NOT _eden_native_ok)
    foreach(_cand
        "${EDEN_BUILD_DIR}/llvm-arm64/bin/clang-17"
        "${EDEN_TOOLCHAIN}/usr/bin/clang-17"
        "${EDEN_TOOLCHAIN}/usr/bin/clang")
        if(EXISTS "${_cand}" AND NOT IS_DIRECTORY "${_cand}")
            execute_process(
                COMMAND "${EDEN_HOST_LIPO}" -archs "${_cand}"
                OUTPUT_VARIABLE _eden_archs
                ERROR_QUIET
                RESULT_VARIABLE _eden_lipo_rc
            )
            if(_eden_lipo_rc EQUAL 0)
                string(STRIP "${_eden_archs}" _eden_archs)
                if(_eden_archs MATCHES "(^|[ \n])arm64e?($|[ \n])")
                    set(EDEN_NATIVE_CLANG "${_cand}" CACHE FILEPATH "arm64-runnable clang driver used for EdenOS cross builds" FORCE)
                    set(_eden_native_ok TRUE)
                    break()
                endif()
            endif()
        endif()
    endforeach()
endif()
if(NOT _eden_native_ok)
    message(FATAL_ERROR "No arm64-runnable clang driver found for x86_64 EdenOS build (checked ${EDEN_BUILD_DIR}/llvm-arm64 and ${EDEN_TOOLCHAIN}/usr/bin)")
endif()
message(STATUS "EdenOS x86_64 target clang (arm64-runnable host driver): ${EDEN_NATIVE_CLANG}")

if(IS_SYMLINK "${EDEN_SDKROOT}")
    message(FATAL_ERROR "EDEN_SDKROOT (${EDEN_SDKROOT}) must be a real directory, not a symlink.")
endif()
get_filename_component(_eden_sdk_name "${EDEN_SDKROOT}" NAME)
if("${_eden_sdk_name}" MATCHES "arm64|aarch64|^EdenOS\\.sdk$" OR "${EDEN_SDKROOT}" MATCHES "(^|/)out/amd64-sdk/?$")
    message(FATAL_ERROR "EDEN_SDKROOT (${EDEN_SDKROOT}) must be EdenOS-amd64.sdk, not an arm64 or stale SDK (refusing to fall back to arm64).")
endif()
foreach(_eden_sdk_lib "${EDEN_SDKROOT}/usr/lib/libSystem.B.dylib" "${EDEN_SDKROOT}/usr/lib/libSystem.dylib")
    if(EXISTS "${_eden_sdk_lib}")
        execute_process(
            COMMAND "${EDEN_HOST_LIPO}" -archs "${_eden_sdk_lib}"
            OUTPUT_VARIABLE _eden_sdk_archs
            ERROR_QUIET
            RESULT_VARIABLE _eden_sdk_lipo_rc
        )
        string(STRIP "${_eden_sdk_archs}" _eden_sdk_archs)
        if(NOT _eden_sdk_lipo_rc EQUAL 0 OR NOT _eden_sdk_archs MATCHES "(^|[ \n])x86_64($|[ \n])")
            message(FATAL_ERROR "EDEN_SDKROOT SDK library ${_eden_sdk_lib} is not x86_64 (archs: ${_eden_sdk_archs}; refusing to fall back to arm64).")
        endif()
        break()
    endif()
endforeach()
file(MAKE_DIRECTORY "${EDEN_SDKROOT}" "${EDEN_SYSROOT}")

# Bootstrap compiler wrappers are needed before project() compiler checks.
# EdenCommon.cmake rewrites these same paths after project() with ccache.
set(_eden_bootstrap_wrap "${CMAKE_BINARY_DIR}/tools")
file(MAKE_DIRECTORY "${_eden_bootstrap_wrap}")
file(WRITE "${_eden_bootstrap_wrap}/cc"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec \"${EDEN_NATIVE_CLANG}\" --target=x86_64-apple-darwin \"$@\"\n")
file(WRITE "${_eden_bootstrap_wrap}/cxx"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec \"${EDEN_NATIVE_CLANG}\" --driver-mode=g++ --target=x86_64-apple-darwin \"$@\"\n")
file(CHMOD "${_eden_bootstrap_wrap}/cc" "${_eden_bootstrap_wrap}/cxx"
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

# Strict QEMU TCG Penryn baseline: zero AVX/AVX2/FMA instructions allowed.
set(EDEN_X86_64_ARCH_FLAGS "-march=penryn -mno-avx -mno-avx2 -mno-fma")
set(CMAKE_C_FLAGS_INIT "${EDEN_X86_64_ARCH_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${EDEN_X86_64_ARCH_FLAGS}")
set(CMAKE_OBJC_FLAGS_INIT "${EDEN_X86_64_ARCH_FLAGS}")
set(CMAKE_OBJCXX_FLAGS_INIT "${EDEN_X86_64_ARCH_FLAGS}")

set(CMAKE_C_COMPILER "${CMAKE_BINARY_DIR}/tools/cc")
set(CMAKE_CXX_COMPILER "${CMAKE_BINARY_DIR}/tools/cxx")
set(CMAKE_OBJC_COMPILER "${CMAKE_BINARY_DIR}/tools/cc")
set(CMAKE_OBJCXX_COMPILER "${CMAKE_BINARY_DIR}/tools/cxx")
set(CMAKE_ASM_COMPILER "${CMAKE_BINARY_DIR}/tools/cc")

set(CMAKE_C_COMPILER_TARGET "x86_64-apple-darwin")
set(CMAKE_CXX_COMPILER_TARGET "x86_64-apple-darwin")
set(CMAKE_OBJC_COMPILER_TARGET "x86_64-apple-darwin")
set(CMAKE_OBJCXX_COMPILER_TARGET "x86_64-apple-darwin")
set(CMAKE_ASM_COMPILER_TARGET "x86_64-apple-darwin")

set(CMAKE_AR "${EDEN_TOOLCHAIN}/usr/bin/ar" CACHE FILEPATH "Archiver")
set(CMAKE_RANLIB "${EDEN_TOOLCHAIN}/usr/bin/ranlib" CACHE FILEPATH "Ranlib")
set(CMAKE_LIBTOOL "${EDEN_TOOLCHAIN}/usr/bin/libtool" CACHE FILEPATH "Apple libtool")
set(CMAKE_LIPO "${EDEN_TOOLCHAIN}/usr/bin/lipo" CACHE FILEPATH "Lipo")
set(CMAKE_NM "${EDEN_TOOLCHAIN}/usr/bin/nm" CACHE FILEPATH "nm")
set(CMAKE_STRIP "${EDEN_TOOLCHAIN}/usr/bin/strip" CACHE FILEPATH "strip")
set(CMAKE_LINKER "${EDEN_TOOLCHAIN}/usr/bin/ld64" CACHE FILEPATH "ld64 linker")

set(CMAKE_OSX_ARCHITECTURES "x86_64" CACHE STRING "" FORCE)
set(CMAKE_OSX_SYSROOT "${EDEN_SDKROOT}" CACHE PATH "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "${EDEN_MACOS_VERSION_MIN}" CACHE STRING "" FORCE)

set(CMAKE_C_COMPILER_WORKS TRUE)
set(CMAKE_CXX_COMPILER_WORKS TRUE)
set(CMAKE_OBJC_COMPILER_WORKS TRUE)
set(CMAKE_OBJCXX_COMPILER_WORKS TRUE)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

find_program(EDEN_CCACHE_PROGRAM ccache HINTS "$ENV{HOMEBREW_PREFIX}/bin")
if(EDEN_CCACHE_PROGRAM AND NOT "$ENV{EDEN_NO_CCACHE}" STREQUAL "1")
    set(CMAKE_C_COMPILER_LAUNCHER "${EDEN_CCACHE_PROGRAM}" CACHE STRING "")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${EDEN_CCACHE_PROGRAM}" CACHE STRING "")
    set(CMAKE_OBJC_COMPILER_LAUNCHER "${EDEN_CCACHE_PROGRAM}" CACHE STRING "")
    set(CMAKE_OBJCXX_COMPILER_LAUNCHER "${EDEN_CCACHE_PROGRAM}" CACHE STRING "")
endif()

set(CMAKE_FIND_ROOT_PATH "${EDEN_SDKROOT}" "${EDEN_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
