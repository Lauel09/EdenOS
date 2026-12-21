# SPDX-License-Identifier: MPL-2.0
# EdenOS wrapper for upstream TinyEXR 1.0.13 (BSD-3-Clause).
# Uses in-tree Libraries/zlib (TINYEXR_USE_MINIZ=0, zero duplicate vendoring).

cmake_minimum_required(VERSION 3.16)
project(edenos_tinyexr CXX)

if(NOT DEFINED TINYEXR_SRC_DIR)
    message(FATAL_ERROR "TINYEXR_SRC_DIR must point to unpacked tinyexr source")
endif()
if(NOT DEFINED EDEN_ZLIB_INC_DIR)
    message(FATAL_ERROR "EDEN_ZLIB_INC_DIR must point to EdenOS Libraries/zlib")
endif()

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tinyexr_impl.cc"
"#define TINYEXR_USE_MINIZ 0\n"
"#define TINYEXR_USE_STB_ZLIB 0\n"
"#define TINYEXR_IMPLEMENTATION\n"
"#include <zlib.h>\n"
"#include \"tinyexr.h\"\n"
)

add_library(tinyexr STATIC "${CMAKE_CURRENT_BINARY_DIR}/tinyexr_impl.cc")
target_include_directories(tinyexr PUBLIC "${TINYEXR_SRC_DIR}" "${EDEN_ZLIB_INC_DIR}")
target_compile_definitions(tinyexr PUBLIC TINYEXR_USE_MINIZ=0 TINYEXR_USE_STB_ZLIB=0)

install(TARGETS tinyexr ARCHIVE DESTINATION lib)
install(FILES "${TINYEXR_SRC_DIR}/tinyexr.h" DESTINATION include)
