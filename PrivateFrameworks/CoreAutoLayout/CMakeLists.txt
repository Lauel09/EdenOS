# SPDX-License-Identifier: MPL-2.0
# CoreAutoLayout.framework -- Clean-room Cassowary Auto Layout math core (P3-AUTOLAYOUT)

add_framework_bundle(CoreAutoLayout
    PRIVATE_FRAMEWORK
    VERSION A
    INFO_PLIST Info.plist
    HEADERS CoreAutoLayout.h cassowary.h
)

target_include_directories(CoreAutoLayout PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_sources(CoreAutoLayout PRIVATE cassowary.c CoreAutoLayout.m)
target_compile_options(CoreAutoLayout PRIVATE
    -isysroot${RAVYN_SDKROOT}
    -mmacos-version-min=${MACOS_VERSION_MIN}
    -fobjc-arc
    -fblocks
    -Wall
    -Wextra
)
target_link_libraries(CoreAutoLayout PRIVATE Foundation CoreFoundation objc System)
