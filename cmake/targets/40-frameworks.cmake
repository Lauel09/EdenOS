# SPDX-License-Identifier: MPL-2.0
# Per-framework Ninja DAG targets (each framework is an independent node in
# the unified Ninja graph with explicit outputs and inter-framework edges).

function(_eden_framework_bin_path DEP_NAME OUT_VAR)
    if(DEP_NAME STREQUAL "Foundation" OR DEP_NAME STREQUAL "AppKit")
        set(_ver "C")
    else()
        set(_ver "A")
    endif()
    if(DEP_NAME STREQUAL "SkyLight" OR IS_DIRECTORY "${CMAKE_SOURCE_DIR}/PrivateFrameworks/${DEP_NAME}")
        set(_path "${EDEN_SYSROOT}/System/Library/PrivateFrameworks/${DEP_NAME}.framework/Versions/${_ver}/${DEP_NAME}")
    elseif(DEP_NAME STREQUAL "FSEvents")
        set(_path "${EDEN_SYSROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/${DEP_NAME}.framework/Versions/${_ver}/${DEP_NAME}")
    else()
        set(_path "${EDEN_SYSROOT}/System/Library/Frameworks/${DEP_NAME}.framework/Versions/${_ver}/${DEP_NAME}")
    endif()
    set(${OUT_VAR} "${_path}" PARENT_SCOPE)
endfunction()

# Framework Makefiles receive the configured EdenOS SDK; never override it
# with a source-tree out/amd64-sdk copy.
set(_eden_fw_sdkroot "${EDEN_SDKROOT}")

set(EDEN_FOUNDATION_DEPENDENT_FRAMEWORKS "")

