# SPDX-License-Identifier: MPL-2.0
# AudioToolbox.framework -- Clean-room AudioFile, AudioConverter (LPCM/SRC/ALAC),
# ExtAudioFile, AudioComponent, and AudioUnit (P3-AUDIOTOOLBOX)

add_framework_bundle(AudioToolbox
    VERSION A
    INFO_PLIST Info.plist
    HEADERS AudioToolbox.h AudioFile.h AudioConverter.h ExtendedAudioFile.h AudioComponent.h AudioUnit.h
)

target_include_directories(AudioToolbox PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../CoreAudio
)
target_sources(AudioToolbox PRIVATE
    AudioFile.c
    ALACDecoder.c
    AudioConverter.c
    ExtAudioFile.c
    AudioUnit.c
)
target_compile_options(AudioToolbox PRIVATE
    -isysroot${RAVYN_SDKROOT}
    -mmacos-version-min=${MACOS_VERSION_MIN}
    -std=c11
    -Wall
    -Wextra
    -Wno-four-char-constants
)
target_link_libraries(AudioToolbox PRIVATE CoreAudio CoreFoundation m System)
