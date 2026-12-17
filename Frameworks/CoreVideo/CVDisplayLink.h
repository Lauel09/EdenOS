#import <CoreVideo/CVBase.h>
#import <CoreVideo/CVReturn.h>
#import <CoreGraphics/CGDirectDisplay.h>
#import <OpenGL/OpenGL.h>

typedef struct CV_BRIDGED_TYPE(id) __CVDisplayLink *CVDisplayLinkRef;

typedef CVReturn (*CVDisplayLinkOutputCallback)(CVDisplayLinkRef displayLink,
    const CVTimeStamp *inNow, const CVTimeStamp *inOutputTime,
    CVOptionFlags flagsIn, CVOptionFlags *flagsOut, void *displayLinkContext);

COREVIDEO_EXPORT CFTypeID CVDisplayLinkGetTypeID(void);
COREVIDEO_EXPORT CVReturn CVDisplayLinkCreateWithActiveCGDisplays(CVDisplayLinkRef *displayLinkOut);
COREVIDEO_EXPORT CVReturn CVDisplayLinkCreateWithCGDisplay(CGDirectDisplayID displayID, CVDisplayLinkRef *displayLinkOut);
COREVIDEO_EXPORT CVReturn CVDisplayLinkSetOutputCallback(CVDisplayLinkRef displayLink,
    CVDisplayLinkOutputCallback callback, void *userInfo);
COREVIDEO_EXPORT CVReturn CVDisplayLinkSetCurrentCGDisplay(CVDisplayLinkRef displayLink, CGDirectDisplayID displayID);
COREVIDEO_EXPORT CGDirectDisplayID CVDisplayLinkGetCurrentCGDisplay(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT CVReturn CVDisplayLinkSetCurrentCGDisplayFromOpenGLContext(CVDisplayLinkRef displayLink,
    CGLContextObj cglContext, CGLPixelFormatObj cglPixelFormat);

COREVIDEO_EXPORT CVReturn CVDisplayLinkStart(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT CVReturn CVDisplayLinkStop(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT Boolean CVDisplayLinkIsRunning(CVDisplayLinkRef displayLink);

COREVIDEO_EXPORT CVTime CVDisplayLinkGetNominalOutputVideoRefreshPeriod(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT CVTime CVDisplayLinkGetOutputVideoLatency(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT double CVDisplayLinkGetActualOutputVideoRefreshPeriod(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT CVReturn CVDisplayLinkGetCurrentTime(CVDisplayLinkRef displayLink, CVTimeStamp *outTime);
COREVIDEO_EXPORT CVReturn CVDisplayLinkTranslateTime(CVDisplayLinkRef displayLink, const CVTimeStamp *inTime, CVTimeStamp *outTime);

COREVIDEO_EXPORT CVDisplayLinkRef CVDisplayLinkRetain(CVDisplayLinkRef displayLink);
COREVIDEO_EXPORT void CVDisplayLinkRelease(CVDisplayLinkRef displayLink);
