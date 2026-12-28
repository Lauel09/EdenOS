# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - Frameworks
# ------------------------------------------------------------------------

# D9a built CoreFoundation; D12 adds CoreServices (with CFNetwork's public
# headers as its subframework) and Foundation.  The rest depend on AppKit or
# graphics frameworks that are still deferred; add them back one at a time.
.if defined(FMWK_SUBDIR) && !empty(FMWK_SUBDIR)
.if "${FMWK_SUBDIR}" == "cf-class-reexports" || "${FMWK_SUBDIR}" == "cs-class-reexports" || "${FMWK_SUBDIR}" == "foundation-reexports"
SUBDIR =
.else
SUBDIR = ${FMWK_SUBDIR}
.endif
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
SUBDIR += CoreAudio
SUBDIR += AudioToolbox
SUBDIR += AudioUnit
SUBDIR += CoreVideo
SUBDIR += CoreMedia
SUBDIR += VideoToolbox
SUBDIR += AVFAudio
SUBDIR += AVFoundation
SUBDIR += CoreImage
SUBDIR += CoreLocation
SUBDIR += LocalAuthentication
SUBDIR += Accessibility
SUBDIR += ScriptingBridge
SUBDIR += MediaPlayer
SUBDIR += CoreMIDI
SUBDIR += AddressBook
SUBDIR += IOBluetooth
SUBDIR += UniformTypeIdentifiers
SUBDIR += AuthenticationServices
SUBDIR += Vision
SUBDIR += StoreKit
SUBDIR += _StoreKit_SwiftUI
SUBDIR += AppIntents
SUBDIR += GameController
SUBDIR += CoreHaptics
SUBDIR += ForceFeedback
SUBDIR += CoreBluetooth
SUBDIR += CoreML
SUBDIR += SecurityInterface
SUBDIR += CryptoTokenKit
SUBDIR += Contacts
SUBDIR += CoreMediaIO
SUBDIR += MediaAccessibility
SUBDIR += ScreenCaptureKit
SUBDIR += AVKit
SUBDIR += DeviceCheck
SUBDIR += OSAKit
.endif

.if defined(FMWK_SUBDIR) && ("${FMWK_SUBDIR}" == "cf-class-reexports" || "${FMWK_SUBDIR}" == "cs-class-reexports" || "${FMWK_SUBDIR}" == "foundation-reexports")
all: ${FMWK_SUBDIR}
.else
all: ${SUBDIR}
.if !defined(FMWK_SUBDIR) || empty(FMWK_SUBDIR)
all: .WAIT cf-class-reexports cs-class-reexports foundation-reexports
.endif
.endif

# Post-link steps (see CoreFoundation/Makefile, CoreServices/Makefile, and
# Foundation/Makefile): CF and LaunchServices re-export ObjC classes Foundation
# defines, and Foundation re-exports CoreAutoLayout once it has been built.
cf-class-reexports: ${SUBDIR}
	${MAKE} -C ${.CURDIR}/CoreFoundation CF_CLASS_REEXPORTS=yes cf-class-reexports

cs-class-reexports: ${SUBDIR}
	${MAKE} -C ${.CURDIR}/CoreServices CS_CLASS_REEXPORTS=yes cs-class-reexports

foundation-reexports: ${SUBDIR}
	@if [ ! -f "${SYSROOT_DIR}/System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout" ]; then \
		${MAKE} -C ${.CURDIR:H}/PrivateFrameworks/CoreAutoLayout all; \
	fi
	${MAKE} -C ${.CURDIR}/Foundation REQUIRE_COREAUTOLAYOUT_REEXPORT=yes foundation-reexports

.if !defined(FMWK_SUBDIR) || empty(FMWK_SUBDIR)
SUBDIR_PARALLEL=

