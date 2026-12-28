# SPDX-License-Identifier: MPL-2.0
# Native CMake + Ninja + ccache targets for WindowServer, guest probes,
# zsh, and sysroot corpus staging (folding B2 / A12 / A13 / A14 into one graph).

# Helper for native guest probe executables installed into ${EDEN_SYSROOT}/usr/local/bin
function(eden_add_guest_probe NAME)
    cmake_parse_arguments(GP
        "OBJC_ARC;OBJC_EXCEPTIONS;BLOCKS;NO_BUILTIN;CFSTRINGS"
        ""
        "SRCS;INCLUDE_DIRS;COMPILE_OPTIONS;LINK_OPTIONS;FRAMEWORKS;DEPENDS"
        ${ARGN}
    )

    add_executable(${NAME} ${GP_SRCS})
    set_target_properties(${NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${EDEN_SYSROOT}/usr/local/bin"
    )
    target_compile_options(${NAME} PRIVATE
        "-mmacos-version-min=${EDEN_MACOS_VERSION_MIN}"
        "--sysroot=${EDEN_SDKROOT}"
        -Wno-deprecated-declarations
        ${GP_COMPILE_OPTIONS}
    )
    if(GP_OBJC_ARC)
        target_compile_options(${NAME} PRIVATE -fobjc-arc)
    endif()
    if(GP_OBJC_EXCEPTIONS)
        target_compile_options(${NAME} PRIVATE -fobjc-exceptions)
    endif()
    if(GP_BLOCKS)
        target_compile_options(${NAME} PRIVATE -fblocks)
    endif()
    if(GP_NO_BUILTIN)
        target_compile_options(${NAME} PRIVATE -fno-builtin)
    endif()
    if(GP_CFSTRINGS)
        target_compile_options(${NAME} PRIVATE -fconstant-cfstrings)
    endif()
    if(GP_INCLUDE_DIRS)
        target_include_directories(${NAME} PRIVATE ${GP_INCLUDE_DIRS})
    endif()

    target_link_options(${NAME} PRIVATE
        "-mmacos-version-min=${EDEN_MACOS_VERSION_MIN}"
        "--sysroot=${EDEN_SDKROOT}"
        "--ld-path=${CMAKE_LINKER}"
        "-F${EDEN_SYSROOT}/System/Library/Frameworks"
        "-F${EDEN_SDKROOT}/System/Library/Frameworks"
        ${GP_LINK_OPTIONS}
    )
    foreach(_fw IN LISTS GP_FRAMEWORKS)
        target_link_options(${NAME} PRIVATE "SHELL:-framework ${_fw}")
    endforeach()
    if(GP_DEPENDS)
        add_dependencies(${NAME} ${GP_DEPENDS})
    endif()
endfunction()

# ----------------------------------------------------------------------------
# Guest Probes (native CMake + Ninja + ccache, depfile-tracked)
# ----------------------------------------------------------------------------
eden_add_guest_probe(cftest
    CFSTRINGS
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/cftest.c"
    FRAMEWORKS CoreFoundation
    DEPENDS CoreFoundation
)

eden_add_guest_probe(rngtest
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/rngtest.c"
    DEPENDS eden-libraries
)

eden_add_guest_probe(xpctest
    BLOCKS
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/xpctest.c"
    DEPENDS eden-libraries
)

eden_add_guest_probe(mathtest
    NO_BUILTIN
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/mathtest.c"
    DEPENDS eden-libraries
)

eden_add_guest_probe(fdntest
    OBJC_EXCEPTIONS
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/fdntest.m"
    FRAMEWORKS Foundation
    DEPENDS Foundation
)

eden_add_guest_probe(d14fbtest
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/d14fbtest.c"
    DEPENDS eden-libraries
)

eden_add_guest_probe(d16fbprobe
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/d16fbprobe.c"
    DEPENDS eden-libraries
)

eden_add_guest_probe(evdevtest
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/evdevtest.c"
    DEPENDS eden-libraries
)

eden_add_guest_probe(d14drawtest
    OBJC_ARC OBJC_EXCEPTIONS
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/d14drawtest.m"
    FRAMEWORKS Foundation CoreGraphics Onyx2D CoreFoundation
    DEPENDS Foundation CoreGraphics Onyx2D CoreFoundation
)

eden_add_guest_probe(d16appkit
    OBJC_ARC OBJC_EXCEPTIONS
    SRCS "${CMAKE_SOURCE_DIR}/tools/tests/d16appkit.m"
    INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/Frameworks"
    FRAMEWORKS Foundation AppKit CoreFoundation
    DEPENDS Foundation AppKit CoreFoundation
)

set(_eden_b2_probes "")
if(EXISTS "${CMAKE_SOURCE_DIR}/tools/tests/B2-sectrust-probe.c")
    eden_add_guest_probe(B2-sectrust-probe
        SRCS "${CMAKE_SOURCE_DIR}/tools/tests/B2-sectrust-probe.c"
        FRAMEWORKS Security CoreFoundation
        LINK_OPTIONS "-Wl,-rpath,/System/Library/Frameworks/Security.framework/Versions/A"
        DEPENDS Security CoreFoundation
    )
    list(APPEND _eden_b2_probes B2-sectrust-probe)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tools/tests/B2-csload-probe.c")
    eden_add_guest_probe(B2-csload-probe
        SRCS "${CMAKE_SOURCE_DIR}/tools/tests/B2-csload-probe.c"
        DEPENDS CoreServices Security
    )
    list(APPEND _eden_b2_probes B2-csload-probe)
endif()

# ----------------------------------------------------------------------------
# WindowServer (native CMake + Ninja + ccache) + WindowServer.app bundle
# ----------------------------------------------------------------------------
set(_ws_src "${CMAKE_SOURCE_DIR}/CoreServices/WindowServer")
file(REAL_PATH "${CMAKE_SOURCE_DIR}" _eden_src_real)
set(_ws_obj "${CMAKE_BINARY_DIR}/bmake-obj${_eden_src_real}/CoreServices/WindowServer")
set(_ws_misc "${CMAKE_BINARY_DIR}/bmake-obj${_eden_src_real}/Libraries/MiscLibs")
set(_appkit_hdr "${CMAKE_BINARY_DIR}/bmake-obj${_eden_src_real}/Frameworks/AppKit/hdr")

set(_eden_has_ws FALSE)
if(EXISTS "${_ws_src}/main.m")
    set(_eden_has_ws TRUE)
    add_executable(WindowServer
        "${_ws_src}/main.m"
        "${_ws_src}/WindowServer.m"
        "${_ws_src}/WSInput.m"
        "${_ws_src}/WSDisplay.m"
        "${_ws_src}/BSDFramebuffer.m"
        "${_ws_src}/WSAppRecord.m"
        "${_ws_src}/WSWindowRecord.m"
    )
    set_target_properties(WindowServer PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${EDEN_SYSROOT}/usr/local/bin"
    )
    target_include_directories(WindowServer PRIVATE
        "${_ws_src}"
        "${_ws_src}/libinput/src"
        "${_ws_src}/libinput/include"
        "${CMAKE_SOURCE_DIR}/Frameworks"
        "${_ws_src}/libxkbcommon/include"
        "${CMAKE_SOURCE_DIR}/CoreServices"
        "${CMAKE_SOURCE_DIR}/Frameworks/Foundation/Headers"
        "${_appkit_hdr}"
    )
    target_compile_options(WindowServer PRIVATE
        -fobjc-arc -fobjc-exceptions -g -D__WSRPC -D__ravynos__ -pthread
        "-mmacos-version-min=${EDEN_MACOS_VERSION_MIN}"
        "--sysroot=${EDEN_SDKROOT}"
    )
    target_link_options(WindowServer PRIVATE
        "-mmacos-version-min=${EDEN_MACOS_VERSION_MIN}"
        "--sysroot=${EDEN_SDKROOT}"
        "--ld-path=${CMAKE_LINKER}"
        -pthread
        "-F${EDEN_SYSROOT}/System/Library/Frameworks"
        "${_ws_obj}/libinput/libinput.a"
        "${_ws_obj}/libinput/libquirks.a"
        "${_ws_obj}/libinput/libinput-util.a"
        "${_ws_obj}/libinput/libfilter.a"
        "${_ws_obj}/libevdev/libevdev.a"
        "${_ws_obj}/mtdev/libmtdev.a"
        "${_ws_misc}/libepoll.a"
        "${_ws_misc}/libudev.a"
        "${_ws_misc}/libxkbcommon-stub.a"
        "SHELL:-framework AppKit" "SHELL:-framework Foundation"
        "SHELL:-framework CoreGraphics" "SHELL:-framework Onyx2D"
        "SHELL:-framework CoreFoundation" -lobjc -lSystem -lm
    )
    add_dependencies(WindowServer eden-libraries AppKit Foundation CoreGraphics Onyx2D CoreFoundation)

    set(_ws_app "${EDEN_SYSROOT}/System/Library/CoreServices/WindowServer.app")
    add_custom_command(
        OUTPUT "${_ws_app}/Contents/MacOS/WindowServer"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${_ws_app}/Contents/MacOS"
            "${_ws_app}/Contents/Resources"
            "${EDEN_SYSROOT}/System/Library/LaunchDaemons"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EDEN_SYSROOT}/usr/local/bin/WindowServer"
            "${_ws_app}/Contents/MacOS/WindowServer"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_ws_src}/Info.plist"
            "${_ws_app}/Contents/Info.plist"
        COMMAND /bin/sh -c "cp -f '${_ws_src}/Icon.png' '${_ws_src}'/Cursors/*.png '${_ws_src}'/Decorations/*.png '${_ws_src}'/libinput/quirks/* '${_ws_app}/Contents/Resources/'"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/tools/tests/org.eden.d16ws-app.plist"
            "${EDEN_SYSROOT}/System/Library/LaunchDaemons/org.eden.d16ws-app.plist"
        DEPENDS WindowServer
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Assembling WindowServer.app"
    )
    add_custom_target(WindowServer-app DEPENDS "${_ws_app}/Contents/MacOS/WindowServer")
