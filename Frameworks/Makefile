# ------------------------------------------------------------------------
#  RAVYNOS BUILD SYSTEM - Frameworks
# ------------------------------------------------------------------------

# D9a builds CoreFoundation only.  The rest depend on Foundation/AppKit or
# frameworks that are still deferred; add them back one at a time.
SUBDIR = CoreFoundation
#SUBDIR += CFNetwork
#SUBDIR += Foundation
#SUBDIR += CoreServices
#SUBDIR += Onyx2D
#SUBDIR += CoreGraphics
#SUBDIR += OpenGL
#SUBDIR += CoreText
#SUBDIR += AppKit

all: ${SUBDIR}

#Foundation: CoreFoundation

.include <bsd.subdir.mk>
