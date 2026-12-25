add_framework(AudioToolbox
    FAT
    CURRENT_VERSION
    VERSION "A"
    SOURCES
        AudioFile.c
        AudioFileStream.c
        AudioConverter.c
        ExtAudioFile.c
        AudioUnit.c
        AudioQueue.c
        AudioServices.c
        FFmpegBridge.c
    DEPENDENCIES
        system
        CoreFoundation
        CoreAudio
)

set(_alac_dir "${CMAKE_SOURCE_DIR}/contrib/alac/codec")
if(DEFINED EDEN_BUILD_DIR AND NOT "${EDEN_BUILD_DIR}" STREQUAL "")
    set(_build_dir "${EDEN_BUILD_DIR}")
else()
    set(_build_dir "${CMAKE_SOURCE_DIR}/../build")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
    set(_arch_tag "amd64")
else()
    set(_arch_tag "arm64")
endif()
if(DEFINED EDEN_SYSROOT AND NOT "${EDEN_SYSROOT}" STREQUAL "")
    set(_sysroot_dir "${EDEN_SYSROOT}")
else()
    set(_sysroot_dir "${_build_dir}/sysroot-${_arch_tag}")
endif()
set(_media_prefix "${_build_dir}/third_party/math-media-${_arch_tag}")
set(_alac_lib     "${_build_dir}/third_party/alac-${_arch_tag}/lib/libalac.a")

target_include_directories(AudioToolbox PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${_alac_dir}"
    "${_media_prefix}/include"
    "${_sysroot_dir}/usr/include"
    "${CMAKE_SOURCE_DIR}/Frameworks/CoreAudio"
    "${CMAKE_SOURCE_DIR}/Frameworks/CoreFoundation"
)

target_compile_options(AudioToolbox PRIVATE
    -std=c11
    -Wno-four-char-constants
)

target_link_directories(AudioToolbox PRIVATE
    "${_sysroot_dir}/usr/lib"
    "${_media_prefix}/lib"
)

target_link_libraries(AudioToolbox PRIVATE
    avformat
    avcodec
    swresample
    avutil
    speexdsp
    samplerate
    opus
    "${_alac_lib}"
    c++
    m
    pthread
)