endif()

# ----------------------------------------------------------------------------
# zsh + C27 corpus staging
# ----------------------------------------------------------------------------
eden_add_bmake_stage(eden-zsh
    STAGE_NAME zsh
    OUTPUTS "${EDEN_SYSROOT}/bin/zsh"
    DEPENDS eden-bsd
)

set(_c27_stamp "${EDEN_STAMP_DIR}/c27-stage.stamp")
if(EXISTS "${CMAKE_SOURCE_DIR}/tools/tests/C27-stage.sh")
    add_custom_command(
        OUTPUT "${_c27_stamp}"
        COMMAND /bin/sh "${CMAKE_SOURCE_DIR}/tools/tests/C27-stage.sh" "${EDEN_SYSROOT}" "${EDEN_TARGET_ARCH}" --corpus
        COMMAND ${CMAKE_COMMAND} -E touch "${_c27_stamp}"
        DEPENDS eden-bsd
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Staging C27 corpus"
    )
else()
    add_custom_command(
        OUTPUT "${_c27_stamp}"
        COMMAND ${CMAKE_COMMAND} -E touch "${_c27_stamp}"
        DEPENDS eden-bsd
    )
endif()
add_custom_target(eden-c27-stage DEPENDS "${_c27_stamp}")

# ----------------------------------------------------------------------------
# Harmony System Applications (Pulse.app, Beacon.app) -- dual-arch staged
# ----------------------------------------------------------------------------
if(EDEN_TARGET_ARCH STREQUAL "x86_64")
    set(_eden_app_arch "amd64")
else()
    set(_eden_app_arch "${EDEN_TARGET_ARCH}")
endif()

