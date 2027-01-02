# SPDX-License-Identifier: MPL-2.0
# Layer 4: Desktop, Upstream Monolith, and Full Swift Stack CMake Targets.
#
# Layered cleanly on top of `sysroot` so kernel/libc iteration stays fast while
# `cmake --build --preset <arm64|x86_64> --target desktop` stages the complete
# desktop/upstream/Swift stack (consuming prebuilt-cache.sh archives by default).

if(EDEN_TARGET_ARCH STREQUAL "arm64")
    set(_eden_desktop_arch "arm64")
else()
    set(_eden_desktop_arch "amd64")
endif()

function(eden_add_script_target TARGET_NAME)
    cmake_parse_arguments(SC
        "ARM64_ONLY"
        "SCRIPT;STAMP_NAME;COMMENT"
        "EXTRA_ARGS;DEPENDS"
        ${ARGN}
    )
    if(SC_ARM64_ONLY AND NOT EDEN_TARGET_ARCH STREQUAL "arm64")
        add_custom_target(${TARGET_NAME})
        return()
    endif()
    set(_stamp "${EDEN_STAMP_DIR}/${SC_STAMP_NAME}.stamp")
    set(_shell sh)
    file(STRINGS "${CMAKE_SOURCE_DIR}/tools/${SC_SCRIPT}" _shebang LIMIT_COUNT 1)
    if(_shebang MATCHES "bash")
        set(_shell bash)
    endif()
    add_custom_command(
        OUTPUT "${_stamp}"
        COMMAND ${CMAKE_COMMAND} -E env
            "BUILD_ROOT=${EDEN_BUILD_DIR}"
            "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
            "EDEN_SDKROOT=${EDEN_SDKROOT}"
            "EDEN_SYSROOT=${EDEN_SYSROOT}"
            ${_shell} "${CMAKE_SOURCE_DIR}/tools/${SC_SCRIPT}" --arch "${_eden_desktop_arch}" ${SC_EXTRA_ARGS}
        COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
        DEPENDS
            "${CMAKE_SOURCE_DIR}/tools/${SC_SCRIPT}"
            "${CMAKE_SOURCE_DIR}/tools/lib/prebuilt-cache.sh"
            "${CMAKE_SOURCE_DIR}/tools/lib/toolchain-env.sh"
            ${SC_DEPENDS}
        USES_TERMINAL
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] ${SC_COMMENT}"
    )
    add_custom_target(${TARGET_NAME} DEPENDS "${_stamp}")
endfunction()

# Upstream C/C++ libraries and media/graphics monoliths (prebuilt-cache backed).
eden_add_script_target(eden-upstream-net-crypto
    SCRIPT build-net-crypto-upstream.sh
    STAMP_NAME upstream-net-crypto
    COMMENT "Staging upstream network/crypto libraries"
    DEPENDS sysroot
)
eden_add_script_target(eden-upstream-math-media
    SCRIPT build-math-media-upstream.sh
    STAMP_NAME upstream-math-media
    COMMENT "Staging upstream math/media libraries"
    DEPENDS sysroot
)
eden_add_script_target(eden-accelerate-deps
    SCRIPT build-accelerate-deps.sh
    STAMP_NAME accelerate-deps
    COMMENT "Staging Accelerate dependencies (SLEEF, Eigen)"
    DEPENDS sysroot
)
eden_add_script_target(eden-vimage-deps
    SCRIPT build-vimage-deps.sh
    STAMP_NAME vimage-deps
    COMMENT "Staging vImage dependencies (libyuv)"
    DEPENDS sysroot
)
if(NOT EXISTS "${EDEN_BUILD_DIR}/third_party/math-media-${_eden_desktop_arch}/lib/libopenblas_lp64.a"
   OR NOT EXISTS "${EDEN_BUILD_DIR}/third_party/accelerate-deps-${_eden_desktop_arch}/lib/libsleef.a"
   OR NOT EXISTS "${EDEN_BUILD_DIR}/third_party/vimage-deps-${_eden_desktop_arch}/lib/libyuv.a")
    add_dependencies(Accelerate eden-upstream-math-media eden-accelerate-deps eden-vimage-deps)
endif()
eden_add_script_target(eden-upstream-imageio
    SCRIPT build-imageio-codecs.sh
    STAMP_NAME upstream-imageio
    COMMENT "Staging ImageIO upstream codecs"
    DEPENDS sysroot eden-upstream-math-media
)
eden_add_script_target(eden-upstream-opengl
    SCRIPT build-upstream-opengl.sh
    STAMP_NAME upstream-opengl
    COMMENT "Staging Mesa/Zink OpenGL stack"
    DEPENDS sysroot
)
eden_add_script_target(eden-swiftshader
    SCRIPT build-swiftshader.sh
    STAMP_NAME swiftshader
    COMMENT "Staging SwiftShader Vulkan/GLES software renderer"
    DEPENDS sysroot
)
eden_add_script_target(eden-pdfium
    SCRIPT build-pdfium-upstream.sh
    STAMP_NAME pdfium
    COMMENT "Staging PDFium upstream"
    DEPENDS sysroot
)
eden_add_script_target(eden-pdfkit
    SCRIPT build-pdfkit.sh
    STAMP_NAME pdfkit
    COMMENT "Staging PDFKit framework"
    DEPENDS eden-pdfium
)
eden_add_script_target(eden-jsc
    SCRIPT build-jsc-upstream.sh
    STAMP_NAME jsc
    COMMENT "Staging JavaScriptCore upstream"
    DEPENDS sysroot
)
eden_add_script_target(eden-llvm-libs
    SCRIPT build-llvm-libs.sh
    STAMP_NAME llvm-libs
    COMMENT "Staging target LLVM libraries"
    DEPENDS sysroot
)

