# SPDX-License-Identifier: MPL-2.0
# EdenOS wrapper for upstream libwebp 1.6.0 (BSD-3-Clause).
# Used by tools/build-imageio-codecs.sh for dual-arch (arm64 + amd64) cross-builds.

cmake_minimum_required(VERSION 3.16)
project(edenos_libwebp C)

if(NOT DEFINED LIBWEBP_SRC_DIR)
    message(FATAL_ERROR "LIBWEBP_SRC_DIR must point to unpacked libwebp source")
endif()

set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_LIBWEBPMUX ON CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
if(NOT DEFINED WEBP_ENABLE_SIMD)
    set(WEBP_ENABLE_SIMD ON CACHE BOOL "Enable SIMD optimization in libwebp")
endif()
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64" AND NOT WEBP_ENABLE_SIMD)
    # x86_64 Darwin/SysV ABI mandates SSE2 for FP returns; keep AVX2/SSE4.1 off.
    set(FLAG_-mno-sse2 FALSE CACHE INTERNAL "")
endif()

add_subdirectory("${LIBWEBP_SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/libwebp")