set(_sysmond_bin "${EDEN_SYSROOT}/usr/libexec/eden-sysmond")
set(_sysmond_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/org.edenos.sysmond.plist")
add_custom_command(
    OUTPUT "${_sysmond_bin}" "${_sysmond_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/sysmond"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        stage-arch
    DEPENDS
        "${CMAKE_SOURCE_DIR}/CoreServices/sysmond/Makefile"
        "${CMAKE_SOURCE_DIR}/CoreServices/sysmond/main.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/sysmond/sysmond_proto.h"
        "${CMAKE_SOURCE_DIR}/SystemLibrary/LaunchDaemons/org.edenos.sysmond.plist"
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging eden-sysmond"
)
add_custom_target(eden-sysmond DEPENDS "${_sysmond_bin}" "${_sysmond_plist}")

set(_pulse_bin "${EDEN_SYSROOT}/System/Applications/Pulse.app/Contents/MacOS/Pulse")
add_custom_command(
    OUTPUT "${_pulse_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Applications/Pulse"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        stage-arch
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/Makefile"
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/PLMetrics.h"
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/PLMetrics.m"
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/PLThemeAndViews.h"
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/PLThemeAndViews.m"
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/PLAppController.m"
        "${CMAKE_SOURCE_DIR}/Applications/Pulse/Info.plist"
        "${CMAKE_SOURCE_DIR}/CoreServices/sysmond/sysmond_proto.h"
        eden-sysmond
        Cocoa
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging Pulse.app"
)
add_custom_target(eden-app-pulse DEPENDS "${_pulse_bin}")

set(_beacon_bin "${EDEN_SYSROOT}/System/Applications/Beacon.app/Contents/MacOS/Beacon")
add_custom_command(
    OUTPUT "${_beacon_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Applications/Beacon"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        stage-arch
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Applications/Beacon/Makefile"
        "${CMAKE_SOURCE_DIR}/Applications/Beacon/BCSearchEngine.m"
        "${CMAKE_SOURCE_DIR}/Applications/Beacon/BCAppController.m"
        "${CMAKE_SOURCE_DIR}/Applications/Beacon/Info.plist"
        Cocoa
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging Beacon.app"
)
add_custom_target(eden-app-beacon DEPENDS "${_beacon_bin}")

set(_sysinfo_bin "${EDEN_SYSROOT}/System/Applications/Utilities/System Information.app/Contents/MacOS/System Information")
add_custom_command(
    OUTPUT "${_sysinfo_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Applications/SystemInformation"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        stage-arch
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/Makefile"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/main.m"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIAppDelegate.h"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIAppDelegate.m"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIHardwareModel.h"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIHardwareModel.m"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIIconFactory.h"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIIconFactory.m"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SILayoutMetrics.h"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIMainWindowController.h"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/SIMainWindowController.m"
        "${CMAKE_SOURCE_DIR}/Applications/SystemInformation/Info.plist"
        Cocoa
        CoreAudio
        CoreWLAN
        framework-class-reexports
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging System Information.app"
)
add_custom_target(eden-app-system-information DEPENDS "${_sysinfo_bin}")

set(_sys_settings_bin "${EDEN_SYSROOT}/System/Applications/System Settings.app/Contents/MacOS/System Settings")
add_custom_command(
    OUTPUT "${_sys_settings_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "stage-${_eden_app_arch}"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/Makefile"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/main.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/SSTheme.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/SSBackend.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/SSPaneViews.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/SSAppController.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemSettings/Info.plist"
        Cocoa
        CoreAudio
        SystemConfiguration
        CoreWLAN
        QuartzCore
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging System Settings.app"
)
add_custom_target(eden-app-system-settings DEPENDS "${_sys_settings_bin}")

set(_atlas_bin "${EDEN_SYSROOT}/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas")
set(_atlas_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLWindowGeometry.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLFileModel.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLFileModel.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLFileOps.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLFileOps.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLSidebarView.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLSidebarView.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLInspectorPanel.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLInspectorPanel.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLBrowserController.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FLBrowserController.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/FilerMain.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Filer/Info.plist"
)
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa")
    list(APPEND _atlas_deps Cocoa QuartzCore)
endif()
add_custom_command(
    OUTPUT "${_atlas_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/Filer"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        stage-arch
    DEPENDS ${_atlas_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging Atlas.app (Filer.app)"
)
add_custom_target(eden-app-atlas DEPENDS "${_atlas_bin}")

set(_ipconfigd_bin "${EDEN_SYSROOT}/usr/libexec/eden-ipconfigd")
set(_ipconfigd_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/org.eden.ipconfigd.plist")
add_custom_command(
    OUTPUT "${_ipconfigd_bin}" "${_ipconfigd_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/SysApps/ipconfigd"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "EDEN_ARCH=${_eden_app_arch}"
        install
    DEPENDS
        "${CMAKE_SOURCE_DIR}/SysApps/ipconfigd/Makefile"
        "${CMAKE_SOURCE_DIR}/SysApps/ipconfigd/eden-ipconfigd.c"
        "${CMAKE_SOURCE_DIR}/SystemLibrary/LaunchDaemons/org.eden.ipconfigd.plist"
        CoreFoundation
        SystemConfiguration
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging eden-ipconfigd"
)
add_custom_target(eden-ipconfigd DEPENDS "${_ipconfigd_bin}" "${_ipconfigd_plist}")

set(_configd_bin "${EDEN_SYSROOT}/usr/libexec/configd")
set(_configd_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.SystemConfiguration.configd.plist")
add_custom_command(
    OUTPUT "${_configd_bin}" "${_configd_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/SysApps/configd"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "EDEN_ARCH=${_eden_app_arch}"
        install
    DEPENDS
        "${CMAKE_SOURCE_DIR}/SysApps/configd/Makefile"
        "${CMAKE_SOURCE_DIR}/SysApps/configd/configd.c"
        "${CMAKE_SOURCE_DIR}/Frameworks/SystemConfiguration/config.defs"
        "${CMAKE_SOURCE_DIR}/Frameworks/SystemConfiguration/config_types.h"
        "${CMAKE_SOURCE_DIR}/SystemLibrary/LaunchDaemons/com.apple.SystemConfiguration.configd.plist"
        CoreFoundation
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging configd"
)
add_custom_target(eden-configd DEPENDS "${_configd_bin}" "${_configd_plist}")

set(_ifnamer_bin "${EDEN_SYSROOT}/usr/libexec/ravyn-ifnamer")
set(_ifnamer_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/org.ravyn.ifnamer.plist")
add_custom_command(
    OUTPUT "${_ifnamer_bin}" "${_ifnamer_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Kernel/Extensions/IONetworkingFamily/ifnamer"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "EDEN_ARCH=${_eden_app_arch}"
        install
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Kernel/Extensions/IONetworkingFamily/ifnamer/Makefile"
        "${CMAKE_SOURCE_DIR}/Kernel/Extensions/IONetworkingFamily/ifnamer/eden-ifnamer.c"
        "${CMAKE_SOURCE_DIR}/SystemLibrary/LaunchDaemons/org.ravyn.ifnamer.plist"
        CoreFoundation
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging ravyn-ifnamer"
)
add_custom_target(eden-ifnamer DEPENDS "${_ifnamer_bin}" "${_ifnamer_plist}")

# ----------------------------------------------------------------------------
# Dual-arch core system libraries & userland (libsandbox, libcups, login, mDNSResponder)
# ----------------------------------------------------------------------------
# Userland/tool Makefiles receive the configured EdenOS SDK; never override it
# with a source-tree out/amd64-sdk copy.
set(_eden_target_sdkroot "${EDEN_SDKROOT}")

set(_mdns_src "${CMAKE_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder")
set(_mdns_bin "${EDEN_SYSROOT}/usr/sbin/mDNSResponder")
set(_mdns_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.mDNSResponder.plist")
set(_mdns_deps
    "${CMAKE_SOURCE_DIR}/SysApps/mDNSResponder/Makefile"
    "${CMAKE_SOURCE_DIR}/SystemLibrary/LaunchDaemons/com.apple.mDNSResponder.plist"
    "${_mdns_src}/mDNSCore/mDNS.c"
    "${_mdns_src}/mDNSCore/DNSCommon.c"
    "${_mdns_src}/mDNSCore/uDNS.c"
    "${_mdns_src}/mDNSCore/CryptoAlg.c"
    "${_mdns_src}/mDNSCore/DNSDigest.c"
    "${_mdns_src}/mDNSPosix/mDNSPosix.c"
    "${_mdns_src}/mDNSPosix/mDNSUNP.c"
    "${_mdns_src}/mDNSPosix/PosixDaemon.c"
    "${_mdns_src}/mDNSPosix/posix_utilities.c"
    "${_mdns_src}/mDNSShared/uds_daemon.c"
    "${_mdns_src}/mDNSShared/dnssd_ipc.c"
    "${_mdns_src}/mDNSShared/mDNSDebug.c"
    "${_mdns_src}/mDNSShared/ClientRequests.c"
    "${_mdns_src}/mDNSShared/PlatformCommon.c"
    "${_mdns_src}/mDNSShared/GenLinkedList.c"
    "${_mdns_src}/mDNSShared/dns_sd.h"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _mdns_deps eden-libraries)
endif()
add_custom_command(
    OUTPUT "${_mdns_bin}" "${_mdns_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/SysApps/mDNSResponder"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "EDEN_ARCH=${_eden_app_arch}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        install
    DEPENDS ${_mdns_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging mDNSResponder"
)
add_custom_target(eden-mdnsresponder DEPENDS "${_mdns_bin}" "${_mdns_plist}")

set(_fseventsd_bin "${EDEN_SYSROOT}/usr/libexec/fseventsd")
set(_fseventsd_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.fseventsd.plist")
set(_fseventsd_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd/main.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd/journal.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd/journal.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd/fseventsd_proto.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd/com.apple.fseventsd.plist"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _fseventsd_deps eden-libraries)
endif()
add_custom_command(
    OUTPUT "${_fseventsd_bin}" "${_fseventsd_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/fseventsd"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        install
    DEPENDS ${_fseventsd_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging fseventsd"
)
add_custom_target(eden-fseventsd DEPENDS "${_fseventsd_bin}" "${_fseventsd_plist}")

set(_usernoted_bin "${EDEN_SYSROOT}/System/Library/CoreServices/usernoted")
set(_usernoted_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.usernoted.plist")
set(_usernoted_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/usernoted/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/usernoted/main.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/usernoted/store.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/usernoted/store.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/usernoted/usernoted_proto.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/usernoted/com.apple.usernoted.plist"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _usernoted_deps eden-libraries)
endif()
add_custom_command(
    OUTPUT "${_usernoted_bin}" "${_usernoted_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/usernoted"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        install
    DEPENDS ${_usernoted_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging usernoted"
)
add_custom_target(eden-usernoted DEPENDS "${_usernoted_bin}" "${_usernoted_plist}")

set(_speexdsp_dylib "${EDEN_SYSROOT}/usr/lib/libspeexdsp.1.dylib")
set(_speexdsp_hdr "${EDEN_SYSROOT}/usr/include/speex/speex_resampler.h")
set(_speexdsp_deps
    "${CMAKE_SOURCE_DIR}/contrib/speexdsp/Makefile"
    "${CMAKE_SOURCE_DIR}/contrib/speexdsp/config.h"
    "${CMAKE_SOURCE_DIR}/contrib/speexdsp/include/speex/speex_resampler.h"
    "${CMAKE_SOURCE_DIR}/contrib/speexdsp/include/speex/speexdsp_config_types.h"
    "${CMAKE_SOURCE_DIR}/contrib/speexdsp/libspeexdsp/resample.c"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _speexdsp_deps eden-libraries)
endif()
add_custom_command(
    OUTPUT "${_speexdsp_dylib}" "${_speexdsp_hdr}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/contrib/speexdsp"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "SDKROOT=${_eden_target_sdkroot}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        install
    DEPENDS ${_speexdsp_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libspeexdsp.1.dylib"
)
add_custom_target(eden-speexdsp DEPENDS "${_speexdsp_dylib}" "${_speexdsp_hdr}")

set(_coreaudiod_bin "${EDEN_SYSROOT}/usr/sbin/coreaudiod")
set(_coreaudiod_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.audio.coreaudiod.plist")
set(_coreaudiod_deps
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/Makefile"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod.c"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_mixer.c"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_mixer.h"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_pll.c"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_pll.h"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_plugin.c"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_plugin.h"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/coreaudiod_proto.h"
    "${CMAKE_SOURCE_DIR}/Services/coreaudiod/com.apple.audio.coreaudiod.plist"
    "${_speexdsp_dylib}"
    "${_speexdsp_hdr}"
    eden-speexdsp
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _coreaudiod_deps eden-libraries)
endif()
add_custom_command(
    OUTPUT "${_coreaudiod_bin}" "${_coreaudiod_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Services/coreaudiod"
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "SDKROOT=${_eden_target_sdkroot}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        install
    DEPENDS ${_coreaudiod_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging coreaudiod"
)
add_custom_target(eden-coreaudiod DEPENDS "${_coreaudiod_bin}" "${_coreaudiod_plist}")

set(_loginwindow_bin "${EDEN_SYSROOT}/System/Library/CoreServices/loginwindow")
set(_loginwindow_local "${EDEN_SYSROOT}/usr/local/bin/loginwindow")
set(_loginwindow_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.loginwindow.plist")
set(_loginwindow_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/loginwindow/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/loginwindow/loginwindow.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/loginwindow/lw_render.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/loginwindow/lw_render.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/loginwindow/com.apple.loginwindow.plist"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _loginwindow_deps eden-libraries)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SkyLight.framework/Versions/A/SkyLight")
    list(APPEND _loginwindow_deps CoreFoundation IOSurface SkyLight CoreGraphics CoreText CoreUI)
endif()
add_custom_command(
    OUTPUT "${_loginwindow_bin}" "${_loginwindow_local}" "${_loginwindow_plist}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/loginwindow"
        "ROOT_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS ${_loginwindow_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging loginwindow"
)
add_custom_target(eden-loginwindow DEPENDS "${_loginwindow_bin}" "${_loginwindow_local}" "${_loginwindow_plist}")

set(_dock_bin "${EDEN_SYSROOT}/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock")
set(_dock_plist "${EDEN_SYSROOT}/System/Library/LaunchAgents/com.apple.Dock.agent.plist")
set(_dock_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/Dock/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/Dock/main.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/Dock/Info.plist"
    "${CMAKE_SOURCE_DIR}/CoreServices/Dock/com.apple.Dock.agent.plist"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _dock_deps eden-libraries)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SkyLight.framework/Versions/A/SkyLight")
    list(APPEND _dock_deps CoreFoundation Foundation IOSurface SkyLight CoreGraphics CoreText CoreUI CoreServices)
endif()
add_custom_command(
    OUTPUT "${_dock_bin}" "${_dock_plist}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/Dock"
        "ROOT_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS ${_dock_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging Dock.app"
)
add_custom_target(eden-dock DEPENDS "${_dock_bin}" "${_dock_plist}")

set(_sysuiserver_bin "${EDEN_SYSROOT}/System/Library/CoreServices/SystemUIServer")
set(_sysuiserver_plist "${EDEN_SYSROOT}/System/Library/LaunchAgents/com.apple.SystemUIServer.plist")
set(_sysuiserver_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SystemUIServer.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/StatusBarIPC.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/com.apple.SystemUIServer.plist"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _sysuiserver_deps eden-libraries)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SkyLight.framework/Versions/A/SkyLight")
    list(APPEND _sysuiserver_deps CoreFoundation Foundation IOSurface SkyLight CoreGraphics CoreText CoreUI SystemConfiguration CoreWLAN CoreAudio)
endif()
add_custom_command(
    OUTPUT "${_sysuiserver_bin}" "${_sysuiserver_plist}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer"
        "ROOT_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS ${_sysuiserver_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging SystemUIServer"
)
add_custom_target(eden-systemuiserver DEPENDS "${_sysuiserver_bin}" "${_sysuiserver_plist}")

set(_libsandbox_dylib "${EDEN_SYSROOT}/usr/lib/libsandbox.1.dylib")
set(_libsandbox_hdr "${EDEN_SYSROOT}/usr/include/libsandbox.h")
add_custom_command(
    OUTPUT "${_libsandbox_dylib}" "${_libsandbox_hdr}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/Libraries/libsandbox"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Libraries/libsandbox/Makefile"
        "${CMAKE_SOURCE_DIR}/Libraries/libsandbox/libsandbox.c"
        "${CMAKE_SOURCE_DIR}/Libraries/libsandbox/libsandbox.h"
        eden-libraries
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libsandbox.1.dylib"
)
add_custom_target(eden-libsandbox DEPENDS "${_libsandbox_dylib}" "${_libsandbox_hdr}")

set(_libpmenergy_dylib "${EDEN_SYSROOT}/usr/lib/libpmenergy.dylib")
set(_libpmenergy_hdr "${EDEN_SYSROOT}/usr/include/pmenergy.h")
add_custom_command(
    OUTPUT "${_libpmenergy_dylib}" "${_libpmenergy_hdr}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/Libraries/libpmenergy"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Libraries/libpmenergy/Makefile"
        "${CMAKE_SOURCE_DIR}/Libraries/libpmenergy/libpmenergy.c"
        "${CMAKE_SOURCE_DIR}/Libraries/libpmenergy/pmenergy.h"
        eden-libraries
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libpmenergy.dylib"
)
add_custom_target(eden-libpmenergy DEPENDS "${_libpmenergy_dylib}" "${_libpmenergy_hdr}")

set(_libpmsample_dylib "${EDEN_SYSROOT}/usr/lib/libpmsample.dylib")
set(_libpmsample_hdr "${EDEN_SYSROOT}/usr/include/pmsample.h")
add_custom_command(
    OUTPUT "${_libpmsample_dylib}" "${_libpmsample_hdr}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/Libraries/libpmsample"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Libraries/libpmsample/Makefile"
        "${CMAKE_SOURCE_DIR}/Libraries/libpmsample/libpmsample.c"
        "${CMAKE_SOURCE_DIR}/Libraries/libpmsample/pmsample.h"
        "${_libpmenergy_dylib}"
        "${_libpmenergy_hdr}"
        eden-libpmenergy
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libpmsample.dylib"
)
add_custom_target(eden-libpmsample DEPENDS "${_libpmsample_dylib}" "${_libpmsample_hdr}")

set(_libaprutil_dylib "${EDEN_SYSROOT}/usr/lib/libaprutil-1.0.dylib")
set(_libaprutil_hdr "${EDEN_SYSROOT}/usr/include/apr-1/apr_base64.h")
set(_libaprutil_deps
    "${CMAKE_SOURCE_DIR}/Libraries/libaprutil/Makefile"
    "${CMAKE_SOURCE_DIR}/Libraries/libaprutil/apr_base64.c"
    "${CMAKE_SOURCE_DIR}/Libraries/libaprutil/apr_base64.h"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _libaprutil_deps eden-libraries)
endif()
add_custom_command(
    OUTPUT "${_libaprutil_dylib}" "${_libaprutil_hdr}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/Libraries/libaprutil"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS ${_libaprutil_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libaprutil-1.0.dylib"
)
add_custom_target(eden-libaprutil DEPENDS "${_libaprutil_dylib}" "${_libaprutil_hdr}")

set(_libcups_dylib "${EDEN_SYSROOT}/usr/lib/libcups.2.dylib")
add_custom_command(
    OUTPUT "${_libcups_dylib}"
    COMMAND ${CMAKE_COMMAND} -E env
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-cups.sh" --arch "${_eden_app_arch}"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/tools/build-cups.sh"
        "${CMAKE_SOURCE_DIR}/tools/lib/prebuilt-cache.sh"
        CoreFoundation
        eden-libraries
    USES_TERMINAL
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Staging libcups.2.dylib (prebuilt-cache / source)"
)
add_custom_target(eden-libcups DEPENDS "${_libcups_dylib}")

set(_login_bin "${EDEN_SYSROOT}/usr/bin/login")
add_custom_command(
    OUTPUT "${_login_bin}"
    COMMAND ${CMAKE_COMMAND} -E env
        "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "CC=${EDEN_WRAP_DIR}/cc"
        "LD=${CMAKE_LINKER}"
        ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}/BSD/usr.bin/login"
        "TARGET_ARCH=${EDEN_TARGET_ARCH}"
        "TOOLCHAIN=${EDEN_TOOLCHAIN}"
        "TOOLS=${EDEN_TOOLCHAIN_BIN}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        all
    DEPENDS
        "${CMAKE_SOURCE_DIR}/BSD/usr.bin/login/Makefile"
        "${CMAKE_SOURCE_DIR}/BSD/usr.bin/login/login.c"
        eden-libraries
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging /usr/bin/login"
)
add_custom_target(eden-login DEPENDS "${_login_bin}")

set(_cryptokit_fw "${EDEN_SYSROOT}/System/Library/Frameworks/CryptoKit.framework/Versions/A/CryptoKit")
set(_cryptokit_deps
    "${CMAKE_SOURCE_DIR}/tools/build-cryptokit.sh"
    "${CMAKE_SOURCE_DIR}/Frameworks/CryptoKit/CKOpenSSLBridge.h"
    "${CMAKE_SOURCE_DIR}/Frameworks/CryptoKit/CKOpenSSLBridge.c"
    "${CMAKE_SOURCE_DIR}/Frameworks/CryptoKit/CryptoKit.swift"
    "${CMAKE_SOURCE_DIR}/Frameworks/CryptoKit/module.modulemap"
    "${CMAKE_SOURCE_DIR}/Frameworks/CryptoKit/Info.plist"
)
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    list(APPEND _cryptokit_deps Foundation)
endif()
add_custom_command(
    OUTPUT "${_cryptokit_fw}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-cryptokit.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_cryptokit_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging CryptoKit.framework"
)
add_custom_target(eden-cryptokit DEPENDS "${_cryptokit_fw}")

set(_charts_fw "${EDEN_SYSROOT}/System/Library/Frameworks/Charts.framework/Versions/A/Charts")
set(_charts_deps
    "${CMAKE_SOURCE_DIR}/tools/build-charts.sh"
    "${CMAKE_SOURCE_DIR}/Frameworks/Charts/Charts.swift"
    "${CMAKE_SOURCE_DIR}/Frameworks/Charts/Info.plist"
)
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    list(APPEND _charts_deps Foundation)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics")
    list(APPEND _charts_deps CoreGraphics)
endif()
add_custom_command(
    OUTPUT "${_charts_fw}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-charts.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_charts_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging Charts.framework"
)
add_custom_target(eden-charts DEPENDS "${_charts_fw}")

set(_visionkit_fw "${EDEN_SYSROOT}/System/Library/Frameworks/VisionKit.framework/Versions/A/VisionKit")
set(_visionkit_deps
    "${CMAKE_SOURCE_DIR}/tools/build-visionkit.sh"
    "${CMAKE_SOURCE_DIR}/Frameworks/VisionKit/VisionKit.swift"
    "${CMAKE_SOURCE_DIR}/Frameworks/VisionKit/Info.plist"
)
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit")
    list(APPEND _visionkit_deps AppKit)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    list(APPEND _visionkit_deps Foundation)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics")
    list(APPEND _visionkit_deps CoreGraphics)
endif()
add_custom_command(
    OUTPUT "${_visionkit_fw}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-visionkit.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_visionkit_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging VisionKit.framework"
)
add_custom_target(eden-visionkit DEPENDS "${_visionkit_fw}")

set(_symbols_fw "${EDEN_SYSROOT}/System/Library/Frameworks/Symbols.framework/Versions/A/Symbols")
set(_symbols_deps
    "${CMAKE_SOURCE_DIR}/tools/build-symbols.sh"
    "${CMAKE_SOURCE_DIR}/Frameworks/Symbols/Symbols.swift"
    "${CMAKE_SOURCE_DIR}/Frameworks/Symbols/Info.plist"
)
add_custom_command(
    OUTPUT "${_symbols_fw}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-symbols.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_symbols_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging Symbols.framework"
)
add_custom_target(eden-symbols DEPENDS "${_symbols_fw}")

set(_dts_fw "${EDEN_SYSROOT}/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/DeveloperToolsSupport")
set(_dts_deps
    "${CMAKE_SOURCE_DIR}/tools/build-developertoolssupport.sh"
    "${CMAKE_SOURCE_DIR}/Frameworks/DeveloperToolsSupport/DeveloperToolsSupport.swift"
    "${CMAKE_SOURCE_DIR}/Frameworks/DeveloperToolsSupport/Info.plist"
)
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    list(APPEND _dts_deps Foundation)
endif()
add_custom_command(
    OUTPUT "${_dts_fw}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-developertoolssupport.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_dts_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging DeveloperToolsSupport.framework"
)
add_custom_target(eden-developertoolssupport DEPENDS "${_dts_fw}")

set(_ct_fw "${EDEN_SYSROOT}/System/Library/Frameworks/CoreTransferable.framework/Versions/A/CoreTransferable")
set(_ct_deps
    "${CMAKE_SOURCE_DIR}/tools/build-coretransferable.sh"
    "${CMAKE_SOURCE_DIR}/Frameworks/CoreTransferable/CoreTransferable.swift"
    "${CMAKE_SOURCE_DIR}/Frameworks/CoreTransferable/Info.plist"
)
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    list(APPEND _ct_deps Foundation)
endif()
add_custom_command(
    OUTPUT "${_ct_fw}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-coretransferable.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_ct_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging CoreTransferable.framework"
)
add_custom_target(eden-coretransferable DEPENDS "${_ct_fw}")

set(_swift_core_dylib "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib")
set(_swift_concurrency_dylib "${EDEN_SYSROOT}/usr/lib/swift/libswift_Concurrency.dylib")
set(_swift_onone_dylib "${EDEN_SYSROOT}/usr/lib/swift/libswiftSwiftOnoneSupport.dylib")
add_custom_command(
    OUTPUT "${_swift_core_dylib}" "${_swift_concurrency_dylib}" "${_swift_onone_dylib}"
    COMMAND ${CMAKE_COMMAND} -E env
        "BUILD_ROOT=${EDEN_BUILD_DIR}"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-swift-core.sh" --arch "${_eden_app_arch}"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/tools/build-swift-core.sh"
        "${CMAKE_SOURCE_DIR}/tools/patches/swift-6.2-eden.patch"
        "${CMAKE_SOURCE_DIR}/tools/lib/prebuilt-cache.sh"
        eden-libraries
    USES_TERMINAL
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Staging Swift runtime (core + Concurrency + SwiftOnoneSupport)"
)
add_custom_target(eden-swift-core DEPENDS "${_swift_core_dylib}" "${_swift_concurrency_dylib}" "${_swift_onone_dylib}")

set(_swift_sp_dylib "${EDEN_SYSROOT}/usr/lib/swift/libswift_StringProcessing.dylib")
set(_swift_sp_deps
    "${CMAKE_SOURCE_DIR}/tools/build-swift-string-processing.sh"
    "${CMAKE_SOURCE_DIR}/Libraries/SwiftOverlays/_StringProcessing/StringProcessingOverlay.swift"
    "${CMAKE_SOURCE_DIR}/Libraries/SwiftOverlays/_StringProcessing/StringProcessingC.c"
)
add_custom_command(
    OUTPUT "${_swift_sp_dylib}"
    COMMAND ${CMAKE_COMMAND} -E env
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        sh "${CMAKE_SOURCE_DIR}/tools/build-swift-string-processing.sh" --arch "${_eden_app_arch}"
    DEPENDS ${_swift_sp_deps} eden-swift-core eden-libraries
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libswift_StringProcessing.dylib"
)
add_custom_target(eden-swift-stringprocessing DEPENDS "${_swift_sp_dylib}")

# Clean-graph Swift overlays: base Darwin overlays -> Combine module ->
# Foundation payload/initial link -> Combine/Observation dylibs + Foundation
# final relink.  Each stage has an explicit dependency edge so a cold sysroot
# produces the complete Swift runtime without restoring warm artifacts.
if(EDEN_TARGET_ARCH STREQUAL "arm64")
    set(_eden_swift_arch "arm64")
else()
    set(_eden_swift_arch "amd64")
endif()

function(eden_add_swift_script_target TARGET_NAME)
    cmake_parse_arguments(SW "" "SCRIPT;STAMP_NAME;COMMENT" "EXTRA_ARGS;DEPENDS" ${ARGN})
    set(_stamp "${EDEN_STAMP_DIR}/${SW_STAMP_NAME}.stamp")
    add_custom_command(
        OUTPUT "${_stamp}"
        COMMAND ${CMAKE_COMMAND} -E env
            "BUILD_ROOT=${EDEN_BUILD_DIR}"
            "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
            "EDEN_SDKROOT=${EDEN_SDKROOT}"
            "EDEN_SYSROOT=${EDEN_SYSROOT}"
            sh "${CMAKE_SOURCE_DIR}/tools/${SW_SCRIPT}" --arch "${_eden_swift_arch}" ${SW_EXTRA_ARGS}
        COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
        DEPENDS
            "${CMAKE_SOURCE_DIR}/tools/${SW_SCRIPT}"
            "${CMAKE_SOURCE_DIR}/tools/lib/toolchain-env.sh"
            ${SW_DEPENDS}
        USES_TERMINAL
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] ${SW_COMMENT}"
    )
    add_custom_target(${TARGET_NAME} DEPENDS "${_stamp}")
endfunction()

eden_add_swift_script_target(eden-swift-base-overlays
    SCRIPT build-swift-overlays.sh
    STAMP_NAME swift-base-overlays
    EXTRA_ARGS --base-only
    COMMENT "Staging base Swift Darwin overlays"
    DEPENDS
        eden-swift-core
        eden-frameworks
        "${CMAKE_SOURCE_DIR}/Libraries/SwiftOverlays/Compatibility/compatibility_stub.c"
)
eden_add_swift_script_target(eden-combine-module
    SCRIPT build-combine-observation.sh
    STAMP_NAME combine-module
    EXTRA_ARGS --module-only
    COMMENT "Staging Combine Swift module"
    DEPENDS eden-swift-base-overlays eden-swift-stringprocessing eden-frameworks
)
eden_add_swift_script_target(eden-swift-foundation-overlay
    SCRIPT build-swift-foundation-overlay.sh
    STAMP_NAME swift-foundation-overlay
    COMMENT "Staging Swift Foundation overlay"
    DEPENDS eden-swift-base-overlays eden-swift-stringprocessing eden-combine-module Foundation foundation-reexports
)
eden_add_swift_script_target(eden-combine-observation
    SCRIPT build-combine-observation.sh
    STAMP_NAME combine-observation
    COMMENT "Staging Combine + Observation + relinked Foundation"
    DEPENDS eden-swift-foundation-overlay eden-combine-module
)

# ncurses 5.4 compatibility library (clean-graph build, after BSD ncurses 6).
set(_ncurses54_dylib "${EDEN_SYSROOT}/usr/lib/libncurses.5.4.dylib")
add_custom_command(
    OUTPUT "${_ncurses54_dylib}"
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
        "EDEN_SDKROOT=${EDEN_SDKROOT}"
        "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
        "HOST_CC=${EDEN_HOST_CC}"
        "HOST_CXX=${EDEN_HOST_CXX}"
        "CC_FOR_BUILD=${EDEN_HOST_CC}"
        "BUILD_CC=${EDEN_HOST_CC}"
        "LLVM_VERSION_MAJOR=${EDEN_LLVM_MAJOR}"
        "LLVM_VERSION_MINOR=${EDEN_LLVM_MINOR}"
        "LLVM_VERSION_PATCH=${EDEN_LLVM_PATCH}"
        "LLVM_VERSION=${EDEN_LLVM_VERSION}"
        "SKIP_STAGE_DEPS=1"
        ncurses54
    DEPENDS
        eden-bsd
        "${CMAKE_SOURCE_DIR}/BSD/lib/ncurses/Makefile"
        "${CMAKE_SOURCE_DIR}/BSD/lib/ncurses/ncurses60_aliases.list"
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libncurses.5.4.dylib"
)
add_custom_target(eden-ncurses54 DEPENDS "${_ncurses54_dylib}")

# Include out-of-tree Swift frameworks in eden-world-extras only when their
# staged Swift runtime / OpenSSL / SwiftUI prerequisites exist in the sysroot
# so clean-clone cold builds (`--target sysroot`) never fail on unbuilt layers.
set(_eden_swift_extras "")
if(EXISTS "${EDEN_BUILD_DIR}/swift-src/swift/Runtimes/Core/CMakeLists.txt"
   OR EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib")
    list(APPEND _eden_swift_extras eden-swift-core)
else()
    message(STATUS "[EdenOS/${EDEN_TARGET_ARCH}] Skipping eden-swift-core in eden-world-extras (no swift-src checkout or staged libswiftCore.dylib)")
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/libcrypto.3.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/include/openssl/evp.h")
    list(APPEND _eden_swift_extras eden-cryptokit)
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"
   AND EXISTS "${EDEN_BUILD_DIR}/sdk-edenos-${_eden_app_arch}/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules"
   AND EXISTS "${EDEN_BUILD_DIR}/obj-swiftui-${_eden_app_arch}/spi_inc")
    list(APPEND _eden_swift_extras eden-charts)
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswift_Concurrency.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCoreFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCoreGraphics.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftAppKit.dylib"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics")
    list(APPEND _eden_swift_extras eden-visionkit)
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib")
    list(APPEND _eden_swift_extras eden-symbols)
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCoreFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    list(APPEND _eden_swift_extras eden-developertoolssupport)
endif()
if(EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCore.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftCoreFoundation.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib"
   AND EXISTS "${EDEN_SYSROOT}/usr/lib/swift/libswift_Concurrency.dylib"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
   AND EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers")
    list(APPEND _eden_swift_extras eden-coretransferable)
endif()
# eden-swift-stringprocessing is part of the core Swift runtime graph above
# and is always built by eden-world-extras now (clean configure included).

# Dual-arch ReportCrash daemon + com.apple.ReportCrash Mach service LaunchDaemon
set(_reportcrash_bin "${EDEN_SYSROOT}/System/Library/CoreServices/ReportCrash")
set(_reportcrash_plist "${EDEN_SYSROOT}/System/Library/LaunchDaemons/com.apple.ReportCrash.plist")
set(_reportcrash_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/ReportCrash/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/ReportCrash/ReportCrash.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/ReportCrash/ReportCrashMach.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/ReportCrash/ReportCrashFile.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/ReportCrash/com.apple.ReportCrash.plist"
)
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _reportcrash_deps eden-libraries)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation")
    list(APPEND _reportcrash_deps CoreFoundation)
endif()

# ReportCrash links CoreSymbolication, so a clean sysroot needs it first.
set(_coresym_bin "${EDEN_SYSROOT}/System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication")
file(GLOB_RECURSE _coresym_srcs CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/PrivateFrameworks/CoreSymbolication/*")
set(_coresym_deps ${_coresym_srcs})
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _coresym_deps eden-libraries)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation")
    list(APPEND _coresym_deps CoreFoundation)
endif()
add_custom_command(
    OUTPUT "${_coresym_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/PrivateFrameworks/CoreSymbolication"
        "BUILD=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
    DEPENDS ${_coresym_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging CoreSymbolication"
)
add_custom_target(eden-coresymbolication DEPENDS "${_coresym_bin}")
list(APPEND _reportcrash_deps "${_coresym_bin}")

add_custom_command(
    OUTPUT "${_reportcrash_bin}" "${_reportcrash_plist}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/ReportCrash"
        "BUILD=${EDEN_BUILD_DIR}"
        "ARCH=${_eden_app_arch}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "EDEN_SDKROOT=${_eden_target_sdkroot}"
        "DESTDIR=${EDEN_SYSROOT}"
        install
    DEPENDS ${_reportcrash_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging ReportCrash"
)
add_custom_target(eden-reportcrash DEPENDS "${_reportcrash_bin}" "${_reportcrash_plist}")

set(_eden_reportcrash_extras eden-reportcrash)

# Umbrella targets replacing ad-hoc side build scripts
add_custom_target(B2-targets DEPENDS Security CoreServices ${_eden_b2_probes})
add_custom_target(A12-targets DEPENDS CoreServices Foundation Onyx2D SkyLight CoreGraphics mathtest fdntest d14fbtest d14drawtest)
add_custom_target(A13-targets DEPENDS AppKit d16appkit)
if(_eden_has_ws)
    add_custom_target(A14-targets DEPENDS WindowServer WindowServer-app)
    set(_eden_ws_extras WindowServer WindowServer-app)
else()
    set(_eden_ws_extras "")
endif()

add_custom_target(eden-world-extras DEPENDS
    eden-zsh eden-c27-stage
    eden-libsandbox eden-libpmenergy eden-libpmsample eden-libaprutil eden-libcups eden-login
    eden-swift-core eden-swift-stringprocessing
    eden-swift-base-overlays eden-combine-module
    eden-swift-foundation-overlay eden-combine-observation
    eden-ncurses54
    ${_eden_swift_extras}
    eden-ipconfigd eden-mdnsresponder eden-fseventsd eden-sysmond eden-usernoted eden-speexdsp eden-coreaudiod eden-loginwindow
    eden-dock eden-systemuiserver ${_eden_reportcrash_extras}
    eden-app-pulse eden-app-beacon eden-app-system-information eden-app-system-settings eden-app-atlas
    cftest rngtest xpctest mathtest fdntest
    d14fbtest d14drawtest d16fbprobe evdevtest d16appkit
    ${_eden_b2_probes}
    ${_eden_ws_extras}
)
add_dependencies(eden-world-extras eden-configd eden-ifnamer)

# ----------------------------------------------------------------------------
# Desktop background services (no separate build script).
#
# Each program and its source files are declared once, in that program's own
# Makefile under its source directory.  These targets only call that Makefile
# (or stage its already-built output); they hold no source list of their own,
# so a file added to a Makefile can no longer be forgotten here.  The build
# fails (not silently produces an incomplete image) if a source is missing,
# and tools/build-image.sh verifies every staged helper below.
# ----------------------------------------------------------------------------
set(_svc_obj "${EDEN_BUILD_DIR}/obj-services-${_eden_app_arch}")
if(EDEN_TARGET_ARCH STREQUAL "x86_64")
    set(_svc_safe " -march=penryn -mno-avx -mno-avx2 -mno-fma")
else()
    set(_svc_safe "")
endif()
set(_svc_cc "${EDEN_TOOLCHAIN_BIN}/clang --target=${EDEN_CPU_ARCH}-apple-darwin --sysroot=${_eden_target_sdkroot} -mmacos-version-min=${EDEN_MACOS_VERSION_MIN} --ld-path=${CMAKE_LINKER}${_svc_safe} -L${_eden_target_sdkroot}/usr/lib -L${EDEN_SYSROOT}/usr/lib -L${EDEN_SYSROOT}/usr/lib/system")

function(eden_add_gmake_service NAME DIR)
    set(_bin "${EDEN_SYSROOT}/usr/libexec/${NAME}")
    set(_obj "${_svc_obj}/${NAME}")
    file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/${DIR}/*")
    add_custom_command(
        OUTPUT "${_bin}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_obj}"
        COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/${DIR}"
            "BUILD_DIR=${_obj}"
            "CC=${_svc_cc}"
            "CFLAGS=-O2 -std=c11 -fblocks -MMD -MP"
            all
        COMMAND codesign -s - --pagesize 4096 --force "${_obj}/${NAME}"
        COMMAND ${CMAKE_COMMAND} -E copy "${_obj}/${NAME}" "${_bin}"
        DEPENDS "${CMAKE_SOURCE_DIR}/${DIR}/Makefile" ${_srcs} eden-libraries
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] staging /usr/libexec/${NAME}"
    )
    add_custom_target(eden-${NAME} DEPENDS "${_bin}")
endfunction()

function(eden_add_bsd_service NAME SUBDIR OUTNAME)
    set(_bin "${EDEN_SYSROOT}/usr/libexec/${OUTNAME}")
    set(_obj "${CMAKE_BINARY_DIR}/bmake-obj${_eden_src_real}/${SUBDIR}/${OUTNAME}")
    file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/${SUBDIR}/*")
    # ARGN: files the Makefile compiles or includes from outside SUBDIR (so a
    # touch there rebuilds this service), plus any framework target it links.
    add_custom_command(
        OUTPUT "${_bin}"
        COMMAND ${CMAKE_COMMAND} -E env
            "MAKESYSPATH=${CMAKE_SOURCE_DIR}/BSD/share/mk"
            "CC=${EDEN_WRAP_DIR}/cc"
            "CXX=${EDEN_WRAP_DIR}/cxx"
            "TARGET_CLANG=${EDEN_WRAP_DIR}/cc"
            ${EDEN_BMAKE} -C "${CMAKE_SOURCE_DIR}"
            "TARGET_ARCH=${EDEN_TARGET_ARCH}"
            "ROOT_BINARY_DIR=${EDEN_BUILD_DIR}"
            "SYSROOT_DIR=${EDEN_SYSROOT}"
            "EDEN_SDKROOT=${_eden_target_sdkroot}"
            "MAKEOBJDIRPREFIX=${CMAKE_BINARY_DIR}/bmake-obj"
            "HOST_CC=${EDEN_HOST_CC}" "HOST_CXX=${EDEN_HOST_CXX}"
            "MACOS_VERSION_MIN=${EDEN_MACOS_VERSION_MIN}"
            "LD=${CMAKE_LINKER}" "MAN="
            "TOP_SUBDIR=${SUBDIR}"
            all
        COMMAND codesign -s - --pagesize 4096 --force "${_obj}"
        COMMAND ${CMAKE_COMMAND} -E copy "${_obj}" "${_bin}"
        DEPENDS "${CMAKE_SOURCE_DIR}/${SUBDIR}/Makefile" ${_srcs} ${ARGN} eden-libraries
        COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] staging /usr/libexec/${OUTNAME}"
    )
    add_custom_target(eden-${NAME} DEPENDS "${_bin}")
endfunction()

eden_add_gmake_service(distnoted CoreServices/distnoted)
eden_add_gmake_service(lsd CoreServices/lsd)
eden_add_gmake_service(pboard CoreServices/pboard)
eden_add_gmake_service(cfprefsd CoreServices/cfprefsd)
eden_add_bsd_service(airportd CoreServices/airportd airportd
    "${CMAKE_SOURCE_DIR}/Kernel/Extensions/IO80211Family/IOKit/80211/ieee80211_net80211.h")
eden_add_bsd_service(diskarbitrationd CoreServices/diskarbitrationd diskarbitrationd
    CoreFoundation DiskArbitration)
eden_add_bsd_service(auth BSD/libexec/eden-auth eden-auth)
eden_add_bsd_service(wallpaper BSD/libexec/eden-wallpaper eden-wallpaper
    "${CMAKE_SOURCE_DIR}/CoreServices/cfprefsd/bplist.c"
    "${CMAKE_SOURCE_DIR}/CoreServices/cfprefsd/bplist.h"
    CoreFoundation CoreGraphics ImageIO)

# securityd stages itself with `install`; it has no hand-written source list
# anywhere else either.
set(_sec_bin "${EDEN_SYSROOT}/usr/libexec/securityd")
file(GLOB_RECURSE _sec_srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Services/securityd/*")
add_custom_command(
    OUTPUT "${_sec_bin}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/Services/securityd"
        "ARCH=${_eden_app_arch}"
        "SDKROOT=${_eden_target_sdkroot}"
        "SYSROOT_DIR=${EDEN_SYSROOT}"
        "OBJ_DIR=${_svc_obj}/securityd"
        "CC=${EDEN_TOOLCHAIN_BIN}/clang --ld-path=${CMAKE_LINKER}"
        install
    COMMAND codesign -s - --pagesize 4096 --force "${_sec_bin}"
    DEPENDS "${CMAKE_SOURCE_DIR}/Services/securityd/Makefile" ${_sec_srcs}
        "${CMAKE_SOURCE_DIR}/contrib/sqlite3/sqlite3.c"
        "${CMAKE_SOURCE_DIR}/contrib/sqlite3/sqlite3.h"
        eden-libraries CoreFoundation
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] staging /usr/libexec/securityd"
)
add_custom_target(eden-securityd DEPENDS "${_sec_bin}")

# configd is declared in SysApps/configd/Makefile and built by eden-configd.
add_custom_target(eden-desktop-services DEPENDS
    eden-configd
    eden-distnoted eden-lsd eden-pboard eden-cfprefsd eden-securityd
    eden-airportd eden-diskarbitrationd eden-auth eden-wallpaper
)
