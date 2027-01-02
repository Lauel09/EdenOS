# SPDX-License-Identifier: MPL-2.0
# EdenOS arm64 CMake cross-compilation toolchain (Darwin / aarch64-apple-darwin).

set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR arm64)

set(EDEN_TARGET_ARCH "arm64" CACHE STRING "EdenOS target architecture")
set(EDEN_CPU_ARCH "aarch64" CACHE STRING "EdenOS LLVM CPU architecture")
set(EDEN_ARCH_CONFIG "ARM64" CACHE STRING "XNU ARCH_CONFIGS value")
set(EDEN_MACOS_VERSION_MIN "10.15" CACHE STRING "Minimum macOS deployment target")

if(NOT DEFINED EDEN_BUILD_DIR)
    get_filename_component(EDEN_BUILD_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../build" ABSOLUTE)
endif()

set(EDEN_TOOLCHAIN "${EDEN_BUILD_DIR}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    CACHE PATH "Path to Default.xctoolchain")
# Use EdenOS-arm64.sdk directly (never resolve through a legacy symlink).
set(_eden_sdks "${EDEN_BUILD_DIR}/Developer/Platforms/EdenOS.platform/Developer/SDKs")
set(_eden_arm64_sdk "${_eden_sdks}/EdenOS-arm64.sdk")
set(EDEN_SDKROOT "${_eden_arm64_sdk}" CACHE PATH "Path to arm64 EdenOS SDK")
set(EDEN_SYSROOT "${EDEN_BUILD_DIR}/sysroot-arm64"
    CACHE PATH "Path to arm64 sysroot")
# CMake needs the compiler to exist at configure time.
execute_process(
    COMMAND sh "${CMAKE_CURRENT_LIST_DIR}/../../tools/build/bootstrap-toolchain.sh" "${EDEN_BUILD_DIR}"
    COMMAND_ERROR_IS_FATAL ANY
)

file(MAKE_DIRECTORY "${EDEN_SDKROOT}" "${EDEN_SYSROOT}")

set(CMAKE_C_COMPILER "${EDEN_TOOLCHAIN}/usr/bin/clang")
set(CMAKE_CXX_COMPILER "${EDEN_TOOLCHAIN}/usr/bin/clang++")
set(CMAKE_OBJC_COMPILER "${EDEN_TOOLCHAIN}/usr/bin/clang")
set(CMAKE_OBJCXX_COMPILER "${EDEN_TOOLCHAIN}/usr/bin/clang++")
set(CMAKE_ASM_COMPILER "${EDEN_TOOLCHAIN}/usr/bin/clang")

set(CMAKE_C_FLAGS_INIT "-Wno-incompatible-sysroot")
set(CMAKE_CXX_FLAGS_INIT "-Wno-incompatible-sysroot")
set(CMAKE_OBJC_FLAGS_INIT "-Wno-incompatible-sysroot")
set(CMAKE_OBJCXX_FLAGS_INIT "-Wno-incompatible-sysroot")

set(CMAKE_C_COMPILER_TARGET "aarch64-apple-darwin")
set(CMAKE_CXX_COMPILER_TARGET "aarch64-apple-darwin")
set(CMAKE_OBJC_COMPILER_TARGET "aarch64-apple-darwin")
set(CMAKE_OBJCXX_COMPILER_TARGET "aarch64-apple-darwin")
set(CMAKE_ASM_COMPILER_TARGET "aarch64-apple-darwin")

set(CMAKE_AR "${EDEN_TOOLCHAIN}/usr/bin/ar" CACHE FILEPATH "Archiver")
set(CMAKE_RANLIB "${EDEN_TOOLCHAIN}/usr/bin/ranlib" CACHE FILEPATH "Ranlib")
set(CMAKE_LIBTOOL "${EDEN_TOOLCHAIN}/usr/bin/libtool" CACHE FILEPATH "Apple libtool")
set(CMAKE_LIPO "${EDEN_TOOLCHAIN}/usr/bin/lipo" CACHE FILEPATH "Lipo")
set(CMAKE_NM "${EDEN_TOOLCHAIN}/usr/bin/nm" CACHE FILEPATH "nm")
set(CMAKE_STRIP "${EDEN_TOOLCHAIN}/usr/bin/strip" CACHE FILEPATH "strip")
set(CMAKE_LINKER "${EDEN_TOOLCHAIN}/usr/bin/ld64" CACHE FILEPATH "ld64 linker")

set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
set(CMAKE_OSX_SYSROOT "${EDEN_SDKROOT}" CACHE PATH "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "${EDEN_MACOS_VERSION_MIN}" CACHE STRING "" FORCE)

set(CMAKE_C_COMPILER_WORKS TRUE)
set(CMAKE_CXX_COMPILER_WORKS TRUE)
set(CMAKE_OBJC_COMPILER_WORKS TRUE)
set(CMAKE_OBJCXX_COMPILER_WORKS TRUE)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

find_program(EDEN_CCACHE_PROGRAM ccache HINTS /opt/homebrew/bin /usr/local/bin)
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
