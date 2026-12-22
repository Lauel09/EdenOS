# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - Frameworks
# ------------------------------------------------------------------------

# D9a built CoreFoundation; D12 adds CoreServices (with CFNetwork's public
# headers as its subframework) and Foundation.  The rest depend on AppKit or
# graphics frameworks that are still deferred; add them back one at a time.
.if defined(FMWK_SUBDIR) && !empty(FMWK_SUBDIR)
SUBDIR = ${FMWK_SUBDIR}
.else
SUBDIR = CoreFoundation
SUBDIR += Security
SUBDIR += CoreServices
SUBDIR += FSEvents
SUBDIR += Foundation
SUBDIR += OpenDirectory
SUBDIR += OSLog
SUBDIR += QuickLook
#SUBDIR += CFNetwork
SUBDIR += Onyx2D
SUBDIR += SkyLight
SUBDIR += IOSurface
SUBDIR += CoreGraphics
SUBDIR += ImageIO
SUBDIR += OpenGL
SUBDIR += CoreText
SUBDIR += CoreData
SUBDIR += QuartzCore
SUBDIR += AppKit
SUBDIR += ColorSync
SUBDIR += ApplicationServices
SUBDIR += Cocoa
SUBDIR += QuickLookUI
SUBDIR += Quartz
SUBDIR += AudioUnit
SUBDIR += CoreImage
SUBDIR += CoreLocation
SUBDIR += LocalAuthentication
.endif

all: ${SUBDIR}
.if !defined(FMWK_SUBDIR) || empty(FMWK_SUBDIR)
all: .WAIT cf-class-reexports

# Post-link step (see CoreFoundation/Makefile): CF re-exports the ObjC
# classes Foundation defines, so it can only run once every framework that
# links against CF has been built and installed.
cf-class-reexports: ${SUBDIR}
	${MAKE} -C ${.CURDIR}/CoreFoundation CF_CLASS_REEXPORTS=yes cf-class-reexports
.endif

.if !defined(FMWK_SUBDIR) || empty(FMWK_SUBDIR)
SUBDIR_PARALLEL=

SUBDIR_DEPEND_Security = CoreFoundation
SUBDIR_DEPEND_CoreServices = CoreFoundation Security
SUBDIR_DEPEND_FSEvents = CoreServices CoreFoundation
SUBDIR_DEPEND_Foundation = CoreFoundation CoreServices
SUBDIR_DEPEND_OpenDirectory = CoreFoundation Foundation
SUBDIR_DEPEND_OSLog = CoreFoundation Foundation
SUBDIR_DEPEND_QuickLook = CoreFoundation
SUBDIR_DEPEND_Onyx2D = CoreFoundation Foundation
SUBDIR_DEPEND_SkyLight = CoreFoundation Foundation IOSurface
SUBDIR_DEPEND_OpenGL = CoreFoundation Foundation
SUBDIR_DEPEND_ColorSync = CoreFoundation
SUBDIR_DEPEND_CoreGraphics = CoreFoundation Onyx2D SkyLight IOSurface
SUBDIR_DEPEND_IOSurface = CoreFoundation Foundation
SUBDIR_DEPEND_ImageIO = CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_CoreText = CoreFoundation Foundation Onyx2D CoreGraphics
SUBDIR_DEPEND_CoreData = CoreFoundation Foundation
SUBDIR_DEPEND_QuartzCore = CoreFoundation Foundation CoreGraphics Onyx2D OpenGL CoreText
SUBDIR_DEPEND_AppKit = CoreFoundation CoreServices Foundation CoreGraphics CoreText CoreData QuartzCore OpenGL Onyx2D
SUBDIR_DEPEND_ApplicationServices = CoreGraphics CoreText ImageIO CoreServices ColorSync
SUBDIR_DEPEND_Cocoa = AppKit CoreData Foundation ApplicationServices
SUBDIR_DEPEND_QuickLookUI = CoreFoundation Foundation AppKit QuickLook
SUBDIR_DEPEND_Quartz = QuickLookUI QuartzCore
SUBDIR_DEPEND_AudioUnit = AudioToolbox
SUBDIR_DEPEND_CoreImage = QuartzCore CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_CoreLocation = CoreFoundation Foundation
SUBDIR_DEPEND_LocalAuthentication = CoreFoundation Foundation Security
.endif

.include <bsd.subdir.mk>
