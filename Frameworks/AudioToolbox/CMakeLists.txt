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
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
    set(_media_prefix "${CMAKE_SOURCE_DIR}/../build/third_party/math-media-amd64")
    set(_sysroot_dir  "${CMAKE_SOURCE_DIR}/../build/sysroot-amd64")
    set(_alac_lib     "${CMAKE_SOURCE_DIR}/../build/third_party/alac-amd64/lib/libalac.a")
else()
    set(_media_prefix "${CMAKE_SOURCE_DIR}/../build/third_party/math-media-arm64")
    set(_sysroot_dir  "${CMAKE_SOURCE_DIR}/../build/sysroot-arm64")
    set(_alac_lib     "${CMAKE_SOURCE_DIR}/../build/third_party/alac-arm64/lib/libalac.a")
endif()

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
