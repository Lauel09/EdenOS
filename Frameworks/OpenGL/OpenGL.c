#include "../../Libraries/Libsystem/eden_unimpl.h"

void OpenGL(void) {
}

int CGLChoosePixelFormat(const int *attributes, void **pixelFormatp, int *numberOfScreensp) {
    (void)attributes; (void)pixelFormatp; (void)numberOfScreensp;
    EDEN_UNIMPL_LOG("OpenGL", CGLChoosePixelFormat);
    return 0;
}
int CGLCreateContext(void *pixelFormat, void *share, void **result) {
    (void)pixelFormat; (void)share; (void)result;
    EDEN_UNIMPL_LOG("OpenGL", CGLCreateContext);
    return 0;
}
int CGLDescribePixelFormat(void *pixelFormat, int screenNumber, int attribute, int *valuep) {
    (void)pixelFormat; (void)screenNumber; (void)attribute; (void)valuep;
    EDEN_UNIMPL_LOG("OpenGL", CGLDescribePixelFormat);
    return 0;
}
int CGLFlushDrawable(void *context) {
    (void)context;
    EDEN_UNIMPL_LOG("OpenGL", CGLFlushDrawable);
    return 0;
}
int CGLGetParameter(void *context, int parameter, int *value) {
    (void)context; (void)parameter; (void)value;
    EDEN_UNIMPL_LOG("OpenGL", CGLGetParameter);
    return 0;
}
int CGLLockContext(void *context) {
    (void)context;
    EDEN_UNIMPL_LOG("OpenGL", CGLLockContext);
    return 0;
}
void CGLReleaseContext(void *context) {
    (void)context;
    EDEN_UNIMPL_LOG("OpenGL", CGLReleaseContext);
}
void CGLReleasePixelFormat(void *pixelFormat) {
    (void)pixelFormat;
    EDEN_UNIMPL_LOG("OpenGL", CGLReleasePixelFormat);
}
int CGLSetCurrentContext(void *context) {
    (void)context;
    EDEN_UNIMPL_LOG("OpenGL", CGLSetCurrentContext);
    return 0;
}
int CGLSetParameter(void *context, int parameter, const int *value) {
    (void)context; (void)parameter; (void)value;
    EDEN_UNIMPL_LOG("OpenGL", CGLSetParameter);
    return 0;
}
void *CGLRetainContext(void *context) {
    EDEN_UNIMPL_LOG("OpenGL", CGLRetainContext);
    return context;
}

void CGLUseShaders(void *context) {
    (void)context;
    EDEN_UNIMPL_LOG("OpenGL", CGLUseShaders);
}

int CGLUnlockContext(void *context) {
    (void)context;
    EDEN_UNIMPL_LOG("OpenGL", CGLUnlockContext);
    return 0;
}
