# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Host-runnable compiler detection shared by EdenCommon, EdenExternal and the
# x86_64 CMake toolchain.  "arm64-runnable" means runnable on this host:
#   Darwin: lipo-validated arm64/arm64e Mach-O slice.
#   Linux:  host-native ELF executable matching the host machine architecture
#           (no lipo is required or consulted).
# CMAKE_HOST_SYSTEM_NAME/PROCESSOR are set by CMake; script-mode fixture tests
# may set them before including this module.

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    if(NOT DEFINED EDEN_HOST_LIPO OR NOT EXISTS "${EDEN_HOST_LIPO}")
        find_program(EDEN_HOST_LIPO NAMES lipo HINTS /usr/bin NO_CMAKE_FIND_ROOT_PATH)
    endif()
    if(NOT EDEN_HOST_LIPO)
        message(FATAL_ERROR "lipo is required on Darwin to validate the host-runnable EdenOS clang driver")
    endif()
    function(_eden_binary_is_host_runnable _path _out)
        set(${_out} FALSE PARENT_SCOPE)
        if(NOT EXISTS "${_path}" OR IS_DIRECTORY "${_path}")
            return()
        endif()
        execute_process(
            COMMAND "${EDEN_HOST_LIPO}" -archs "${_path}"
            OUTPUT_VARIABLE _archs
            ERROR_QUIET
            RESULT_VARIABLE _rc
        )
        if(_rc EQUAL 0)
            string(STRIP "${_archs}" _archs)
            if(_archs MATCHES "(^|[ \n])arm64e?($|[ \n])")
                set(${_out} TRUE PARENT_SCOPE)
            endif()
        endif()
    endfunction()
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
        set(_eden_host_elf_machine "003e")
    elseif(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
        set(_eden_host_elf_machine "00b7")
    else()
        set(_eden_host_elf_machine "")
    endif()
    function(_eden_binary_is_host_runnable _path _out)
        set(${_out} FALSE PARENT_SCOPE)
        if(NOT EXISTS "${_path}" OR IS_DIRECTORY "${_path}")
            return()
        endif()
        file(READ "${_path}" _hex LIMIT 20 HEX)
        string(TOLOWER "${_hex}" _hex)
        string(REGEX REPLACE "[ \t\n\r]" "" _hex "${_hex}")
        string(LENGTH "${_hex}" _hexlen)
        if(_hexlen LESS 40 OR NOT _hex MATCHES "^7f454c46")
            return()
        endif()
        string(SUBSTRING "${_hex}" 8 2 _class)
        string(SUBSTRING "${_hex}" 10 2 _data)
        string(SUBSTRING "${_hex}" 32 2 _et0)
        string(SUBSTRING "${_hex}" 34 2 _et1)
        string(SUBSTRING "${_hex}" 36 2 _em0)
        string(SUBSTRING "${_hex}" 38 2 _em1)
        if(_data STREQUAL "01")
            set(_etype "${_et1}${_et0}")
            set(_mach "${_em1}${_em0}")
        elseif(_data STREQUAL "02")
            set(_etype "${_et0}${_et1}")
            set(_mach "${_em0}${_em1}")
        else()
            return()
        endif()
        if((_etype STREQUAL "0002" OR _etype STREQUAL "0003")
           AND _eden_host_elf_machine AND _mach STREQUAL _eden_host_elf_machine)
            set(${_out} TRUE PARENT_SCOPE)
        endif()
    endfunction()
else()
    function(_eden_binary_is_host_runnable _path _out)
        set(${_out} FALSE PARENT_SCOPE)
    endfunction()
endif()

# Compatibility name: the rule is host-runnable.
function(_eden_clang_is_arm64_runnable _path _out)
    _eden_binary_is_host_runnable("${_path}" _ok)
    set(${_out} "${_ok}" PARENT_SCOPE)
endfunction()
