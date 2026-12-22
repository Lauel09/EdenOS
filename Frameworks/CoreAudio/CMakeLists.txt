# SPDX-License-Identifier: MPL-2.0
# CoreAudio.framework -- Multi-client Mach IPC CoreAudio HAL & lock-free RT IOProc engine (P8-MEDIA-2)

add_framework_bundle(CoreAudio
    VERSION A
    INFO_PLIST Info.plist
    HEADERS CoreAudio.h AudioHardware.h CATapDescription.h
)

target_include_directories(CoreAudio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Services/coreaudiod
)
target_sources(CoreAudio PRIVATE AudioHardware.c HALEngine.c CATapDescription.m)
target_compile_options(CoreAudio PRIVATE
    -isysroot${EDEN_SDKROOT}
    -mmacos-version-min=${MACOS_VERSION_MIN}
    -std=c11
    -fblocks
    -Wall
    -Wextra
    -Wno-four-char-constants
)
target_link_libraries(CoreAudio PRIVATE Foundation CoreFoundation objc System)
