# SPDX-License-Identifier: MPL-2.0
# Out-of-tree stamp-tracked wrappers for untouched Apple/BSD subtrees.
# Keeps Kernel/xnu, Libraries/Libsystem, dyld, etc. completely unmodified
# while exposing explicit file-level targets in the unified Ninja graph.

include(CMakeParseArguments)

# Host helper compilers must be native to this host (Darwin: lipo-validated
# arm64 slice; Linux: host-native ELF), separate from the target compiler
# wrappers (CC/CXX/EDEN_CC).  Keep explicit --target on the target wrappers.
set(_eden_host_cc_candidates "")
set(_eden_host_cxx_candidates "")
if(DEFINED ENV{EDEN_HOST_CC} AND NOT "$ENV{EDEN_HOST_CC}" STREQUAL "")
    list(APPEND _eden_host_cc_candidates "$ENV{EDEN_HOST_CC}")
endif()
if(DEFINED ENV{EDEN_HOST_CXX} AND NOT "$ENV{EDEN_HOST_CXX}" STREQUAL "")
    list(APPEND _eden_host_cxx_candidates "$ENV{EDEN_HOST_CXX}")
endif()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    list(APPEND _eden_host_cc_candidates /usr/bin/clang)
    list(APPEND _eden_host_cxx_candidates /usr/bin/clang++)
endif()
find_program(_eden_found_host_cc NAMES clang clang-17 NO_CMAKE_FIND_ROOT_PATH)
find_program(_eden_found_host_cxx NAMES clang++ clang++-17 NO_CMAKE_FIND_ROOT_PATH)
if(_eden_found_host_cc)
    list(APPEND _eden_host_cc_candidates "${_eden_found_host_cc}")
endif()
if(_eden_found_host_cxx)
    list(APPEND _eden_host_cxx_candidates "${_eden_found_host_cxx}")
endif()

set(_eden_host_cc_ok FALSE)
if(EDEN_HOST_CC)
    _eden_binary_is_host_runnable("${EDEN_HOST_CC}" _eden_host_cc_ok)
endif()
if(NOT _eden_host_cc_ok)
    foreach(_cand IN LISTS _eden_host_cc_candidates)
        _eden_binary_is_host_runnable("${_cand}" _eden_host_cc_ok)
        if(_eden_host_cc_ok)
            set(EDEN_HOST_CC "${_cand}" CACHE FILEPATH "Native host C compiler" FORCE)
            break()
        endif()
    endforeach()
endif()
if(NOT _eden_host_cc_ok)
    message(FATAL_ERROR "No host-runnable clang found for HOST_CC (checked ${_eden_host_cc_candidates})")
endif()

set(_eden_host_cxx_ok FALSE)
if(EDEN_HOST_CXX)
    _eden_binary_is_host_runnable("${EDEN_HOST_CXX}" _eden_host_cxx_ok)
endif()
if(NOT _eden_host_cxx_ok)
    foreach(_cand IN LISTS _eden_host_cxx_candidates)
        _eden_binary_is_host_runnable("${_cand}" _eden_host_cxx_ok)
        if(_eden_host_cxx_ok)
            set(EDEN_HOST_CXX "${_cand}" CACHE FILEPATH "Native host C++ compiler" FORCE)
            break()
        endif()
    endforeach()
endif()
if(NOT _eden_host_cxx_ok)
    message(FATAL_ERROR "No host-runnable clang++ found for HOST_CXX (checked ${_eden_host_cxx_candidates})")
endif()

option(EDEN_FORCE_REBUILD_STAGES
    "Force rebuilding bmake stages even when staged outputs already exist"
    OFF
)

function(eden_add_bmake_stage TARGET_NAME)
    cmake_parse_arguments(BM
        "HOST_STAGE"
        "STAGE_NAME;TOP_SUBDIR"
        "OUTPUTS;DEPENDS;EXTRA_TARGETS"
        ${ARGN}
    )

    if(NOT BM_STAGE_NAME)
        set(BM_STAGE_NAME "${TARGET_NAME}")
    endif()

    set(_outputs_ready FALSE)
    if(BM_OUTPUTS AND NOT EDEN_FORCE_REBUILD_STAGES)
        set(_outputs_ready TRUE)
        foreach(_out IN LISTS BM_OUTPUTS)
            if(NOT EXISTS "${_out}")
                set(_outputs_ready FALSE)
                break()
            endif()
        endforeach()
    endif()

    if(_outputs_ready)
        add_custom_target(${TARGET_NAME})
        return()
    endif()

    set(_stamp "${EDEN_STAMP_DIR}/${TARGET_NAME}.stamp")
    set(_all_outputs "${_stamp}" ${BM_OUTPUTS})

    set(_env_cmd
        ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
    )
    if(NOT BM_HOST_STAGE)
        list(APPEND _env_cmd
            "CC=${EDEN_WRAP_DIR}/cc"
            "CXX=${EDEN_WRAP_DIR}/cxx"
            "TARGET_CLANG=${EDEN_WRAP_DIR}/cc"
        )
    else()
        list(APPEND _env_cmd
            "--unset=CC"
            "--unset=CXX"
            "--unset=TARGET_CLANG"
        )
    endif()

    set(_bmake_args
        ${EDEN_BMAKE}
        -C "${CMAKE_SOURCE_DIR}"
        "-j${EDEN_JOBS}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "ROOT_BINARY_DIR=${EDEN_BUILD_DIR}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${EDEN_SDKROOT}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "HOST_CC=${EDEN_HOST_CC}"
        "HOST_CXX=${EDEN_HOST_CXX}"
        "CC_FOR_BUILD=${EDEN_HOST_CC}"
        "BUILD_CC=${EDEN_HOST_CC}"
        "LLVM_VERSION_MAJOR=${EDEN_LLVM_MAJOR}"
        "LLVM_VERSION_MINOR=${EDEN_LLVM_MINOR}"
        "LLVM_VERSION_PATCH=${EDEN_LLVM_PATCH}"
        "LLVM_VERSION=${EDEN_LLVM_VERSION}"
        "SKIP_STAGE_DEPS=1"
    )
    if(DEFINED BM_TOP_SUBDIR)
        list(APPEND _bmake_args "TOP_SUBDIR=${BM_TOP_SUBDIR}")
    else()
        list(APPEND _bmake_args "TOP_SUBDIR=")
    endif()

    if(BM_EXTRA_TARGETS)
        list(APPEND _bmake_args ${BM_EXTRA_TARGETS})
    else()
        list(APPEND _bmake_args "${BM_STAGE_NAME}")
    endif()

    add_custom_command(
        OUTPUT ${_all_outputs}
        COMMAND ${_env_cmd} ${_bmake_args}
        COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
        DEPENDS ${BM_DEPENDS}
        USES_TERMINAL
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] stage ${TARGET_NAME}"
    )

    add_custom_target(${TARGET_NAME} DEPENDS ${_all_outputs})
endfunction()
