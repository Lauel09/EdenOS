MK_WERROR = no
FRAMEWORK = ApplicationServices
FMWK_VERSION = A
SRCS = ApplicationServices.c
HEADERS = ApplicationServices.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
NESTED_FW = ${SYSROOT_DIR}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${NESTED_FW} \
	-Wl,-reexport_framework,CoreGraphics -Wl,-reexport_framework,CoreText \
	-Wl,-reexport_framework,ImageIO -Wl,-reexport_framework,ColorSync \
	-Wl,-reexport_framework,ATS -Wl,-reexport_framework,CoreServices \
	-Wl,-reexport_framework,HIServices -Wl,-reexport_framework,PrintCore \
	-Wl,-reexport_framework,QD -Wl,-reexport_framework,ColorSyncLegacy \
	-Wl,-reexport_framework,SpeechSynthesis -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,66.0.0

_AS_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}
_AS_PENRYN_FLAGS =
.if "${_AS_ARCH}" == "x86_64"
_AS_PENRYN_FLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
CFLAGS += ${_AS_PENRYN_FLAGS}

_AS_SDK_GUARD = _sdk_ok=0; \
	if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		case "${_AS_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
	fi

fmwk-install-hook:
	@set -e; \
	${_AS_SDK_GUARD}; \
	_dests="${SYSROOT_DIR}"; \
	if [ "$$_sdk_ok" = "1" ]; then _dests="$$_dests ${EDEN_SDKROOT}"; fi; \
	stash=${.OBJDIR}/as-stash; mkdir -p "$$stash"; \
	for d in $$_dests; do \
	  mkdir -p "$$d/System/Library/Frameworks"; \
	  fw="$$d/System/Library/Frameworks/ApplicationServices.framework"; \
	  if [ -d "$$fw/Versions/A/Frameworks" ]; then \
	    rm -rf "$$stash/$$(basename "$$d")-Frameworks"; \
	    cp -Rf "$$fw/Versions/A/Frameworks" "$$stash/$$(basename "$$d")-Frameworks"; \
	  fi; \
	  rm -rf "$$fw"; \
	  cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "$$d/System/Library/Frameworks/"; \
	  src="$$stash/$$(basename "$$d")-Frameworks"; \
	  if [ -d "$$src" ]; then \
	    mkdir -p "$$fw/Versions/A/Frameworks"; \
	    cp -Rf "$$src/." "$$fw/Versions/A/Frameworks/" || true; \
	    ln -sfh Versions/A/Frameworks "$$fw/Frameworks"; \
	  fi; \
	  fwv="$$fw/Versions/A/Frameworks"; \
	  mkdir -p "$$fwv"; \
	  ln -sfh Versions/A/Frameworks "$$fw/Frameworks"; \
	  for n in CoreGraphics CoreText ImageIO ColorSync; do \
	    if [ -d "$$d/System/Library/Frameworks/$$n.framework" ] && \
	       { [ ! -e "$$fwv/$$n.framework" ] || [ -L "$$fwv/$$n.framework" ]; }; then \
	      ln -sfn ../../../../$$n.framework "$$fwv/$$n.framework"; \
	    fi; \
	  done; \
	done

AS_SUBFRAMEWORKS = ATSUI ATS HIServices PrintCore QD ColorSyncLegacy SpeechSynthesis
AS_SUBFW_REL = System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks

