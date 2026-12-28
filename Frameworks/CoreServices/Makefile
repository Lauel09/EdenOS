MK_WERROR = no
FRAMEWORK = CoreServices
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SRCS = CoreServices.c CoreServices_TEC.c CoreServices_AE.c CoreServices_Res.c CoreServices_MD.c
HEADERS = CoreServices.h 

RESOURCES=Info.plist English.lproj

_CS_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}
_CS_PENRYN_FLAGS =
.if "${_CS_ARCH}" == "x86_64"
_CS_PENRYN_FLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

CFLAGS += -I${.CURDIR:H} ${_CS_PENRYN_FLAGS}
SUBDIR =

# Re-export list matches Apple's CoreServices.tbd (host SDK): CFNetwork and
# CoreFoundation are top-level frameworks; the other nine are subframeworks
# under CoreServices.framework/Versions/A/Frameworks/.  The subframework
# binaries are placeholder dylibs with Apple's install names staged by
# tools/tests/B2-build.sh (no implementations yet; see Docs/compat/B2.md).
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} -Wl,-current_version,1226.0.0 -Wl,-compatibility_version,1.0.0 \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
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

_CS_SDK_GUARD = _sdk_ok=0; \
	if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		case "${_CS_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
	fi

fmwk-install-hook:
	@set -e; \
	${_CS_SDK_GUARD}; \
	stash=${.OBJDIR}/cs-stash; mkdir -p "$$stash"; \
	mkdir -p "${SYSROOT_DIR}/System/Library/Frameworks"; \
	fw="${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework"; \
	if [ -d "$$fw/Versions/A/Frameworks" ]; then \
		rm -rf "$$stash/sysroot-Frameworks"; \
		cp -Rf "$$fw/Versions/A/Frameworks" "$$stash/sysroot-Frameworks"; \
	fi; \
	rm -rf "${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
	cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "${SYSROOT_DIR}/System/Library/Frameworks/"; \
	ln -sfh Versions/A/Frameworks "${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Frameworks"; \
	if [ -d "$$stash/sysroot-Frameworks" ]; then \
		mkdir -p "$$fw/Versions/A/Frameworks" "$$fw/Versions/A/Frameworks/CFNetwork.framework"; \
		cp -Rf "$$stash/sysroot-Frameworks/." "$$fw/Versions/A/Frameworks/" || true; \
	fi; \
	if [ "$$_sdk_ok" = "1" ]; then \
		mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
		sdk_fw="${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework"; \
		if [ -d "$$sdk_fw/Versions/A/Frameworks" ]; then \
			rm -rf "$$stash/sdk-Frameworks"; \
			cp -Rf "$$sdk_fw/Versions/A/Frameworks" "$$stash/sdk-Frameworks"; \
		fi; \
		rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
		cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		mkdir -p "${CFN_SUBFW}/Headers"; \
		for h in ${CFNETWORK_HEADERS}; do \
			cp -f "${.CURDIR:H}/CFNetwork/$$h" "${CFN_SUBFW}/Headers/"; \
		done; \
		ln -sfh Versions/A/Frameworks "${EDEN_SDKROOT}/System/Library/Frameworks/CoreServices.framework/Frameworks"; \
		if [ -d "$$stash/sdk-Frameworks" ]; then \
			mkdir -p "$$sdk_fw/Versions/A/Frameworks" "$$sdk_fw/Versions/A/Frameworks/CFNetwork.framework"; \
			cp -Rf "$$stash/sdk-Frameworks/." "$$sdk_fw/Versions/A/Frameworks/" || true; \
		fi; \
	fi

#SUBDIR = LaunchServices

CS_SUBFW_REL = System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks

# LaunchServices is a real library (registry, shared file lists, and icon cache), not a stub.
# Apple's LaunchServices (re-exported by CoreServices) also exports NSUserActivity
# (defined by Foundation in EdenOS). When Foundation is already staged in sysroot
# or SDK, re-export _OBJC_CLASS_$_NSUserActivity and _OBJC_METACLASS_$_NSUserActivity
# from Foundation; on clean full builds, Frameworks/Makefile invokes cs-class-reexports
# once Foundation has been built and installed.
LS_REL = ${CS_SUBFW_REL}/LaunchServices.framework
LS_SRCS = ${.CURDIR}/LaunchServices/LSRegistry.c ${.CURDIR}/LaunchServices/LSSharedFileList.c ${.CURDIR}/LaunchServices/LSIconCache.c
LS_REEXPORTS = ${.CURDIR}/LaunchServices/LaunchServices.reexports
_stage_launchservices: .PHONY
	@mkdir -p ${.OBJDIR}
	@set -e; \
	_fnd_flags=""; \
	_fnd_bin=""; \
	for _cand in \
	    "${SYSROOT_DIR}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
	    "${EDEN_SDKROOT}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"; do \
	    if [ -f "$$_cand" ] && nm -gU "$$_cand" 2>/dev/null | grep -Fq '_OBJC_CLASS_$$_NSUserActivity'; then \
	        _fnd_bin="$$_cand"; \
	        break; \
	    fi; \
	done; \
	if [ -n "$$_fnd_bin" ]; then \
	    _fnd_flags="-Wl,-reexported_symbols_list,${LS_REEXPORTS} $$_fnd_bin"; \
	elif [ "${CS_CLASS_REEXPORTS:U}" = "yes" ]; then \
	    echo "cs-class-reexports: Foundation with _OBJC_CLASS_$$_NSUserActivity not found" >&2; \
	    exit 1; \
	fi; \
	${CC} -shared -dylib -arch ${_CS_ARCH} ${_CS_PENRYN_FLAGS} \
	    --sysroot=${SYSROOT_DIR} -isystem ${EDEN_SDKROOT}/usr/include -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -I${.CURDIR}/LaunchServices -I${.CURDIR} -F${SYSROOT_DIR}/System/Library/Frameworks \
	    -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	    ${LS_SRCS} -framework CoreFoundation $$_fnd_flags ${SYSROOT_DIR}/usr/lib/libSystem.B.dylib \
	    -Wl,-install_name,/${LS_REL}/Versions/A/LaunchServices \
	    -Wl,-current_version,1141.1.0 -Wl,-compatibility_version,1.0.0 \
	    --ld-path=${LD} -o ${.OBJDIR}/LaunchServices.dylib
	@set -e; \
	${_CS_SDK_GUARD}; \
	mkdir -p "${SYSROOT_DIR}/${LS_REL}/Versions/A"; \
	cp -f "${.OBJDIR}/LaunchServices.dylib" "${SYSROOT_DIR}/${LS_REL}/Versions/A/LaunchServices"; \
	ln -sfn A "${SYSROOT_DIR}/${LS_REL}/Versions/Current"; \
	ln -sfn Versions/A/LaunchServices "${SYSROOT_DIR}/${LS_REL}/LaunchServices"; \
	if [ "$$_sdk_ok" = "1" ]; then \
		mkdir -p "${EDEN_SDKROOT}/${LS_REL}/Versions/A"; \
		cp -f "${.OBJDIR}/LaunchServices.dylib" "${EDEN_SDKROOT}/${LS_REL}/Versions/A/LaunchServices"; \
		ln -sfn A "${EDEN_SDKROOT}/${LS_REL}/Versions/Current"; \
		ln -sfn Versions/A/LaunchServices "${EDEN_SDKROOT}/${LS_REL}/LaunchServices"; \
	fi

