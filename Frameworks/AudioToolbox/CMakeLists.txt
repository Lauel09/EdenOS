# SPDX-License-Identifier: MPL-2.0
# AudioToolbox.framework -- AudioFile, AudioConverter, ExtAudioFile,
# AudioComponent, AudioUnit, and AudioQueue backed by upstream
# Apple macosforge/alac (Apache-2.0) and FFmpeg (LGPL-2.1+, --disable-gpl).

add_framework_bundle(AudioToolbox
    VERSION A
    INFO_PLIST Info.plist
    HEADERS AudioToolbox.h AudioFile.h AudioConverter.h ExtendedAudioFile.h AudioComponent.h AudioUnit.h AudioQueue.h
)

if(CMAKE_OSX_ARCHITECTURES MATCHES "x86_64" OR CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    set(MATH_MEDIA_PREFIX "/Users/ariya/eden-os/build/third_party/math-media-amd64")
else()
    set(MATH_MEDIA_PREFIX "/Users/ariya/eden-os/build/third_party/math-media-arm64")
endif()

target_include_directories(AudioToolbox PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../CoreAudio
    ${MATH_MEDIA_PREFIX}/include
)
target_sources(AudioToolbox PRIVATE
    AudioFile.c
    ALACBridge.cpp
    FFmpegBridge.c
    AudioConverter.c
    ExtAudioFile.c
    AudioUnit.c
    AudioQueue.c
)
target_compile_options(AudioToolbox PRIVATE
    -isysroot${EDEN_SDKROOT}
    -mmacos-version-min=${MACOS_VERSION_MIN}
    $<$<COMPILE_LANGUAGE:C>:-std=c11>
    $<$<COMPILE_LANGUAGE:CXX>:-std=c++17>
    -Wall
    -Wextra
    -Wno-four-char-constants
)
target_link_libraries(AudioToolbox PRIVATE
    ${MATH_MEDIA_PREFIX}/lib/libalac.a
    ${MATH_MEDIA_PREFIX}/lib/libavformat.a
    ${MATH_MEDIA_PREFIX}/lib/libavcodec.a
    ${MATH_MEDIA_PREFIX}/lib/libswresample.a
    ${MATH_MEDIA_PREFIX}/lib/libavutil.a
    CoreAudio
    CoreFoundation
    c++
    m
    System
)
