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
# Bootstrap the in-tree toolchain before resolving the compiler.  Configure
# must work on an empty build directory because this step supplies the
# in-tree clang; a failed bootstrap fails configure.  EDEN_BOOTSTRAP_SCRIPT is
# a test-only override used by the host gate to inject a stub/failing script
# without downloading or building LLVM.
if(DEFINED ENV{EDEN_BOOTSTRAP_SCRIPT} AND NOT "$ENV{EDEN_BOOTSTRAP_SCRIPT}" STREQUAL "")
    set(_eden_bootstrap_script "$ENV{EDEN_BOOTSTRAP_SCRIPT}")
elseif(DEFINED EDEN_BOOTSTRAP_SCRIPT AND NOT "${EDEN_BOOTSTRAP_SCRIPT}" STREQUAL "")
    set(_eden_bootstrap_script "${EDEN_BOOTSTRAP_SCRIPT}")
else()
    set(_eden_bootstrap_script "${CMAKE_CURRENT_LIST_DIR}/../../tools/build/bootstrap-toolchain.sh")
endif()
execute_process(
    COMMAND sh "${_eden_bootstrap_script}" "${EDEN_BUILD_DIR}"
    RESULT_VARIABLE _eden_bootstrap_rc
    OUTPUT_VARIABLE _eden_bootstrap_out
    ERROR_VARIABLE _eden_bootstrap_err
)
if(NOT _eden_bootstrap_rc EQUAL 0)
    message(FATAL_ERROR
        "EdenOS x86_64 toolchain bootstrap failed: sh ${_eden_bootstrap_script} ${EDEN_BUILD_DIR} exited ${_eden_bootstrap_rc}\n"
        "${_eden_bootstrap_out}${_eden_bootstrap_err}")
endif()

# Resolve the target clang driver from the in-tree toolchain only.  Host clang
# is used solely for HOST_CC/HOST_CXX native helpers, never as a target
# compiler fallback.  Always overwrite a cached EDEN_NATIVE_CLANG (for example
# a stale /usr/bin/clang from an earlier configure) with the in-tree driver.
if(NOT CMAKE_HOST_SYSTEM_NAME)
    execute_process(COMMAND uname -s OUTPUT_VARIABLE CMAKE_HOST_SYSTEM_NAME OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
if(NOT CMAKE_HOST_SYSTEM_PROCESSOR)
    execute_process(COMMAND uname -m OUTPUT_VARIABLE CMAKE_HOST_SYSTEM_PROCESSOR OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../EdenHostCompiler.cmake")

set(EDEN_NATIVE_CLANG "${EDEN_NATIVE_CLANG}" CACHE FILEPATH "host-runnable in-tree clang driver used for EdenOS cross builds")
set(_eden_native_ok FALSE)
foreach(_cand
    "${EDEN_TOOLCHAIN}/usr/bin/clang"
    "${EDEN_TOOLCHAIN}/usr/bin/clang-17"
    "${EDEN_BUILD_DIR}/llvm-arm64/bin/clang-17"
    "${EDEN_BUILD_DIR}/llvm-arm64/bin/clang")
    _eden_binary_is_host_runnable("${_cand}" _eden_native_ok)
    if(_eden_native_ok)
        set(EDEN_NATIVE_CLANG "${_cand}" CACHE FILEPATH "host-runnable in-tree clang driver used for EdenOS cross builds" FORCE)
        break()
    endif()
endforeach()
if(NOT _eden_native_ok)
    message(FATAL_ERROR "No host-runnable in-tree clang driver found for x86_64 EdenOS build after toolchain bootstrap (checked ${EDEN_TOOLCHAIN}/usr/bin and ${EDEN_BUILD_DIR}/llvm-arm64); host clang fallback is not allowed for target builds")
endif()
message(STATUS "EdenOS x86_64 target clang (in-tree driver): ${EDEN_NATIVE_CLANG}")

if(IS_SYMLINK "${EDEN_SDKROOT}")
    message(FATAL_ERROR "EDEN_SDKROOT (${EDEN_SDKROOT}) must be a real directory, not a symlink.")
endif()
get_filename_component(_eden_sdk_name "${EDEN_SDKROOT}" NAME)
if("${_eden_sdk_name}" MATCHES "arm64|aarch64|^EdenOS\\.sdk$" OR "${EDEN_SDKROOT}" MATCHES "(^|/)out/amd64-sdk/?$")
    message(FATAL_ERROR "EDEN_SDKROOT (${EDEN_SDKROOT}) must be EdenOS-amd64.sdk, not an arm64 or stale SDK (refusing to fall back to arm64).")
endif()
foreach(_eden_sdk_lib "${EDEN_SDKROOT}/usr/lib/libSystem.B.dylib" "${EDEN_SDKROOT}/usr/lib/libSystem.dylib")
    if(EXISTS "${_eden_sdk_lib}")
        if(NOT EDEN_HOST_LIPO)
            find_program(EDEN_HOST_LIPO NAMES lipo llvm-lipo HINTS "${EDEN_TOOLCHAIN}/usr/bin" NO_CMAKE_FIND_ROOT_PATH)
        endif()
        if(EDEN_HOST_LIPO)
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
set(EDEN_X86_64_ARCH_FLAGS "-march=penryn -mno-avx -mno-avx2 -mno-fma -Wno-incompatible-sysroot")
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