SUBDIR_DEPEND_Security = CoreFoundation
SUBDIR_DEPEND_CoreServices = CoreFoundation Security
SUBDIR_DEPEND_FSEvents = CoreServices CoreFoundation
SUBDIR_DEPEND_Foundation = CoreFoundation CoreServices
SUBDIR_DEPEND_OpenDirectory = CoreFoundation Foundation
SUBDIR_DEPEND_OSLog = CoreFoundation Foundation
SUBDIR_DEPEND_QuickLook = CoreFoundation
SUBDIR_DEPEND_CoreAudio = CoreFoundation
SUBDIR_DEPEND_AudioToolbox = CoreAudio CoreFoundation
SUBDIR_DEPEND_AudioUnit = AudioToolbox
SUBDIR_DEPEND_Onyx2D = CoreFoundation Foundation AudioToolbox ColorSync
SUBDIR_DEPEND_SkyLight = CoreFoundation Foundation IOSurface
SUBDIR_DEPEND_OpenGL = CoreFoundation Foundation
SUBDIR_DEPEND_ColorSync = CoreFoundation
SUBDIR_DEPEND_CoreGraphics = CoreFoundation Foundation Onyx2D ColorSync SkyLight IOSurface
SUBDIR_DEPEND_IOSurface = CoreFoundation Foundation
SUBDIR_DEPEND_ImageIO = CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_CoreText = CoreFoundation Foundation Onyx2D CoreGraphics
SUBDIR_DEPEND_CoreData = CoreFoundation Foundation
SUBDIR_DEPEND_CoreVideo = CoreFoundation Foundation CoreGraphics IOSurface OpenGL
SUBDIR_DEPEND_CoreMedia = CoreFoundation CoreAudio CoreVideo
SUBDIR_DEPEND_QuartzCore = CoreFoundation Foundation CoreGraphics Onyx2D OpenGL CoreText CoreVideo IOSurface SkyLight
SUBDIR_DEPEND_VideoToolbox = CoreFoundation CoreMedia CoreVideo IOSurface AudioToolbox
SUBDIR_DEPEND_AVFAudio = CoreFoundation Foundation
SUBDIR_DEPEND_AVFoundation = Foundation CoreFoundation CoreMedia CoreAudio AudioToolbox CoreVideo VideoToolbox QuartzCore IOSurface CoreGraphics AVFAudio
SUBDIR_DEPEND_AppKit = CoreFoundation CoreServices Foundation CoreGraphics CoreText CoreData QuartzCore OpenGL Onyx2D
SUBDIR_DEPEND_ApplicationServices = CoreGraphics CoreText ImageIO CoreServices ColorSync
SUBDIR_DEPEND_Cocoa = AppKit CoreData Foundation ApplicationServices
SUBDIR_DEPEND_QuickLookUI = CoreFoundation Foundation AppKit CoreGraphics QuickLook
SUBDIR_DEPEND_Quartz = QuickLookUI QuartzCore
SUBDIR_DEPEND_CoreImage = QuartzCore CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_CoreLocation = CoreFoundation Foundation
SUBDIR_DEPEND_LocalAuthentication = CoreFoundation Foundation Security
SUBDIR_DEPEND_Accessibility = CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_ScriptingBridge = CoreFoundation Foundation CoreServices
SUBDIR_DEPEND_MediaPlayer = CoreFoundation Foundation CoreGraphics
SUBDIR_DEPEND_CoreMIDI = CoreFoundation
SUBDIR_DEPEND_AddressBook = Foundation CoreFoundation
SUBDIR_DEPEND_IOBluetooth = Foundation CoreFoundation
SUBDIR_DEPEND_UniformTypeIdentifiers = Foundation CoreFoundation
SUBDIR_DEPEND_AuthenticationServices = Foundation CoreFoundation
SUBDIR_DEPEND_Vision = Foundation CoreFoundation CoreGraphics
SUBDIR_DEPEND_StoreKit = Foundation CoreFoundation
SUBDIR_DEPEND__StoreKit_SwiftUI = Foundation CoreFoundation StoreKit
SUBDIR_DEPEND_AppIntents = Foundation CoreFoundation
SUBDIR_DEPEND_GameController = Foundation CoreFoundation
SUBDIR_DEPEND_CoreHaptics = Foundation CoreFoundation
SUBDIR_DEPEND_ForceFeedback = CoreFoundation
SUBDIR_DEPEND_CoreBluetooth = Foundation
SUBDIR_DEPEND_CoreML = Foundation
SUBDIR_DEPEND_SecurityInterface = Foundation AppKit Security
SUBDIR_DEPEND_CryptoTokenKit = Foundation
SUBDIR_DEPEND_Contacts = Foundation
SUBDIR_DEPEND_CoreMediaIO = CoreFoundation CoreAudio
SUBDIR_DEPEND_MediaAccessibility = CoreFoundation CoreGraphics CoreText
SUBDIR_DEPEND_ScreenCaptureKit = CoreFoundation Foundation CoreGraphics CoreMedia
SUBDIR_DEPEND_AVKit = CoreFoundation Foundation AppKit AVFoundation QuartzCore
SUBDIR_DEPEND_DeviceCheck = CoreFoundation Foundation
SUBDIR_DEPEND_OSAKit = CoreFoundation Foundation
.endif

.include <bsd.subdir.mk>