cs-class-reexports: .PHONY _stage_launchservices
	nm -m "${SYSROOT_DIR}/${LS_REL}/Versions/A/LaunchServices" | grep -Fq '_OBJC_CLASS_$$_NSUserActivity'

# Stub versions are the host's LC_ID_DYLIB values (B19 probe, 2026-12-14);
# a matching .version stamp means the staged stub is current, and a dylib
# with no stamp is a real framework (FSEvents) that must never be replaced.
_stage_subframework_stubs: .PHONY
	@mkdir -p ${.OBJDIR}/stubs
	@${_CS_SDK_GUARD}; \
	stage_stub() { \
	  _name="$$1"; _destfw="$$2"; _install="$$3"; _cur="$$4"; _comp="$$5"; \
	  _stamp="${.OBJDIR}/stubs/$$_name.version"; \
	  if [ "$$_name" = "FSEvents" ] || [ "$$_name" = "CFNetwork" ]; then \
	    _real=""; \
	    _probe_sym="_FSEventStreamCreate"; \
	    [ "$$_name" = "CFNetwork" ] && _probe_sym="_kCFProxyHostNameKey"; \
	    _cands="${SYSROOT_DIR}/$$_destfw/Versions/A/$$_name"; \
	    if [ "$$_sdk_ok" = "1" ]; then \
	      _cands="$$_cands ${EDEN_SDKROOT}/$$_destfw/Versions/A/$$_name"; \
	    fi; \
	    for _cand in $$_cands; do \
	      if [ -f "$$_cand" ] && nm -gU "$$_cand" 2>/dev/null | grep -q "$$_probe_sym"; then \
	        _real="$$_cand"; break; \
	      fi; \
	    done; \
	    if [ -n "$$_real" ]; then \
	      _bases="${SYSROOT_DIR}"; \
	      if [ "$$_sdk_ok" = "1" ]; then _bases="$$_bases ${EDEN_SDKROOT}"; fi; \
	      for _base in $$_bases; do \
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
	  _present=0; \
	  if [ -f "${SYSROOT_DIR}/$$_destfw/Versions/A/$$_name" ]; then \
	    if [ "$$_sdk_ok" != "1" ] || [ -f "${EDEN_SDKROOT}/$$_destfw/Versions/A/$$_name" ]; then \
	      _present=1; \
	    fi; \
	  fi; \
	  if [ "$$_present" = "1" ]; then \
	    if [ ! -f "$$_stamp" ] || \
	       [ "$$(cat "$$_stamp")" = "$$_cur/$$_comp/${_CS_ARCH}" ]; then \
	      return 0; \
	    fi; \
	  fi; \
	  _bin="${.OBJDIR}/stubs/$$_name"; \
	  ${CC} -shared -dylib -arch ${_CS_ARCH} ${_CS_PENRYN_FLAGS} \
	    --sysroot=${SYSROOT_DIR} -isystem ${EDEN_SDKROOT}/usr/include \
	    -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -o "$$_bin" ${ROOT_SOURCE_DIR}/tools/tests/legacy/B2-substub.c \
	    ${SYSROOT_DIR}/usr/lib/libSystem.B.dylib \
	    -Wl,-install_name,"$$_install" \
	    -Wl,-current_version,$$_cur -Wl,-compatibility_version,$$_comp \
	    --ld-path=${LD} || exit 1; \
	  _bases="${SYSROOT_DIR}"; \
	  if [ "$$_sdk_ok" = "1" ]; then _bases="$$_bases ${EDEN_SDKROOT}"; fi; \
	  for _base in $$_bases; do \
	    _dir="$$_base/$$_destfw/Versions/A"; \
	    mkdir -p "$$_dir"; \
	    cp -f "$$_bin" "$$_dir/$$_name"; \
	    ln -sfn A "$$_base/$$_destfw/Versions/Current"; \
	    ln -sfn "Versions/A/$$_name" "$$_base/$$_destfw/$$_name"; \
	  done; \
	  printf '%s' "$$_cur/$$_comp/${_CS_ARCH}" > "$$_stamp"; \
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