function(eden_add_framework_node NAME VERSION)
    set(_stamp "${EDEN_STAMP_DIR}/fw-${NAME}.stamp")
    set(_subdir "${NAME}")
    if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/PrivateFrameworks/${NAME}")
        set(_subdir "../PrivateFrameworks/${NAME}")
    endif()
    if(NOT NAME STREQUAL "Foundation")
        list(FIND ARGN "Foundation" _foundation_dep_idx)
        if(NOT _foundation_dep_idx EQUAL -1)
            list(APPEND EDEN_FOUNDATION_DEPENDENT_FRAMEWORKS "${NAME}")
            set(EDEN_FOUNDATION_DEPENDENT_FRAMEWORKS
                "${EDEN_FOUNDATION_DEPENDENT_FRAMEWORKS}" PARENT_SCOPE)
        endif()
    endif()
    if(NAME STREQUAL "SkyLight" OR NOT _subdir STREQUAL NAME)
        set(_out_bin "${EDEN_SYSROOT}/System/Library/PrivateFrameworks/${NAME}.framework/Versions/${VERSION}/${NAME}")
    elseif(NAME STREQUAL "FSEvents")
        set(_out_bin "${EDEN_SYSROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/${NAME}.framework/Versions/${VERSION}/${NAME}")
    else()
        set(_out_bin "${EDEN_SYSROOT}/System/Library/Frameworks/${NAME}.framework/Versions/${VERSION}/${NAME}")
    endif()

    set(_fw_src_dir "${CMAKE_SOURCE_DIR}/Frameworks/${NAME}")
    if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/PrivateFrameworks/${NAME}")
        set(_fw_src_dir "${CMAKE_SOURCE_DIR}/PrivateFrameworks/${NAME}")
    endif()
    file(GLOB_RECURSE _fw_srcs CONFIGURE_DEPENDS
        "${_fw_src_dir}/*.c"
        "${_fw_src_dir}/*.m"
        "${_fw_src_dir}/*.mm"
        "${_fw_src_dir}/*.cpp"
        "${_fw_src_dir}/*.h"
        "${_fw_src_dir}/*.defs"
        "${_fw_src_dir}/*.s"
        "${_fw_src_dir}/*.S"
        "${_fw_src_dir}/Makefile"
        "${_fw_src_dir}/*/Makefile"
    )
    if(NAME STREQUAL "SkyLight" OR NAME STREQUAL "CoreGraphics" OR NAME STREQUAL "AppKit")
        list(APPEND _fw_srcs "${CMAKE_SOURCE_DIR}/CoreServices/SkyLightServer/CARenderProto.h")
    endif()

    set(_fw_deps "")
    foreach(_dep IN LISTS ARGN)
        if(NOT EDEN_FORCE_REBUILD_STAGES AND NOT _dep MATCHES "^eden-" AND NOT IS_ABSOLUTE "${_dep}")
            _eden_framework_bin_path("${_dep}" _dep_bin)
            if(EXISTS "${_dep_bin}")
                list(APPEND _fw_deps "${_dep_bin}")
                continue()
            endif()
        endif()
        list(APPEND _fw_deps "${_dep}")
    endforeach()

    add_custom_command(
        OUTPUT "${_stamp}" "${_out_bin}"
        COMMAND ${CMAKE_COMMAND} -E env
            "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
            "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
            "CC=${EDEN_WRAP_DIR}/cc"
            "CXX=${EDEN_WRAP_DIR}/cxx"
            "TARGET_CLANG=${EDEN_WRAP_DIR}/cc"
            ${EDEN_BMAKE}
            -C "${CMAKE_SOURCE_DIR}"
            "-j${EDEN_JOBS}"
            "TARGET_ARCH=${EDEN_TARGET_ARCH}"
            "ROOT_BINARY_DIR=${EDEN_BUILD_DIR}"
            "SYSROOT_DIR=${EDEN_SYSROOT}"
            "EDEN_SDKROOT=${_eden_fw_sdkroot}"
            "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
            "HOST_CC=${EDEN_HOST_CC}"
            "HOST_CXX=${EDEN_HOST_CXX}"
            "LLVM_VERSION_MAJOR=${EDEN_LLVM_MAJOR}"
            "LLVM_VERSION_MINOR=${EDEN_LLVM_MINOR}"
            "LLVM_VERSION_PATCH=${EDEN_LLVM_PATCH}"
            "LLVM_VERSION=${EDEN_LLVM_VERSION}"
            "SKIP_STAGE_DEPS=1"
            "TOP_SUBDIR=Frameworks"
            "FMWK_SUBDIR=${_subdir}"
            Frameworks
        COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
        DEPENDS ${_fw_deps} ${_fw_srcs}
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] framework ${NAME}"
    )

    add_custom_target(${NAME} DEPENDS "${_stamp}" "${_out_bin}")
endfunction()

eden_add_framework_node(CoreFoundation      A eden-liblzma)
eden_add_framework_node(Security            A CoreFoundation)
eden_add_framework_node(CoreServices        A CoreFoundation Security)
eden_add_framework_node(FSEvents            A CoreFoundation CoreServices)
eden_add_framework_node(Network             A CoreFoundation Security)
eden_add_framework_node(SystemConfiguration A CoreFoundation Security)
eden_add_framework_node(CFNetwork           A CoreFoundation CoreServices Security Network SystemConfiguration)
eden_add_framework_node(Foundation          C CoreFoundation CoreServices Network CFNetwork)

