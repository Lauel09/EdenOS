# SPDX-License-Identifier: MPL-2.0
# CoreAutoLayout.framework -- Cassowary Auto Layout math core over starwing/amoeba (P8-APPKIT-1)

add_framework_bundle(CoreAutoLayout
    PRIVATE_FRAMEWORK
    VERSION A
    INFO_PLIST Info.plist
    HEADERS CoreAutoLayout.h
)

target_include_directories(CoreAutoLayout PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/Libraries/amoeba
)
target_sources(CoreAutoLayout PRIVATE cal_amoeba_bridge.c CoreAutoLayout.m)
target_compile_options(CoreAutoLayout PRIVATE
    -isysroot${EDEN_SDKROOT}
    -mmacos-version-min=${MACOS_VERSION_MIN}
    -fobjc-arc
    -fblocks
    -Wall
    -Wextra
)
target_link_libraries(CoreAutoLayout PRIVATE Foundation CoreFoundation objc System)
