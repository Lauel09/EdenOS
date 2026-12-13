# ------------------------------------------------------------------------
#  RAVYNOS BUILD SYSTEM - Frameworks
# ------------------------------------------------------------------------

# D9a built CoreFoundation; D12 adds CoreServices (with CFNetwork's public
# headers as its subframework) and Foundation.  The rest depend on AppKit or
# graphics frameworks that are still deferred; add them back one at a time.
SUBDIR = CoreFoundation
SUBDIR += Security
SUBDIR += CoreServices
SUBDIR += FSEvents
SUBDIR += Foundation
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

all: ${SUBDIR}

SUBDIR_DEPEND_Security = CoreFoundation
SUBDIR_DEPEND_CoreServices = CoreFoundation Security
SUBDIR_DEPEND_FSEvents = CoreServices CoreFoundation
SUBDIR_DEPEND_Foundation = CoreFoundation CoreServices
SUBDIR_DEPEND_Onyx2D = CoreFoundation Foundation
SUBDIR_DEPEND_CoreGraphics = CoreFoundation Onyx2D SkyLight IOSurface
SUBDIR_DEPEND_IOSurface = CoreFoundation Foundation
SUBDIR_DEPEND_ImageIO = CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_CoreText = CoreFoundation Foundation Onyx2D CoreGraphics
SUBDIR_DEPEND_CoreData = CoreFoundation Foundation
SUBDIR_DEPEND_QuartzCore = CoreFoundation Foundation CoreGraphics Onyx2D OpenGL
SUBDIR_DEPEND_AppKit = CoreFoundation CoreServices Foundation CoreGraphics CoreText CoreData QuartzCore OpenGL Onyx2D
SUBDIR_DEPEND_ApplicationServices = CoreGraphics CoreText ImageIO CoreServices ColorSync
SUBDIR_DEPEND_Cocoa = AppKit CoreData Foundation ApplicationServices

.include <bsd.subdir.mk>