# Metal.framework runs on libeden_vkmetal, which links the target LLVM
# libraries and the glslang that build-swiftshader.sh installs.
set(_vkmetal_stamp "${EDEN_STAMP_DIR}/vkmetal.stamp")
file(GLOB_RECURSE _vkmetal_srcs CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/Libraries/VulkanMetal/*"
    "${CMAKE_SOURCE_DIR}/contrib/indium/*")
add_custom_command(
    OUTPUT "${_vkmetal_stamp}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Libraries/VulkanMetal"
        "ARCH=${_eden_desktop_arch}"
        "BUILD=${EDEN_BUILD_DIR}"
        "EDEN_SDKROOT=${EDEN_SDKROOT}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        stage
    COMMAND ${CMAKE_COMMAND} -E touch "${_vkmetal_stamp}"
    DEPENDS ${_vkmetal_srcs} eden-llvm-libs eden-swiftshader
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building libeden_vkmetal"
)
add_custom_target(eden-vkmetal DEPENDS "${_vkmetal_stamp}")
# Metal and MetalKit depend on eden-vkmetal (and its stamp file directly so
# Ninja always builds libeden_vkmetal and stages eden_vkmetal.h before Metal
# compiles, even on warm sysroots).
eden_add_framework_node(Metal               A CoreFoundation Foundation IOSurface QuartzCore eden-vkmetal "${_vkmetal_stamp}")
add_dependencies(Metal framework-class-reexports)
eden_add_framework_node(MetalKit            A CoreFoundation Foundation CoreGraphics ImageIO Metal)
add_dependencies(MetalKit framework-class-reexports)

# Swift overlays and SwiftUI stack.  Base overlays, Combine module,
# Foundation payload and Combine/Observation are built by the clean-graph
# targets in 50-userland-and-probes.cmake (part of sysroot); desktop only adds
# the GUI Layer C overlays on top of the completed sysroot.
eden_add_script_target(eden-swift-overlays
    SCRIPT build-swift-overlays.sh
    STAMP_NAME swift-overlays
    COMMENT "Staging Swift Darwin/Foundation/AppKit overlays"
    EXTRA_ARGS --desktop-only
    DEPENDS sysroot eden-combine-observation Metal
)
# On a clean configure StoreKit is left out of the sysroot because the Swift
# overlays it links do not exist yet; build it after the Foundation overlay.
if(NOT EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftFoundation.dylib")
    add_dependencies(StoreKit eden-swift-foundation-overlay)
endif()

eden_add_script_target(eden-desktop-developertoolssupport
    SCRIPT build-developertoolssupport.sh
    STAMP_NAME desktop-developertoolssupport
    COMMENT "Staging DeveloperToolsSupport.framework"
    DEPENDS eden-swift-foundation-overlay
)
eden_add_script_target(eden-swift-appkit-overlay
    SCRIPT build-swift-appkit-overlay.sh
    STAMP_NAME swift-appkit-overlay
    COMMENT "Staging Swift AppKit overlay (105/105 CotEditor symbols)"
    DEPENDS eden-desktop-developertoolssupport eden-swift-overlays
)
eden_add_script_target(eden-attributegraph
    SCRIPT build-attributegraph.sh
    STAMP_NAME attributegraph
    COMMENT "Staging OpenAttributeGraph"
    DEPENDS eden-combine-observation
)
eden_add_script_target(eden-swiftui
    SCRIPT build-swiftui.sh
    STAMP_NAME swiftui
    COMMENT "Staging SwiftUI + SwiftUICore"
    DEPENDS eden-attributegraph eden-swift-appkit-overlay eden-coretransferable
)
# CoreTransferable links the UniformTypeIdentifiers overlay. Once that exists,
# CoreTransferable is part of the sysroot, which the overlays depend on.
if(NOT EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib")
    add_dependencies(eden-coretransferable eden-swift-overlays)
endif()

# WPE WebKit (dual-arch arm64 + amd64).
eden_add_script_target(eden-wpewebkit-deps
    SCRIPT build-wpewebkit-deps.sh
    STAMP_NAME wpewebkit-deps
    COMMENT "Staging WPE WebKit dependencies"
    DEPENDS sysroot
)
eden_add_script_target(eden-wpewebkit-media
    SCRIPT build-wpewebkit-media.sh
    STAMP_NAME wpewebkit-media
    COMMENT "Staging WPE WebKit media stack"
    DEPENDS eden-wpewebkit-deps
)
eden_add_script_target(eden-wpewebkit
    SCRIPT build-wpewebkit.sh
    STAMP_NAME wpewebkit
    COMMENT "Staging WPE WebKit engine"
    DEPENDS eden-wpewebkit-media
)
# WebKit.framework depends on eden-wpewebkit (and its stamp file directly so
# Ninja always stages WPEPlatformEden headers before WebKit compiles, even on
# warm sysroots).
eden_add_framework_node(WebKit              A CoreFoundation Foundation CFNetwork ImageIO CoreText CoreGraphics AppKit JavaScriptCore IOSurface eden-wpewebkit "${EDEN_STAMP_DIR}/wpewebkit.stamp")
add_dependencies(WebKit framework-class-reexports)
set(_eden_desktop_webkit_deps WebKit)
# The Swift WebKit overlay links WebKit.framework.
add_dependencies(eden-swift-overlays WebKit)

# SkyLightServer compositor (links libvulkan.1 from SwiftShader + CoreUI/HarmonyTheme).
set(_skylightserver_bin "${EDEN_SYSROOT}/System/Library/CoreServices/SkyLightServer")
set(_skylightserver_local "${EDEN_SYSROOT}/usr/local/bin/SkyLightServer")
file(GLOB_RECURSE _skylightserver_srcs CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/CoreServices/SkyLightServer/*.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/SkyLightServer/*.h"
)
add_custom_command(
    OUTPUT "${_skylightserver_bin}" "${_skylightserver_local}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/SkyLightServer"
        "ROOT_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS
        "${CMAKE_SOURCE_DIR}/CoreServices/SkyLightServer/Makefile"
        ${_skylightserver_srcs}
        "${CMAKE_SOURCE_DIR}/CoreServices/cfprefsd/bplist.c"
        "${CMAKE_SOURCE_DIR}/Resources/HarmonyTheme/modern.json"
        "${CMAKE_SOURCE_DIR}/Resources/HarmonyTheme/accents.json"
        "${CMAKE_SOURCE_DIR}/tools/build-harmony-theme.py"
        CoreFoundation IOSurface CoreGraphics CoreText CoreUI
        eden-harmony-theme
        eden-swiftshader
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging SkyLightServer"
)
add_custom_target(eden-skylightserver DEPENDS "${_skylightserver_bin}" "${_skylightserver_local}")

# Desktop background services (eden-wallpaper, eden-auth, cfprefsd, distnoted,
# lsd, pboard, configd, securityd, airportd, diskarbitrationd) + launch plists,
# fonts, and system symbols.
set(_desktop_services_stamp "${EDEN_STAMP_DIR}/desktop-services.stamp")
set(_eden_wallpaper_bin "${EDEN_SYSROOT}/usr/libexec/eden-wallpaper")
add_custom_command(
    OUTPUT "${_desktop_services_stamp}" "${_eden_wallpaper_bin}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "EDEN_SDKROOT=${EDEN_SDKROOT}"
        "EDEN_NINJA_TOOLS=${EDEN_WRAP_DIR}"
        bash "${CMAKE_SOURCE_DIR}/tools/build-desktop-services.sh" "${_eden_desktop_arch}"
    COMMAND ${CMAKE_COMMAND} -E touch "${_desktop_services_stamp}"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/tools/build-desktop-services.sh"
        "${CMAKE_SOURCE_DIR}/BSD/libexec/eden-wallpaper/eden-wallpaper.c"
        "${CMAKE_SOURCE_DIR}/BSD/libexec/eden-auth/eden-auth.c"
        "${CMAKE_SOURCE_DIR}/BSD/libexec/eden-rootgrow/eden-rootgrow.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/cfprefsd/bplist.c"
        sysroot
        CoreFoundation
        CoreGraphics
        ImageIO
        eden-skylightserver
    USES_TERMINAL
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging desktop services + wallpaper helper"
)
add_custom_target(eden-desktop-services DEPENDS "${_desktop_services_stamp}" "${_eden_wallpaper_bin}")

# Everything the desktop image runs. No program in the image uses SwiftUI yet.
add_custom_target(desktop-base
    DEPENDS
        sysroot
        eden-upstream-net-crypto
        eden-upstream-math-media
        eden-upstream-imageio
        eden-upstream-opengl
        eden-swiftshader
        eden-skylightserver
        eden-desktop-services
        eden-pdfkit
        eden-jsc
        eden-llvm-libs
        Accelerate
        Metal
        MetalKit
        eden-swift-appkit-overlay
        StoreKit
        eden-wpewebkit
        ${_eden_desktop_webkit_deps}
)
add_custom_target(desktop DEPENDS desktop-base eden-swiftui)
