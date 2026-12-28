/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_OPENGL_CGLTYPES_H
#define _EDEN_OPENGL_CGLTYPES_H

#ifdef __clang__
#define CGL_DLLEXPORT
#define CGL_DLLIMPORT
#else
#define CGL_DLLEXPORT __declspec(dllexport)
#define CGL_DLLIMPORT __declspec(dllimport)
#endif

#ifdef __cplusplus
#if defined(__WIN32__)
#if defined(CGL_INSIDE_BUILD)
#define CGL_EXPORT extern "C" CGL_DLLEXPORT
#else
#define CGL_EXPORT extern "C" CGL_DLLIMPORT
#endif
#else
#define CGL_EXPORT extern "C"
#endif
#else
#if defined(__WIN32__)
#if defined(CGL_INSIDE_BUILD)
#define CGL_EXPORT CGL_DLLEXPORT extern
#else
#define CGL_EXPORT CGL_DLLIMPORT extern
#endif
#else
#define CGL_EXPORT extern
#endif
#endif

#include <stdint.h>

typedef enum {
    kCGLNoError = 0,
    kCGLBadAttribute = 10000,
    kCGLBadProperty = 10001,
    kCGLBadPixelFormat = 10002,
    kCGLBadRendererInfo = 10003,
    kCGLBadContext = 10004,
    kCGLBadDrawable = 10005,
    kCGLBadDisplay = 10006,
    kCGLBadState = 10007,
    kCGLBadValue = 10008,
    kCGLBadMatch = 10009,
    kCGLBadEnumeration = 10010,
    kCGLBadOffScreen = 10011,
    kCGLBadFullScreen = 10012,
    kCGLBadWindow = 10013,
    kCGLBadAddress = 10014,
    kCGLBadCodeModule = 10015,
    kCGLBadAlloc = 10016,
    kCGLBadConnection = 10017,
} CGLError;

enum {
    kCGLPFAAllRenderers = 1,
    kCGLPFADoubleBuffer = 5,
    kCGLPFAStereo = 6,
    kCGLPFAAuxBuffers = 7,
    kCGLPFAColorSize = 8,
    kCGLPFAAlphaSize = 11,
    kCGLPFADepthSize = 12,
    kCGLPFAStencilSize = 13,
    kCGLPFAAccumSize = 14,
    kCGLPFAMinimumPolicy = 51,
    kCGLPFAMaximumPolicy = 52,
    kCGLPFAOffScreen = 53,
    kCGLPFAFullScreen = 54,
    kCGLPFASampleBuffers = 55,
    kCGLPFASamples = 56,
    kCGLPFAAuxDepthStencil = 57,
    kCGLPFAColorFloat = 58,
    kCGLPFAMultisample = 59,
    kCGLPFASupersample = 60,
    kCGLPFASampleAlpha = 61,
    kCGLPFARendererID = 70,
    kCGLPFASingleRenderer = 71,
    kCGLPFANoRecovery = 72,
    kCGLPFAAccelerated = 73,
    kCGLPFAClosestPolicy = 74,
    kCGLPFARobust = 75,
    kCGLPFABackingStore = 76,
    kCGLPFAMPSafe = 78,
    kCGLPFAWindow = 80,
    kCGLPFAMultiScreen = 81,
    kCGLPFACompliant = 83,
    kCGLPFADisplayMask = 84,
    kCGLPFAPBuffer = 90,
    kCGLPFARemotePBuffer = 91,
    kCGLPFAAllowOfflineRenderers = 96,
    kCGLPFAAcceleratedCompute = 97,
    kCGLPFAOpenGLProfile = 99,
    kCGLPFAVirtualScreenCount = 128,
};

typedef enum {
    kCGLOGLPVersion_Legacy = 0x1000,
    kCGLOGLPVersion_3_2_Core = 0x3200,
    kCGLOGLPVersion_GL3_Core = 0x3200,
    kCGLOGLPVersion_GL4_Core = 0x4100,
} CGLOpenGLProfile;

typedef uint32_t CGLPixelFormatAttribute;

typedef enum {
    kCGLCESwapRectangle = 201,
    kCGLCESwapLimit = 203,
    kCGLCERasterization = 221,
    kCGLCEStateValidation = 301,
    kCGLCESurfaceBackingSize = 305,
    kCGLCEDisplayListOptimization = 307,
    kCGLCEMPEngine = 313,
    kCGLCECrashOnRemovedFunctions = 316,
} CGLContextEnable;

typedef enum {
    kCGLCPSwapInterval = 222,
    kCGLCPSurfaceOpacity = 236,
    kCGLCPSurfaceBackingSize = 304,

    // internal, do not use
    kCGLCPSurfaceFrame = 499,
    kCGLCPSurfaceIsChildWindow = 500,
    kCGLCPWindowNumber = 501,
    kCGLCPOverlayPointer = 502,

    kCGLCPSurfaceBackingOrigin = 503,
    kCGLCPSurfaceWindowNumber = 504,
    kCGLCPSurfaceHidden = 505,

} CGLContextParameter;

typedef struct _CGLContextObj *CGLContextObj;
typedef struct _CGLPixelFormatObj *CGLPixelFormatObj;
typedef struct _CGLPBufferObj *CGLPBufferObj;
typedef struct _CGLRendererInfoObject *CGLRendererInfoObj;

typedef enum _CGLRendererProperty {
    kCGLRPOffScreen = 53,
    kCGLRPRendererID = 70,
    kCGLRPAccelerated = 73,
    kCGLRPRobust = 75,
    kCGLRPBackingStore = 76,
    kCGLRPMPSafe = 78,
    kCGLRPWindow = 80,
    kCGLRPMultiScreen = 81,
    kCGLRPCompliant = 83,
    kCGLRPDisplayMask = 84,
    kCGLRPBufferModes = 100,
    kCGLRPColorModes = 103,
    kCGLRPAccumModes = 104,
    kCGLRPDepthModes = 105,
    kCGLRPStencilModes = 106,
    kCGLRPMaxAuxBuffers = 107,
    kCGLRPMaxSampleBuffers = 108,
    kCGLRPMaxSamples = 109,
    kCGLRPSampleModes = 110,
    kCGLRPSampleAlpha = 111,
    kCGLRPVideoMemory = 120,
    kCGLRPTextureMemory = 121,
    kCGLRPGPUVertProcCapable = 122,
    kCGLRPGPUFragProcCapable = 123,
    kCGLRPRendererCount = 128,
    kCGLRPOnline = 129,
    kCGLRPAcceleratedCompute = 130,
    kCGLRPVideoMemoryMegabytes = 131,
    kCGLRPTextureMemoryMegabytes = 132,
    kCGLRPMajorGLVersion = 133,
    kCGLRPRegistryIDLow = 140,
    kCGLRPRegistryIDHigh = 141,
    kCGLRPRemovable = 142,
    kCGLRPFullScreen = 54
} CGLRendererProperty;

#endif /* _EDEN_OPENGL_CGLTYPES_H */
