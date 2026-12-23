MK_WERROR = no
FRAMEWORK = CoreServices
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SRCS = CoreServices.c CoreServices_TEC.c CoreServices_AE.c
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
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-Wl,-reexport_framework,CFNetwork -Wl,-reexport_framework,CoreFoundation \
	-Wl,-reexport_framework,AE -Wl,-reexport_framework,CarbonCore \
	-Wl,-reexport_framework,DictionaryServices -Wl,-reexport_framework,FSEvents \
	-Wl,-reexport_framework,LaunchServices -Wl,-reexport_framework,Metadata \
	-Wl,-reexport_framework,OSServices -Wl,-reexport_framework,SearchKit \
	-Wl,-reexport_framework,SharedFileList \
	-Wl,-reexported_symbols_list,${.CURDIR}/CoreServices.reexports \
	${SYSROOT_DIR}/usr/lib/libicucore.A.dylib -lSystem

CFN_SUBFW = ${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CFNetwork.framework
CFNETWORK_HEADERS = CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h \
	CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h \
	CFNetworkDefs.h CFSocketStream.h

fmwk-install-hook:
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	@stash=${.OBJDIR}/cs-stash; mkdir -p $$stash; \
	for d in "${EDEN_SDKROOT}" "${SYSROOT_DIR}"; do \
	  fw="$$d/System/Library/Frameworks/CoreServices.framework"; \
	  if [ -d "$$fw/Versions/A/Frameworks" ]; then \
	    rm -rf "$$stash/$$(basename $$d)-Frameworks"; \
	    cp -Rf "$$fw/Versions/A/Frameworks" "$$stash/$$(basename $$d)-Frameworks"; \
	  fi; \
	done
	rm -rf ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks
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
	  ${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Frameworks
	ln -sfh Versions/A/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Frameworks
	@stash=${.OBJDIR}/cs-stash; \
	for d in "${EDEN_SDKROOT}" "${SYSROOT_DIR}"; do \
	  fw="$$d/System/Library/Frameworks/CoreServices.framework"; \
	  src="$$stash/$$(basename $$d)-Frameworks"; \
	  if [ -d "$$src" ]; then \
	    mkdir -p "$$fw/Versions/A/Frameworks" \
	      "$$fw/Versions/A/Frameworks/CFNetwork.framework"; \
	    cp -Rf $$src/. "$$fw/Versions/A/Frameworks/" || true; \
	  fi; \
	done

#SUBDIR = LaunchServices

CS_SUBFW_REL = System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks

# LaunchServices is a real library (registry, shared file lists, and icon cache), not a stub.
LS_REL = ${CS_SUBFW_REL}/LaunchServices.framework
LS_SRCS = ${.CURDIR}/LaunchServices/LSRegistry.c ${.CURDIR}/LaunchServices/LSSharedFileList.c ${.CURDIR}/LaunchServices/LSIconCache.c
_stage_launchservices: .PHONY
	@mkdir -p ${.OBJDIR}
	${CC} -shared -dylib --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -I${.CURDIR}/LaunchServices -I${.CURDIR} -F${SYSROOT_DIR}/System/Library/Frameworks \
	    -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	    ${LS_SRCS} -framework CoreFoundation ${SYSROOT_DIR}/usr/lib/libSystem.B.dylib \
	    -Wl,-install_name,/${LS_REL}/Versions/A/LaunchServices \
	    -Wl,-current_version,1141.1.0 -Wl,-compatibility_version,1.0.0 \
	    --ld-path=${LD} -o ${.OBJDIR}/LaunchServices.dylib
.for _base in ${EDEN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${_base}/${LS_REL}/Versions/A
	cp -f ${.OBJDIR}/LaunchServices.dylib ${_base}/${LS_REL}/Versions/A/LaunchServices
	ln -sfn A ${_base}/${LS_REL}/Versions/Current
	ln -sfn Versions/A/LaunchServices ${_base}/${LS_REL}/LaunchServices
.endfor

# Stub versions are the host's LC_ID_DYLIB values (B19 probe, 2026-12-14);
# a matching .version stamp means the staged stub is current, and a dylib
# with no stamp is a real framework (FSEvents) that must never be replaced.
_stage_subframework_stubs: .PHONY
	@mkdir -p ${.OBJDIR}/stubs
	@stage_stub() { \
	  _name="$$1"; _destfw="$$2"; _install="$$3"; _cur="$$4"; _comp="$$5"; \
	  _stamp="${.OBJDIR}/stubs/$$_name.version"; \
	  if [ "$$_name" = "FSEvents" ]; then \
	    _real=""; \
	    for _cand in "${SYSROOT_DIR}/$$_destfw/Versions/A/$$_name" \
	                 "${EDEN_SDKROOT}/$$_destfw/Versions/A/$$_name"; do \
	      if [ -f "$$_cand" ] && nm -gU "$$_cand" 2>/dev/null | grep -q _FSEventStreamCreate; then \
	        _real="$$_cand"; break; \
	      fi; \
	    done; \
	    if [ -n "$$_real" ]; then \
	      for _base in "${EDEN_SDKROOT}" "${SYSROOT_DIR}"; do \
	        _dst="$$_base/$$_destfw/Versions/A/$$_name"; \
	        if [ "$$_dst" != "$$_real" ]; then \
	          mkdir -p "$$_base/$$_destfw/Versions/A"; \
	          cp -f "$$_real" "$$_dst"; \
	          ln -sfn A "$$_base/$$_destfw/Versions/Current"; \
	          ln -sfn "Versions/A/$$_name" "$$_base/$$_destfw/$$_name"; \
	        fi; \
	      done; \
	      rm -f "$$_stamp"; \
	      return 0; \
	    fi; \
	  fi; \
	  if [ -f "${EDEN_SDKROOT}/$$_destfw/Versions/A/$$_name" ] && \
	     [ -f "${SYSROOT_DIR}/$$_destfw/Versions/A/$$_name" ]; then \
	    if [ ! -f "$$_stamp" ] || \
	       [ "$$(cat "$$_stamp")" = "$$_cur/$$_comp" ]; then \
	      return 0; \
	    fi; \
	  fi; \
	  _bin="${.OBJDIR}/stubs/$$_name"; \
	  ${CC} -shared -dylib --sysroot=${EDEN_SDKROOT} \
	    -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -o "$$_bin" ${ROOT_SOURCE_DIR}/tools/tests/legacy/B2-substub.c \
	    ${SYSROOT_DIR}/usr/lib/libSystem.B.dylib \
	    -Wl,-install_name,"$$_install" \
	    -Wl,-current_version,$$_cur -Wl,-compatibility_version,$$_comp \
	    --ld-path=${LD} || exit 1; \
	  for _base in "${EDEN_SDKROOT}" "${SYSROOT_DIR}"; do \
	    _dir="$$_base/$$_destfw/Versions/A"; \
	    mkdir -p "$$_dir"; \
	    cp -f "$$_bin" "$$_dir/$$_name"; \
	    ln -sfn A "$$_base/$$_destfw/Versions/Current"; \
	    ln -sfn "Versions/A/$$_name" "$$_base/$$_destfw/$$_name"; \
	  done; \
	  printf '%s' "$$_cur/$$_comp" > "$$_stamp"; \
	}; \
	stage_stub CFNetwork System/Library/Frameworks/CFNetwork.framework \
	  /System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork \
	  3860.100.1 1.0.0; \
	stage_stub AE "${CS_SUBFW_REL}/AE.framework" \
	  "/${CS_SUBFW_REL}/AE.framework/Versions/A/AE" 944.0.0 0.0.0; \
	stage_stub CarbonCore "${CS_SUBFW_REL}/CarbonCore.framework" \
	  "/${CS_SUBFW_REL}/CarbonCore.framework/Versions/A/CarbonCore" 1382.0.0 1.0.0; \
	stage_stub DictionaryServices "${CS_SUBFW_REL}/DictionaryServices.framework" \
	  "/${CS_SUBFW_REL}/DictionaryServices.framework/Versions/A/DictionaryServices" 372.0.0 1.0.0; \
	stage_stub FSEvents "${CS_SUBFW_REL}/FSEvents.framework" \
	  "/${CS_SUBFW_REL}/FSEvents.framework/Versions/A/FSEvents" 1407.0.0 1.0.0; \
	stage_stub Metadata "${CS_SUBFW_REL}/Metadata.framework" \
	  "/${CS_SUBFW_REL}/Metadata.framework/Versions/A/Metadata" 2393.255.0 1.0.0; \
	stage_stub OSServices "${CS_SUBFW_REL}/OSServices.framework" \
	  "/${CS_SUBFW_REL}/OSServices.framework/Versions/A/OSServices" 1141.1.0 1.0.0; \
	stage_stub SearchKit "${CS_SUBFW_REL}/SearchKit.framework" \
	  "/${CS_SUBFW_REL}/SearchKit.framework/Versions/A/SearchKit" 417.5.0 1.0.0; \
	stage_stub SharedFileList "${CS_SUBFW_REL}/SharedFileList.framework" \
	  "/${CS_SUBFW_REL}/SharedFileList.framework/Versions/A/SharedFileList" 225.0.0 1.0.0

.include <rvn.framework.mk>
.include <bsd.subdir.mk>

${FRAMEWORK}: _stage_subframework_stubs _stage_launchservices