# Placeholder subframeworks carry the host runtime's LC_ID_DYLIB version and
# Apple's re-export edges; a staged binary that exports symbols is a real
# implementation and is never replaced.
_stage_subframework_stubs: .PHONY
	@mkdir -p ${.OBJDIR}/stubs
	@${_AS_SDK_GUARD}; \
	stage_stub() { \
	  _name="$$1"; _destfw="$$2"; _install="$$3"; _cur="$$4"; _extra="$$5"; \
	  _sdk_bin="${EDEN_SDKROOT}/$$_destfw/Versions/A/$$_name"; \
	  _sys_bin="${SYSROOT_DIR}/$$_destfw/Versions/A/$$_name"; \
	  _stamp="${.OBJDIR}/stubs/$$_name.stamp"; \
	  _present=0; \
	  if [ -f "$$_sys_bin" ]; then \
	    if [ "$$_sdk_ok" != "1" ] || [ -f "$$_sdk_bin" ]; then \
	      _present=1; \
	    fi; \
	  fi; \
	  if [ "$$_present" = "1" ]; then \
	    if [ -n "$$(nm -gU "$$_sys_bin" 2>/dev/null | head -1)" ]; then \
	      return 0; \
	    fi; \
	    if [ -f "$$_stamp" ] && \
	       [ "$$(cat "$$_stamp")" = "$$_name $$_cur $$_extra ${_AS_ARCH}" ]; then \
	      return 0; \
	    fi; \
	  fi; \
	  _bin="${.OBJDIR}/stubs/$$_name"; \
	  ${CC} -shared -dylib -arch ${_AS_ARCH} ${_AS_PENRYN_FLAGS} --sysroot=${EDEN_SDKROOT} \
	    -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -L"${SYSROOT_DIR}/usr/lib" -L"${SYSROOT_DIR}/usr/lib/system" \
	    -F"${SYSROOT_DIR}/${AS_SUBFW_REL}" \
	    -o "$$_bin" ${ROOT_SOURCE_DIR}/tools/tests/legacy/B2-substub.c \
	    ${SYSROOT_DIR}/usr/lib/libSystem.B.dylib \
	    $$_extra \
	    -Wl,-install_name,"$$_install" \
	    -Wl,-current_version,$$_cur -Wl,-compatibility_version,1.0.0 \
	    -fuse-ld=${LD} || exit 1; \
	  _bases="${SYSROOT_DIR}"; \
	  if [ "$$_sdk_ok" = "1" ]; then _bases="$$_bases ${EDEN_SDKROOT}"; fi; \
	  for _base in $$_bases; do \
	    _dir="$$_base/$$_destfw/Versions/A"; \
	    mkdir -p "$$_dir"; \
	    cp -f "$$_bin" "$$_dir/$$_name"; \
	    ln -sfn A "$$_base/$$_destfw/Versions/Current"; \
	    ln -sfn "Versions/A/$$_name" "$$_base/$$_destfw/$$_name"; \
	  done; \
	  printf '%s' "$$_name $$_cur $$_extra ${_AS_ARCH}" > "$$_stamp"; \
	}; \
	for _sub in ${AS_SUBFRAMEWORKS}; do \
	  case "$$_sub" in \
	    ATS) _cur=236.0.0 ;; \
	    HIServices) _cur=815.0.0 ;; \
	    PrintCore) _cur=601.0.0 ;; \
	    *) _cur=1.0.0 ;; \
	  esac; \
	  _extra=; \
	  if [ "$$_sub" = QD ]; then _extra="-Wl,-reexport_framework,ATSUI"; fi; \
	  stage_stub "$$_sub" "${AS_SUBFW_REL}/$$_sub.framework" \
	    "/${AS_SUBFW_REL}/$$_sub.framework/Versions/A/$$_sub" "$$_cur" "$$_extra"; \
	done

_build_hiservices: .PHONY
	${MAKE} -C ${.CURDIR}/HIServices \
	  TARGET_ARCH=${TARGET_ARCH} \
	  EDEN_SDKROOT=${EDEN_SDKROOT} \
	  SYSROOT_DIR=${SYSROOT_DIR} \
	  ROOT_BINARY_DIR=${ROOT_BINARY_DIR} \
	  ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	  all

_build_printcore: .PHONY
	${MAKE} -C ${.CURDIR}/PrintCore \
	  TARGET_ARCH=${TARGET_ARCH} \
	  EDEN_SDKROOT=${EDEN_SDKROOT} \
	  SYSROOT_DIR=${SYSROOT_DIR} \
	  ROOT_BINARY_DIR=${ROOT_BINARY_DIR} \
	  ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	  all

_build_speechsynthesis: .PHONY
	${MAKE} -C ${.CURDIR}/SpeechSynthesis \
	  TARGET_ARCH=${TARGET_ARCH} \
	  EDEN_SDKROOT=${EDEN_SDKROOT} \
	  SYSROOT_DIR=${SYSROOT_DIR} \
	  ROOT_BINARY_DIR=${ROOT_BINARY_DIR} \
	  ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	  all

_stage_subframework_stubs: _build_hiservices _build_printcore _build_speechsynthesis

.include <rvn.framework.mk>

LDFLAGS += --sysroot=${SYSROOT_DIR}

${FRAMEWORK}: _stage_subframework_stubs
