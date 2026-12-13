# SPDX-License-Identifier: MPL-2.0
# Common EdenOS build paths, compiler/linker defaults, and staging helpers.

if(NOT DEFINED EDEN_BUILD_DIR)
    get_filename_component(EDEN_BUILD_DIR "${CMAKE_SOURCE_DIR}/../build" ABSOLUTE)
endif()

set(EDEN_TOOLCHAIN_BIN "${EDEN_TOOLCHAIN}/usr/bin")
set(EDEN_MIG "${EDEN_TOOLCHAIN_BIN}/mig")
set(EDEN_MIGCOM "${EDEN_TOOLCHAIN}/usr/libexec/migcom")
set(EDEN_XCRUN "${EDEN_TOOLCHAIN_BIN}/xcrun")
set(EDEN_TOOLS_DIR "${CMAKE_SOURCE_DIR}/tools")

# Shared ccache directory across all fleet worktrees.
set(EDEN_CCACHE_DIR "${EDEN_BUILD_DIR}/ccache" CACHE PATH "Shared ccache directory")
get_filename_component(EDEN_CCACHE_BASEDIR "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)
set(EDEN_CCACHE_SLOPPINESS "time_macros,include_file_mtime,pch_defines,file_stat_matches")
set(EDEN_CCACHE_MAXSIZE "20G")

set(EDEN_WRAP_DIR "${CMAKE_BINARY_DIR}/tools")
file(MAKE_DIRECTORY "${EDEN_WRAP_DIR}")

if(EDEN_CCACHE_PROGRAM)
    file(MAKE_DIRECTORY "${EDEN_CCACHE_DIR}")
    file(WRITE "${EDEN_WRAP_DIR}/ccache-launch"
        "#!/bin/sh\n"
        "export CCACHE_DIR=\"\${CCACHE_DIR:-${EDEN_CCACHE_DIR}}\"\n"
        "export CCACHE_BASEDIR=\"\${CCACHE_BASEDIR:-${EDEN_CCACHE_BASEDIR}}\"\n"
        "export CCACHE_SLOPPINESS=\"\${CCACHE_SLOPPINESS:-${EDEN_CCACHE_SLOPPINESS}}\"\n"
        "export CCACHE_MAXSIZE=\"\${CCACHE_MAXSIZE:-${EDEN_CCACHE_MAXSIZE}}\"\n"
        "exec \"${EDEN_CCACHE_PROGRAM}\" \"$@\"\n")
    file(CHMOD "${EDEN_WRAP_DIR}/ccache-launch"
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    set(CMAKE_C_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(CMAKE_OBJC_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(CMAKE_OBJCXX_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(_cc_prefix "\"${EDEN_WRAP_DIR}/ccache-launch\" ")
else()
    set(_cc_prefix "")
endif()

# Common target flags shared by all native CMake targets.
add_compile_options(
    -Wno-incompatible-sysroot
    -Wno-nullability-completeness
)
add_link_options(
    "--ld-path=${CMAKE_LINKER}"
    "-F${EDEN_SYSROOT}/System/Library/Frameworks"
    "-F${EDEN_SDKROOT}/System/Library/Frameworks"
)

find_program(EDEN_BMAKE bmake REQUIRED)
find_program(EDEN_GMAKE gmake REQUIRED)
find_program(EDEN_PYTHON3 python3 REQUIRED)

include(ProcessorCount)
ProcessorCount(EDEN_JOBS)
if(NOT EDEN_JOBS OR EDEN_JOBS EQUAL 0)
    set(EDEN_JOBS 4)
endif()

# Parse LLVM version once from the source tree so bmake never runs relative grep from objdir.
set(_llvm_cmake "${CMAKE_SOURCE_DIR}/Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt")
if(EXISTS "${_llvm_cmake}")
    file(STRINGS "${_llvm_cmake}" _lv_lines REGEX "set\\(LLVM_VERSION_(MAJOR|MINOR|PATCH)")
    foreach(_line IN LISTS _lv_lines)
        if(_line MATCHES "LLVM_VERSION_MAJOR ([0-9]+)")
            set(EDEN_LLVM_MAJOR "${CMAKE_MATCH_1}")
        elseif(_line MATCHES "LLVM_VERSION_MINOR ([0-9]+)")
            set(EDEN_LLVM_MINOR "${CMAKE_MATCH_1}")
        elseif(_line MATCHES "LLVM_VERSION_PATCH ([0-9]+)")
            set(EDEN_LLVM_PATCH "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    set(EDEN_LLVM_VERSION "${EDEN_LLVM_MAJOR}.${EDEN_LLVM_MINOR}.${EDEN_LLVM_PATCH}")
endif()

# Stamp directory for wrapped Apple/BSD legacy subtrees.
set(EDEN_STAMP_DIR "${CMAKE_BINARY_DIR}/stamps")
file(MAKE_DIRECTORY "${EDEN_STAMP_DIR}")

# Helper: build an arm64/x86_64 compiler wrapper dir for legacy sub-builds
# that invoke bmake/gmake and expect a single-token CC/CXX with ccache.
file(WRITE "${EDEN_WRAP_DIR}/cc"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ${_cc_prefix}\"${EDEN_TOOLCHAIN_BIN}/clang\" --target=${EDEN_CPU_ARCH}-apple-darwin \"$@\"\n")
file(WRITE "${EDEN_WRAP_DIR}/cxx"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ${_cc_prefix}\"${EDEN_TOOLCHAIN_BIN}/clang++\" --target=${EDEN_CPU_ARCH}-apple-darwin \"$@\"\n")
file(CHMOD "${EDEN_WRAP_DIR}/cc" "${EDEN_WRAP_DIR}/cxx"
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
