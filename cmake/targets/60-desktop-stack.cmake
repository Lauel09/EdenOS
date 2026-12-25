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

# Swift overlays and SwiftUI stack.
eden_add_script_target(eden-swift-overlays
    SCRIPT build-swift-overlays.sh
    STAMP_NAME swift-overlays
    COMMENT "Staging Swift Darwin/Foundation/AppKit overlays"
    DEPENDS sysroot
)
eden_add_script_target(eden-swift-foundation-overlay
    SCRIPT build-swift-foundation-overlay.sh
    STAMP_NAME swift-foundation-overlay
    COMMENT "Staging Swift Foundation overlay"
    DEPENDS eden-swift-overlays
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
    DEPENDS eden-desktop-developertoolssupport
)
eden_add_script_target(eden-combine-observation
    SCRIPT build-combine-observation.sh
    STAMP_NAME combine-observation
    COMMENT "Staging Combine + Observation Swift frameworks"
    DEPENDS eden-swift-foundation-overlay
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
    DEPENDS eden-attributegraph eden-swift-appkit-overlay
)

# WPE WebKit (arm64-only until arm64 gate passes, per workspace policy).
eden_add_script_target(eden-wpewebkit-deps
    ARM64_ONLY
    SCRIPT build-wpewebkit-deps.sh
    STAMP_NAME wpewebkit-deps
    COMMENT "Staging WPE WebKit dependencies"
    DEPENDS sysroot
)
eden_add_script_target(eden-wpewebkit-media
    ARM64_ONLY
    SCRIPT build-wpewebkit-media.sh
    STAMP_NAME wpewebkit-media
    COMMENT "Staging WPE WebKit media stack"
    DEPENDS eden-wpewebkit-deps
)
eden_add_script_target(eden-wpewebkit
    ARM64_ONLY
    SCRIPT build-wpewebkit.sh
    STAMP_NAME wpewebkit
    COMMENT "Staging WPE WebKit engine"
    DEPENDS eden-wpewebkit-media
)
# WPE WebKit is arm64-only. On a clean arm64 sysroot WebKit.framework is left
# out of eden-frameworks until the engine exists; build it after eden-wpewebkit.
set(_eden_desktop_webkit_deps "")
if(EDEN_TARGET_ARCH STREQUAL "arm64")
    set(_eden_desktop_webkit_deps WebKit)
    if(NOT EXISTS "${EDEN_SYSROOT}/usr/lib/libWPEWebKit-2.0.dylib")
        add_dependencies(WebKit eden-wpewebkit)
    endif()
endif()

add_custom_target(desktop
    DEPENDS
        sysroot
        eden-upstream-net-crypto
        eden-upstream-math-media
        eden-upstream-imageio
        eden-upstream-opengl
        eden-swiftshader
        eden-pdfkit
        eden-jsc
        eden-llvm-libs
        eden-swift-appkit-overlay
        eden-swiftui
        StoreKit
        eden-wpewebkit
        ${_eden_desktop_webkit_deps}
)
