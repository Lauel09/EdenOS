# SPDX-License-Identifier: MPL-2.0
# Native CMake helper for Apple-compatible .framework bundles (replaces rvn.framework.mk).
#
# Usage:
#   eden_add_framework(MyFramework
#       VERSION A
#       SRCS a.m b.c
#       HEADERS MyFramework.h Foo.h
#       PRIVATE_HEADERS PrivateFoo.h
#       RESOURCES Info.plist
#       PCH_HEADERS <Foundation/Foundation.h>
#       INCLUDE_DIRS ...
#       COMPILE_OPTIONS ...
#       LINK_LIBRARIES ...
#       LINK_OPTIONS ...
#       REEXPORT_FRAMEWORKS ...
#   )

include(CMakeParseArguments)

function(eden_add_framework NAME)
    cmake_parse_arguments(FW
        "PRIVATE"
        "VERSION;INSTALL_NAME_DIR;CURRENT_VERSION;COMPAT_VERSION"
        "SRCS;HEADERS;PRIVATE_HEADERS;RESOURCES;PCH_HEADERS;INCLUDE_DIRS;COMPILE_OPTIONS;LINK_LIBRARIES;LINK_OPTIONS;REEXPORT_FRAMEWORKS;DEPENDS"
        ${ARGN}
    )

    if(NOT FW_VERSION)
        set(FW_VERSION "A")
    endif()
    if(FW_PRIVATE)
        set(_fw_install_subdir "System/Library/PrivateFrameworks")
    else()
        set(_fw_install_subdir "System/Library/Frameworks")
    endif()
    if(NOT FW_INSTALL_NAME_DIR)
        set(FW_INSTALL_NAME_DIR "/${_fw_install_subdir}/${NAME}.framework/Versions/${FW_VERSION}")
    endif()

    set(_fw_dir "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.framework")
    set(_ver_dir "${_fw_dir}/Versions/${FW_VERSION}")
    set(_hdr_stage "${CMAKE_CURRENT_BINARY_DIR}/hdr/${NAME}")

    add_library(${NAME} SHARED ${FW_SRCS})
    set_target_properties(${NAME} PROPERTIES
        PREFIX ""
        SUFFIX ""
        OUTPUT_NAME "${NAME}"
        LIBRARY_OUTPUT_DIRECTORY "${_ver_dir}"
        RUNTIME_OUTPUT_DIRECTORY "${_ver_dir}"
    )

    target_include_directories(${NAME} PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/hdr"
        ${FW_INCLUDE_DIRS}
    )
    target_compile_options(${NAME} PRIVATE
        "-mmacos-version-min=${EDEN_MACOS_VERSION_MIN}"
        ${FW_COMPILE_OPTIONS}
    )
    target_link_options(${NAME} PRIVATE
        "-mmacos-version-min=${EDEN_MACOS_VERSION_MIN}"
        "-Wl,-install_name,${FW_INSTALL_NAME_DIR}/${NAME}"
        ${FW_LINK_OPTIONS}
    )
    if(FW_CURRENT_VERSION)
        target_link_options(${NAME} PRIVATE "-Wl,-current_version,${FW_CURRENT_VERSION}")
    endif()
    if(FW_COMPAT_VERSION)
        target_link_options(${NAME} PRIVATE "-Wl,-compatibility_version,${FW_COMPAT_VERSION}")
    endif()
    foreach(_reexp IN LISTS FW_REEXPORT_FRAMEWORKS)
        target_link_options(${NAME} PRIVATE "-Wl,-reexport_framework,${_reexp}")
    endforeach()
    if(FW_LINK_LIBRARIES)
        target_link_libraries(${NAME} PRIVATE ${FW_LINK_LIBRARIES})
    endif()

    # Optional Precompiled Header (PCH) for dramatic ObjC/C compile speedups.
    if(FW_PCH_HEADERS)
        target_precompile_headers(${NAME} PRIVATE ${FW_PCH_HEADERS})
    endif()

    # Stage flat public headers before compiling objects.
    set(_staged_hdrs "")
    foreach(_h IN LISTS FW_HEADERS)
        get_filename_component(_hname "${_h}" NAME)
        set(_dst "${_hdr_stage}/${_hname}")
        set(_fw_dst "${_ver_dir}/Headers/${_hname}")
        add_custom_command(
            OUTPUT "${_dst}" "${_fw_dst}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_hdr_stage}" "${_ver_dir}/Headers"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/${_h}" "${_dst}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/${_h}" "${_fw_dst}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${_h}"
            COMMENT "Staging header ${NAME}/${_hname}"
        )
        list(APPEND _staged_hdrs "${_dst}" "${_fw_dst}")
    endforeach()
    if(_staged_hdrs)
        add_custom_target(${NAME}_headers DEPENDS ${_staged_hdrs})
        add_dependencies(${NAME} ${NAME}_headers)
    endif()

    # Create Apple framework symlinks and stage into both SDK and sysroot.
    set(_sdk_fw "${EDEN_SDKROOT}/${_fw_install_subdir}/${NAME}.framework")
    set(_sys_fw "${EDEN_SYSROOT}/${_fw_install_subdir}/${NAME}.framework")
    add_custom_command(TARGET ${NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_ver_dir}/Resources" "${_ver_dir}/Headers"
        COMMAND ${CMAKE_COMMAND} -E create_symlink "${FW_VERSION}" "${_fw_dir}/Versions/Current"
        COMMAND ${CMAKE_COMMAND} -E create_symlink "Versions/Current/${NAME}" "${_fw_dir}/${NAME}"
        COMMAND ${CMAKE_COMMAND} -E create_symlink "Versions/Current/Headers" "${_fw_dir}/Headers"
        COMMAND ${CMAKE_COMMAND} -E create_symlink "Versions/Current/Resources" "${_fw_dir}/Resources"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${EDEN_SDKROOT}/${_fw_install_subdir}" "${EDEN_SYSROOT}/${_fw_install_subdir}"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${_sdk_fw}" "${_sys_fw}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${_fw_dir}" "${_sdk_fw}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${_fw_dir}" "${_sys_fw}"
        COMMENT "Installing ${NAME}.framework to SDK and sysroot"
    )

    if(FW_DEPENDS)
        add_dependencies(${NAME} ${FW_DEPENDS})
    endif()
endfunction()