eden_add_framework_node(JavaScriptCore      A CoreFoundation Foundation)
eden_add_framework_node(IOSurface           A CoreFoundation Foundation)
eden_add_framework_node(SkyLight            A CoreFoundation Foundation IOSurface)
eden_add_framework_node(OpenGL              A CoreFoundation Foundation IOSurface)
eden_add_framework_node(ColorSync           A CoreFoundation)
eden_add_framework_node(CoreAudio           A CoreFoundation Foundation)
eden_add_framework_node(AudioToolbox        A CoreAudio CoreFoundation)
eden_add_framework_node(AudioUnit           A AudioToolbox)
# Onyx2D links libdav1d (staged by AudioToolbox) and lcms2 (by ColorSync).
eden_add_framework_node(Onyx2D              A CoreFoundation Foundation AudioToolbox ColorSync)
eden_add_framework_node(CoreGraphics        A CoreFoundation Foundation Onyx2D ColorSync SkyLight IOSurface)
eden_add_framework_node(ImageIO             A CoreFoundation Foundation CoreGraphics)
eden_add_framework_node(CoreText            A CoreFoundation Foundation Onyx2D CoreGraphics)
eden_add_framework_node(CoreData            A CoreFoundation Foundation)
eden_add_framework_node(DiskArbitration     A CoreFoundation)
eden_add_framework_node(CoreWLAN            A CoreFoundation Foundation)
eden_add_framework_node(OpenDirectory       A CoreFoundation Foundation)
eden_add_framework_node(OSLog               A CoreFoundation Foundation)
eden_add_framework_node(CoreVideo           A CoreFoundation Foundation CoreGraphics IOSurface OpenGL)
eden_add_framework_node(CoreMedia           A CoreFoundation CoreAudio CoreVideo)
eden_add_framework_node(QuartzCore          A CoreFoundation Foundation CoreGraphics Onyx2D OpenGL CoreText CoreVideo IOSurface SkyLight)
eden_add_framework_node(VideoToolbox        A CoreFoundation CoreMedia CoreVideo IOSurface AudioToolbox)
eden_add_framework_node(AVFAudio            A Foundation CoreFoundation)
eden_add_framework_node(AVFoundation        A Foundation CoreFoundation CoreMedia CoreAudio AudioToolbox CoreVideo VideoToolbox QuartzCore IOSurface CoreGraphics AVFAudio)
eden_add_framework_node(CoreImage           A QuartzCore CoreFoundation Foundation CoreGraphics)
eden_add_framework_node(CoreLocation        A CoreFoundation Foundation)
eden_add_framework_node(LocalAuthentication A CoreFoundation Foundation Security)
eden_add_framework_node(Accessibility       A CoreFoundation Foundation CoreGraphics)
eden_add_framework_node(ScriptingBridge     A CoreFoundation Foundation CoreServices)
eden_add_framework_node(MediaPlayer         A CoreFoundation Foundation CoreGraphics)
eden_add_framework_node(CoreMIDI            A CoreFoundation)
eden_add_framework_node(AddressBook         A Foundation CoreFoundation)
eden_add_framework_node(IOBluetooth         A Foundation CoreFoundation)
eden_add_framework_node(UniformTypeIdentifiers A Foundation CoreFoundation)
eden_add_framework_node(AuthenticationServices A Foundation CoreFoundation)
eden_add_framework_node(Vision              A Foundation CoreFoundation CoreGraphics)
eden_add_framework_node(StoreKit            A Foundation CoreFoundation)
eden_add_framework_node(_StoreKit_SwiftUI   A Foundation CoreFoundation StoreKit)
eden_add_framework_node(AppIntents          A Foundation CoreFoundation)
add_custom_target(eden-appintents DEPENDS AppIntents)
eden_add_framework_node(GameController      A CoreFoundation Foundation)
eden_add_framework_node(CoreHaptics         A CoreFoundation Foundation)
eden_add_framework_node(ForceFeedback       A CoreFoundation)
eden_add_framework_node(CoreBluetooth       A Foundation)
eden_add_framework_node(CoreML              A Foundation)
eden_add_framework_node(SecurityInterface   A Foundation AppKit Security)
eden_add_framework_node(CryptoTokenKit      A Foundation)
eden_add_framework_node(Contacts            A Foundation)
eden_add_framework_node(CoreMediaIO         A CoreFoundation CoreAudio)
eden_add_framework_node(MediaAccessibility  A CoreFoundation CoreGraphics CoreText)
eden_add_framework_node(ScreenCaptureKit    A CoreFoundation Foundation CoreGraphics CoreMedia)
eden_add_framework_node(AVKit               A CoreFoundation Foundation AppKit AVFoundation QuartzCore)
eden_add_framework_node(DeviceCheck         A CoreFoundation Foundation)
eden_add_framework_node(OSAKit              A CoreFoundation Foundation)
# ----------------------------------------------------------------------------
# PrivateFrameworks (single source of truth for all PrivateFrameworks/*)
# ----------------------------------------------------------------------------
if(EDEN_TARGET_ARCH STREQUAL "arm64")
    set(_eden_gmake_fw_arch "arm64")
