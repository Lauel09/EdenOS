MK_WERROR = no
FRAMEWORK = CoreServices
FMWK_VERSION = A
SRCS = CoreServices.c
HEADERS = CoreServices.h 

RESOURCES=Info.plist English.lproj

CFLAGS = -I${.CURDIR:H}
SUBDIR =

CFN_SUBFW = ${RAVYN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CFNetwork.framework
CFNETWORK_HEADERS = CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h \
	CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h \
	CFNetworkDefs.h CFSocketStream.h

fmwk-install-hook:
	mkdir -p ${RAVYN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${RAVYN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${RAVYN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks
	# CFNetwork is a CoreServices subframework on macOS, and CoreServices.h
	# (pulled in by Foundation.h via NSURLError.h) includes it.  The CFNetwork
	# library is not built yet (it needs Security/Kerberos), so the SDK gets
	# its public headers only.
	mkdir -p ${CFN_SUBFW}/Headers
.for h in ${CFNETWORK_HEADERS}
	cp -f ${.CURDIR:H}/CFNetwork/${h} ${CFN_SUBFW}/Headers/
.endfor
	ln -sfh Versions/A/Frameworks \
	  ${RAVYN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Frameworks

#SUBDIR = LaunchServices

.include <rvn.framework.mk>
.include <bsd.subdir.mk>
