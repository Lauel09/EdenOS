//
//  RenderUtil.c
//  OpenSwiftUI_SPI

#include "RenderUtil.h"

uint32_t _HighFrameRateReasonMake(uint32_t value) {
    return value | 0x270000;
}

bool _VariableFrameDurationIsSupported() {
    #if OPENSWIFTUI_TARGET_OS_IPHONE && !OPENSWIFTUI_TARGET_OS_SIMULATOR
    static bool supported;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        supported = false; // MGIsDeviceOneOfType
    });
    return supported;
    #else
    return false;
    #endif
}

// ABI forwarding for macOS 26 SwiftUICore (-module-abi-name SwiftUI) VAAE
// extension symbols of EnvironmentValues.symbolColorRenderingMode.
#if defined(__aarch64__)
__asm__(
    ".section __TEXT,__text,regular,pure_instructions\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvg\n"
    ".p2align 2\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvg:\n"
    "  b _$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvg\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvs\n"
    ".p2align 2\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvs:\n"
    "  b _$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvs\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvM\n"
    ".p2align 2\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvM:\n"
    "  b _$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvM\n"
    ".section __DATA,__const\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvpMV\n"
    ".p2align 2\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvpMV:\n"
    "  .long 0x02c00000\n"
    "  .long (_$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvg - .)\n"
    "  .long (_$s11SwiftUICore17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvpACTK - .)\n"
    "  .long (_$s11SwiftUICore17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvpACTk - .)\n"
);
#elif defined(__x86_64__)
__asm__(
    ".section __TEXT,__text,regular,pure_instructions\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvg\n"
    ".p2align 4\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvg:\n"
    "  jmp _$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvg\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvs\n"
    ".p2align 4\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvs:\n"
    "  jmp _$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvs\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvM\n"
    ".p2align 4\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvM:\n"
    "  jmp _$s7SwiftUI17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvM\n"
    ".p2align 4\n"
    "L_scrm_kp_get:\n"
    "  jmp _$s11SwiftUICore17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvpACTK\n"
    ".p2align 4\n"
    "L_scrm_kp_set:\n"
    "  jmp _$s11SwiftUICore17EnvironmentValuesV24symbolColorRenderingModeAA06SymbolfgH0VSgvpACTk\n"
    ".section __DATA,__const\n"
    ".globl _$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvpMV\n"
    ".p2align 2\n"
    "_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvpMV:\n"
    "  .long 0x02c00000\n"
    "  .long (_$s7SwiftUI17EnvironmentValuesVAAE24symbolColorRenderingModeAA06SymbolfgH0VSgvg - .)\n"
    "  .long (L_scrm_kp_get - .)\n"
    "  .long (L_scrm_kp_set - .)\n"
);
#endif