else()
    set(_eden_gmake_fw_arch "amd64")
endif()

function(_eden_add_gmake_private_framework NAME)
    set(_pfw_stamp "${EDEN_STAMP_DIR}/pfw-${NAME}.stamp")
    set(_pfw_bin "${EDEN_SYSROOT}/System/Library/PrivateFrameworks/${NAME}.framework/Versions/A/${NAME}")
    file(GLOB_RECURSE _pfw_srcs CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/PrivateFrameworks/${NAME}/*")
    set(_pfw_deps ${_pfw_srcs})
    if(NOT EXISTS "${_eden_fw_sdkroot}/usr/lib/libSystem.B.dylib")
        list(APPEND _pfw_deps eden-libraries)
    endif()
    foreach(_dep IN LISTS ARGN)
        list(APPEND _pfw_deps "${_dep}")
    endforeach()
    add_custom_command(
        OUTPUT "${_pfw_stamp}" "${_pfw_bin}"
        COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/PrivateFrameworks/${NAME}"
            "BUILD=${EDEN_BUILD_DIR}"
            "ARCH=${_eden_gmake_fw_arch}"
            "SYSROOT_DIR=${EDEN_SYSROOT}"
            "EDEN_SDKROOT=${_eden_fw_sdkroot}"
        COMMAND ${CMAKE_COMMAND} -E touch "${_pfw_stamp}"
        DEPENDS ${_pfw_deps}
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] private framework ${NAME}"
    )
    add_custom_target(${NAME} DEPENDS "${_pfw_stamp}" "${_pfw_bin}")
endfunction()

eden_add_framework_node(CoreAutoLayout      A CoreFoundation Foundation)
# Post-CoreAutoLayout Foundation relink: CoreAutoLayout links against Foundation,
# so a clean build produces an initial Foundation without CoreAutoLayout
# re-exported. Relink Foundation before AppKit and downstream consumers.
set(_fdn_reexp_stamp "${EDEN_STAMP_DIR}/fw-foundation-reexports.stamp")
add_custom_command(
    OUTPUT "${_fdn_reexp_stamp}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "CC=${EDEN_WRAP_DIR}/cc"
        "CXX=${EDEN_WRAP_DIR}/cxx"
        "TARGET_CLANG=${EDEN_WRAP_DIR}/cc"
        ${EDEN_BMAKE}
        -C "${CMAKE_SOURCE_DIR}"
        "-j${EDEN_JOBS}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "ROOT_BINARY_DIR=${EDEN_BUILD_DIR}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_fw_sdkroot}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "HOST_CC=${EDEN_HOST_CC}"
        "HOST_CXX=${EDEN_HOST_CXX}"
        "LLVM_VERSION_MAJOR=${EDEN_LLVM_MAJOR}"
        "LLVM_VERSION_MINOR=${EDEN_LLVM_MINOR}"
        "LLVM_VERSION_PATCH=${EDEN_LLVM_PATCH}"
        "LLVM_VERSION=${EDEN_LLVM_VERSION}"
        "SKIP_STAGE_DEPS=1"
        "TOP_SUBDIR=Frameworks"
        "FMWK_SUBDIR=foundation-reexports"
        Frameworks
    COMMAND ${CMAKE_COMMAND} -E touch "${_fdn_reexp_stamp}"
    DEPENDS Foundation CoreAutoLayout
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Foundation CoreAutoLayout re-export"
)
add_custom_target(foundation-reexports DEPENDS "${_fdn_reexp_stamp}")

eden_add_framework_node(UIFoundation        A CoreFoundation Foundation)
eden_add_framework_node(CoreUI              A CoreFoundation Foundation CoreGraphics)
eden_add_framework_node(PackageKit          A CoreFoundation Foundation CoreServices JavaScriptCore)
_eden_add_gmake_private_framework(CoreSymbolication CoreFoundation)
add_custom_target(eden-coresymbolication DEPENDS CoreSymbolication)
_eden_add_gmake_private_framework(NetworkStatistics CoreFoundation)
_eden_add_gmake_private_framework(ktrace)
eden_add_framework(CoreUtils
    PRIVATE
    VERSION A
    INSTALL_NAME_DIR "/System/Library/PrivateFrameworks/CoreUtils.framework/Versions/A"
    SRCS
        "PrivateFrameworks/CoreUtils/CoreUtils.c"
        "PrivateFrameworks/CoreUtils/DebugServices.c"
    HEADERS
        "PrivateFrameworks/CoreUtils/CoreUtils.h"
        "PrivateFrameworks/CoreUtils/DebugServices.h"
        "PrivateFrameworks/CoreUtils/CommonServices.h"
    RESOURCES
        "PrivateFrameworks/CoreUtils/Info.plist"
    INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/PrivateFrameworks"
)
eden_add_framework_node(AppKit              C CoreFoundation CoreServices Foundation foundation-reexports SkyLight CoreGraphics CoreText CoreData QuartzCore OpenGL Onyx2D CoreUI UIFoundation CoreAutoLayout ApplicationServices)
eden_add_framework_node(ApplicationServices A CoreGraphics CoreText ImageIO CoreServices ColorSync)
eden_add_framework_node(Carbon              A CoreFoundation CoreServices)
eden_add_framework_node(QuickLook           A CoreFoundation)
eden_add_framework_node(QuickLookUI         A CoreFoundation Foundation AppKit CoreGraphics QuickLook)
eden_add_framework_node(Quartz              A QuickLookUI QuartzCore)
eden_add_framework_node(Cocoa               A AppKit CoreData Foundation ApplicationServices)

# Standalone gmake-based frameworks (parameterized for both arm64 and amd64).
foreach(_gfw IN ITEMS ServiceManagement UserNotifications)
    set(_gfw_stamp "${EDEN_STAMP_DIR}/fw-${_gfw}.stamp")
    set(_gfw_bin "${EDEN_SYSROOT}/System/Library/Frameworks/${_gfw}.framework/Versions/A/${_gfw}")
    add_custom_command(
        OUTPUT "${_gfw_stamp}" "${_gfw_bin}"
        COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Frameworks/${_gfw}"
            "ARCH=${_eden_gmake_fw_arch}"
            "BUILD_ROOT=${EDEN_BUILD_DIR}"
            "SYSROOT_DIR=${EDEN_SYSROOT}"
            "EDEN_SDKROOT=${_eden_fw_sdkroot}"
            install
        COMMAND ${CMAKE_COMMAND} -E touch "${_gfw_stamp}"
        DEPENDS CoreFoundation Foundation
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] framework ${_gfw}"
    )
    add_custom_target(${_gfw} DEPENDS "${_gfw_stamp}" "${_gfw_bin}")
endforeach()

eden_add_framework_node(Accelerate          A)

# Include optional frameworks whose out-of-tree prerequisites are staged in
# later layers (Swift runtime / SwiftUI / VulkanMetal / Accelerate deps / WPE
# WebKit) only when those prerequisites exist so clean-clone cold builds
# (`--target sysroot`) never fail on unbuilt layers.
set(_eden_optional_frameworks "")
# Metal, MetalKit, and WebKit depend on desktop-layer libraries (eden-vkmetal,
# eden-wpewebkit built in 60-desktop-stack.cmake after sysroot), so they are
# defined and built in 60-desktop-stack.cmake rather than eden-frameworks;
# keeping them out of sysroot prevents stale-header races on warm sysroots.
if(EXISTS "${EDEN_BUILD_DIR}/third_party/math-media-${_eden_gmake_fw_arch}/lib/libopenblas_lp64.a"
   AND EXISTS "${EDEN_BUILD_DIR}/third_party/accelerate-deps-${_eden_gmake_fw_arch}/lib/libsleef.a"
   AND EXISTS "${EDEN_BUILD_DIR}/third_party/vimage-deps-${_eden_gmake_fw_arch}/lib/libyuv.a")
    list(APPEND _eden_optional_frameworks Accelerate)
else()
    message(STATUS "[EdenOS/${EDEN_TARGET_ARCH}] Skipping Accelerate in eden-frameworks (third_party math/vImage/Accelerate deps not yet staged)")
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCoreFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftObjectiveC.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswift_Concurrency.dylib")
    list(APPEND _eden_optional_frameworks StoreKit AppIntents)
    if(EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
       AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore")
        list(APPEND _eden_optional_frameworks _StoreKit_SwiftUI)
    endif()
else()
    message(STATUS "[EdenOS/${EDEN_TARGET_ARCH}] Skipping StoreKit/AppIntents/_StoreKit_SwiftUI in eden-frameworks (Swift runtime not yet staged in sysroot)")
endif()

# The per-framework CMake nodes bypass Frameworks/Makefile's top-level
# all: post-link hook, so run framework-class-reexports as its own node after
# Foundation exists.  Foundation's install hook also runs this for a direct
# Foundation build; this node covers CoreFoundation rebuilds, clean --target
# sysroot builds, and every framework that links Foundation.
set(_framework_class_reexports_stamp "${EDEN_STAMP_DIR}/framework-class-reexports.stamp")
add_custom_command(
    OUTPUT "${_framework_class_reexports_stamp}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "CC=${EDEN_WRAP_DIR}/cc"
        "CXX=${EDEN_WRAP_DIR}/cxx"
        "TARGET_CLANG=${EDEN_WRAP_DIR}/cc"
        ${EDEN_BMAKE}
        -C "${CMAKE_SOURCE_DIR}"
        "-j${EDEN_JOBS}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "ROOT_BINARY_DIR=${EDEN_BUILD_DIR}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_fw_sdkroot}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "HOST_CC=${EDEN_HOST_CC}"
        "HOST_CXX=${EDEN_HOST_CXX}"
        "LLVM_VERSION_MAJOR=${EDEN_LLVM_MAJOR}"
        "LLVM_VERSION_MINOR=${EDEN_LLVM_MINOR}"
        "LLVM_VERSION_PATCH=${EDEN_LLVM_PATCH}"
        "LLVM_VERSION=${EDEN_LLVM_VERSION}"
        "SKIP_STAGE_DEPS=1"
        "TOP_SUBDIR=Frameworks"
        framework-class-reexports
    COMMAND ${CMAKE_COMMAND} -E touch "${_framework_class_reexports_stamp}"
    DEPENDS CoreFoundation CoreServices Foundation
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] re-exporting Foundation classes from CoreFoundation and CoreServices"
)
add_custom_target(framework-class-reexports DEPENDS "${_framework_class_reexports_stamp}")
foreach(_fw IN LISTS EDEN_FOUNDATION_DEPENDENT_FRAMEWORKS)
    if(TARGET ${_fw})
        add_dependencies(${_fw} framework-class-reexports)
    endif()
endforeach()

add_custom_target(eden-frameworks DEPENDS
    framework-class-reexports
    foundation-reexports
    CoreFoundation Security CoreServices FSEvents Foundation Onyx2D
    SkyLight IOSurface OpenGL ColorSync CoreGraphics ImageIO CoreText
    CoreData QuartzCore CoreImage CoreLocation LocalAuthentication Accessibility ScriptingBridge MediaPlayer AppKit ApplicationServices Carbon QuickLook QuickLookUI Quartz Cocoa
    CoreAudio AudioToolbox AudioUnit CoreMIDI AddressBook IOBluetooth UniformTypeIdentifiers AuthenticationServices Vision ${_eden_optional_frameworks} GameController CoreHaptics ForceFeedback CoreBluetooth CoreML SecurityInterface CryptoTokenKit Contacts CoreMediaIO MediaAccessibility ScreenCaptureKit AVKit DeviceCheck OSAKit ServiceManagement UserNotifications Network CFNetwork SystemConfiguration CoreVideo CoreMedia VideoToolbox AVFAudio AVFoundation
    CoreAutoLayout UIFoundation CoreUI PackageKit CoreSymbolication NetworkStatistics ktrace DiskArbitration CoreWLAN OpenDirectory OSLog JavaScriptCore
)
