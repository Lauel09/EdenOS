MK_WERROR = no
FRAMEWORK = CoreServices
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SRCS = CoreServices.c
HEADERS = CoreServices.h 

RESOURCES=Info.plist English.lproj

CFLAGS = -I${.CURDIR:H}
SUBDIR =

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
# Re-export list matches Apple's CoreServices.tbd (host SDK): CFNetwork and
# CoreFoundation are top-level frameworks; the other nine are subframeworks
# under CoreServices.framework/Versions/A/Frameworks/.  The subframework
# binaries are placeholder dylibs with Apple's install names staged by
# tools/tests/B2-build.sh (no implementations yet; see Docs/compat/B2.md).
LDFLAGS = -Wl,-current_version,1226.0.0 -Wl,-compatibility_version,1.0.0 \
	-F${RAVYN_SDKROOT}/System/Library/Frameworks \
	-F${RAVYN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-Wl,-reexport_framework,CFNetwork -Wl,-reexport_framework,CoreFoundation \
	-Wl,-reexport_framework,AE -Wl,-reexport_framework,CarbonCore \
	-Wl,-reexport_framework,DictionaryServices -Wl,-reexport_framework,FSEvents \
	-Wl,-reexport_framework,LaunchServices -Wl,-reexport_framework,Metadata \
	-Wl,-reexport_framework,OSServices -Wl,-reexport_framework,SearchKit \
	-Wl,-reexport_framework,SharedFileList -lSystem

CFN_SUBFW = ${RAVYN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CFNetwork.framework
CFNETWORK_HEADERS = CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h \
	CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h \
	CFNetworkDefs.h CFSocketStream.h

fmwk-install-hook:
	mkdir -p ${RAVYN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	@stash=${.OBJDIR}/cs-stash; mkdir -p $$stash; \
	for d in "${RAVYN_SDKROOT}" "${SYSROOT_DIR}"; do \
	  fw="$$d/System/Library/Frameworks/CoreServices.framework"; \
	  if [ -d "$$fw/Versions/A/Frameworks" ]; then \
	    rm -rf "$$stash/$$(basename $$d)-Frameworks"; \
	    cp -Rf "$$fw/Versions/A/Frameworks" "$$stash/$$(basename $$d)-Frameworks"; \
	  fi; \
	done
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
	@stash=${.OBJDIR}/cs-stash; \
	for d in "${RAVYN_SDKROOT}" "${SYSROOT_DIR}"; do \
	  fw="$$d/System/Library/Frameworks/CoreServices.framework"; \
	  src="$$stash/$$(basename $$d)-Frameworks"; \
	  if [ -d "$$src" ]; then \
	    mkdir -p "$$fw/Versions/A/Frameworks" \
	      "$$fw/Versions/A/Frameworks/CFNetwork.framework"; \
	    cp -Rf $$src/. "$$fw/Versions/A/Frameworks/" || true; \
	  fi; \
	done

#SUBDIR = LaunchServices

.include <rvn.framework.mk>
.include <bsd.subdir.mk>
