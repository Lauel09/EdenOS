# SPDX-License-Identifier: MPL-2.0
# EdenOS wrapper for upstream libavif 1.4.2 (BSD-2-Clause).
# Configured with -DAVIF_CODEC_DAV1D=SYSTEM -DAVIF_LIBYUV=OFF to reuse
# the already-staged sysroot libdav1d.7.dylib (zero duplicate vendoring).

cmake_minimum_required(VERSION 3.16)
project(edenos_libavif C)

if(NOT DEFINED LIBAVIF_SRC_DIR)
    message(FATAL_ERROR "LIBAVIF_SRC_DIR must point to unpacked libavif source")
endif()

set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
set(AVIF_CODEC_DAV1D "SYSTEM" CACHE STRING "" FORCE)
set(AVIF_LIBYUV "OFF" CACHE STRING "" FORCE)
set(AVIF_LIBSHARPYUV "OFF" CACHE STRING "" FORCE)
set(AVIF_BUILD_APPS OFF CACHE BOOL "" FORCE)
set(AVIF_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(AVIF_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(AVIF_BUILD_MAN_PAGES OFF CACHE BOOL "" FORCE)
set(AVIF_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
set(AVIF_ENABLE_GTEST OFF CACHE BOOL "" FORCE)

add_subdirectory("${LIBAVIF_SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/libavif")
