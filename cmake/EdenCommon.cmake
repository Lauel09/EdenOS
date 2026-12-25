# SPDX-License-Identifier: MPL-2.0
# Common EdenOS build paths, compiler/linker defaults, and staging helpers.

if(NOT DEFINED EDEN_BUILD_DIR)
    # Resolve the shared parent (e.g. <workspace>/eden-os) whether
    # CMAKE_SOURCE_DIR is EdenOS/ or wt/<LANE>/.
    get_filename_component(_eden_parent_1 "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)
    get_filename_component(_eden_parent_name "${_eden_parent_1}" NAME)
    if(_eden_parent_name STREQUAL "wt")
        get_filename_component(_eden_parent "${_eden_parent_1}/.." ABSOLUTE)
    else()
        set(_eden_parent "${_eden_parent_1}")
    endif()
    set(EDEN_BUILD_DIR "${_eden_parent}/build")
endif()

set(EDEN_TOOLCHAIN_BIN "${EDEN_TOOLCHAIN}/usr/bin")
set(EDEN_MIG "${EDEN_TOOLCHAIN_BIN}/mig")
set(EDEN_MIGCOM "${EDEN_TOOLCHAIN}/usr/libexec/migcom")
set(EDEN_XCRUN "${EDEN_TOOLCHAIN_BIN}/xcrun")
set(EDEN_TOOLS_DIR "${CMAKE_SOURCE_DIR}/tools")

# Resolve a clang driver that is runnable on this host.  The packaged
# llvm-arm64 clang.cfg defaults to x86_64, so every target wrapper below must
# invoke the resolved driver with an explicit --target.  Prefer in-tree
# drivers, then fall back to the host clang so configure works before the
# in-tree clang exists.
include("${CMAKE_CURRENT_LIST_DIR}/EdenHostCompiler.cmake")
set(_eden_host_clang_candidates "")
if(DEFINED ENV{EDEN_HOST_CC} AND NOT "$ENV{EDEN_HOST_CC}" STREQUAL "")
    list(APPEND _eden_host_clang_candidates "$ENV{EDEN_HOST_CC}")
endif()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    list(APPEND _eden_host_clang_candidates /usr/bin/clang)
endif()
find_program(_eden_found_host_clang NAMES clang clang-17 NO_CMAKE_FIND_ROOT_PATH)
if(_eden_found_host_clang)
    list(APPEND _eden_host_clang_candidates "${_eden_found_host_clang}")
endif()

set(_eden_native_ok FALSE)
if(EDEN_NATIVE_CLANG)
    _eden_binary_is_host_runnable("${EDEN_NATIVE_CLANG}" _eden_native_ok)
endif()
if(NOT _eden_native_ok)
    foreach(_cand
        "${EDEN_BUILD_DIR}/llvm-arm64/bin/clang-17"
        "${EDEN_BUILD_DIR}/llvm-arm64/bin/clang"
        "${EDEN_TOOLCHAIN}/usr/bin/clang-17"
        "${EDEN_TOOLCHAIN}/usr/bin/clang")
        _eden_binary_is_host_runnable("${_cand}" _eden_native_ok)
        if(_eden_native_ok)
            set(EDEN_NATIVE_CLANG "${_cand}" CACHE FILEPATH "host-runnable clang driver used for EdenOS cross builds" FORCE)
            break()
        endif()
    endforeach()
endif()
if(NOT _eden_native_ok)
    foreach(_cand IN LISTS _eden_host_clang_candidates)
        _eden_binary_is_host_runnable("${_cand}" _eden_native_ok)
        if(_eden_native_ok)
            set(EDEN_NATIVE_CLANG "${_cand}" CACHE FILEPATH "host-runnable clang driver used for EdenOS cross builds" FORCE)
            message(STATUS "EdenOS: no in-tree clang yet; using host clang ${_cand}")
            break()
        endif()
    endforeach()
endif()
if(NOT _eden_native_ok)
    message(FATAL_ERROR "No host-runnable clang driver found for EdenOS target (${EDEN_TARGET_ARCH}); checked ${EDEN_BUILD_DIR}/llvm-arm64, ${EDEN_TOOLCHAIN}/usr/bin and host clang")
endif()

# Shared ccache directory across all fleet worktrees.
# CCACHE_BASEDIR MUST be the common ancestor of EdenOS/, wt/*, and build/
# (e.g. <workspace>/eden-os), and CCACHE_NOHASHDIR=1 must be set
# so out-of-tree worktree builds (wt/B34 vs wt/F40) share .o cache hits.
set(EDEN_CCACHE_DIR "${EDEN_BUILD_DIR}/ccache" CACHE PATH "Shared ccache directory")
get_filename_component(EDEN_CCACHE_BASEDIR "${EDEN_BUILD_DIR}/.." ABSOLUTE)
set(EDEN_CCACHE_SLOPPINESS "time_macros,include_file_mtime,pch_defines,file_stat_matches")
set(EDEN_CCACHE_MAXSIZE "20G")

set(EDEN_WRAP_DIR "${CMAKE_BINARY_DIR}/tools")
file(MAKE_DIRECTORY "${EDEN_WRAP_DIR}")

if(EDEN_CCACHE_PROGRAM)
    file(MAKE_DIRECTORY "${EDEN_CCACHE_DIR}")
    file(WRITE "${EDEN_WRAP_DIR}/ccache-launch"
        "#!/bin/sh\n"
        "set -e\n"
        "export CCACHE_DIR=\"\${CCACHE_DIR:-${EDEN_CCACHE_DIR}}\"\n"
        "export CCACHE_BASEDIR=\"\${CCACHE_BASEDIR:-${EDEN_CCACHE_BASEDIR}}\"\n"
        "export CCACHE_NOHASHDIR=\"\${CCACHE_NOHASHDIR:-1}\"\n"
        "export CCACHE_SLOPPINESS=\"\${CCACHE_SLOPPINESS:-${EDEN_CCACHE_SLOPPINESS}}\"\n"
        "export CCACHE_MAXSIZE=\"\${CCACHE_MAXSIZE:-${EDEN_CCACHE_MAXSIZE}}\"\n"
        "# Run in the caller's CWD: CCACHE_BASEDIR already shares hits across worktrees.\n"
        "exec \"${EDEN_CCACHE_PROGRAM}\" \"\$@\"\n")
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
find_program(EDEN_GMAKE NAMES gmake make REQUIRED)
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
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ${_cc_prefix}\"${EDEN_NATIVE_CLANG}\" --target=${EDEN_CPU_ARCH}-apple-darwin \"$@\"\n")
file(WRITE "${EDEN_WRAP_DIR}/cxx"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ${_cc_prefix}\"${EDEN_NATIVE_CLANG}\" --driver-mode=g++ --target=${EDEN_CPU_ARCH}-apple-darwin \"$@\"\n")
file(CHMOD "${EDEN_WRAP_DIR}/cc" "${EDEN_WRAP_DIR}/cxx"
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
