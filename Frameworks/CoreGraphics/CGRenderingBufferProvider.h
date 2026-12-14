/* SPDX-License-Identifier: MPL-2.0 */
/* CGRenderingBufferProvider: a sized byte buffer with caller-supplied
   locking, used by the modern bitmap-context allocation API. */

#ifndef CORE_GRAPHICS_RENDERING_BUFFER_PROVIDER_H
#define CORE_GRAPHICS_RENDERING_BUFFER_PROVIDER_H

#include <CoreGraphics/CoreGraphicsExport.h>
#include <CoreFoundation/CFData.h>

typedef struct CGRenderingBufferProvider *CGRenderingBufferProviderRef;

COREGRAPHICS_EXPORT CGRenderingBufferProviderRef CGRenderingBufferProviderCreate(void *info,
    size_t size,
    void *(^lockPointer)(void *info),
    void (^unlockPointer)(void *info, void *pointer),
    void (^releaseInfo)(void *info));
COREGRAPHICS_EXPORT CGRenderingBufferProviderRef CGRenderingBufferProviderCreateWithCFData(CFMutableDataRef data);
COREGRAPHICS_EXPORT size_t CGRenderingBufferProviderGetSize(CGRenderingBufferProviderRef provider);
COREGRAPHICS_EXPORT void *CGRenderingBufferLockBytePtr(CGRenderingBufferProviderRef provider);
COREGRAPHICS_EXPORT void CGRenderingBufferUnlockBytePtr(CGRenderingBufferProviderRef provider);
COREGRAPHICS_EXPORT CFTypeID CGRenderingBufferProviderGetTypeID(void);

#endif
