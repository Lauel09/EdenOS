# SPDX-License-Identifier: MPL-2.0
# CoreAudio.framework -- Clean-room CoreAudio HAL & real-time IOProc engine (P3-COREAUDIO-HAL)

add_framework_bundle(CoreAudio
    VERSION A
    INFO_PLIST Info.plist
    HEADERS CoreAudio.h AudioHardware.h
)

target_include_directories(CoreAudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_sources(CoreAudio PRIVATE AudioHardware.c HALEngine.c)
target_compile_options(CoreAudio PRIVATE
    -isysroot${RAVYN_SDKROOT}
    -mmacos-version-min=${MACOS_VERSION_MIN}
    -std=c11
    -fblocks
    -Wall
    -Wextra
    -Wno-four-char-constants
)
target_link_libraries(CoreAudio PRIVATE CoreFoundation System)
