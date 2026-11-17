# ------------------------------------------------------------------------
#  RAVYNOS BUILD SYSTEM - Frameworks
# ------------------------------------------------------------------------

# D9a built CoreFoundation; D12 adds CoreServices (with CFNetwork's public
# headers as its subframework) and Foundation.  The rest depend on AppKit or
# graphics frameworks that are still deferred; add them back one at a time.
SUBDIR = CoreFoundation
SUBDIR += CoreServices
SUBDIR += Foundation
#SUBDIR += CFNetwork
SUBDIR += Onyx2D
SUBDIR += CoreGraphics
#SUBDIR += OpenGL
#SUBDIR += CoreText
SUBDIR += AppKit

all: ${SUBDIR}

SUBDIR_DEPEND_CoreServices = CoreFoundation
SUBDIR_DEPEND_Foundation = CoreFoundation CoreServices
SUBDIR_DEPEND_Onyx2D = CoreFoundation Foundation
SUBDIR_DEPEND_CoreGraphics = CoreFoundation Onyx2D
SUBDIR_DEPEND_AppKit = CoreFoundation CoreServices Foundation CoreGraphics

.include <bsd.subdir.mk>
