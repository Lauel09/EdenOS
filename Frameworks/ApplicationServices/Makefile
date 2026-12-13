MK_WERROR = no
FRAMEWORK = ApplicationServices
FMWK_VERSION = A
SRCS = ApplicationServices.c
HEADERS = ApplicationServices.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
NESTED_FW = ${RAVYN_SDKROOT}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
LDFLAGS = -F${RAVYN_SDKROOT}/System/Library/Frameworks \
	-F${NESTED_FW} \
	-Wl,-reexport_framework,CoreGraphics -Wl,-reexport_framework,CoreText \
	-Wl,-reexport_framework,ImageIO -Wl,-reexport_framework,ColorSync \
	-Wl,-reexport_framework,ATS -Wl,-reexport_framework,CoreServices \
	-Wl,-reexport_framework,HIServices -Wl,-reexport_framework,PrintCore \
	-Wl,-reexport_framework,QD -Wl,-reexport_framework,ColorSyncLegacy \
	-Wl,-reexport_framework,SpeechSynthesis -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,66.0.0

fmwk-install-hook:
	mkdir -p ${RAVYN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	@stash=${.OBJDIR}/as-stash; mkdir -p $$stash; \
	for d in "${RAVYN_SDKROOT}" "${SYSROOT_DIR}"; do \
	  fw="$$d/System/Library/Frameworks/ApplicationServices.framework"; \
	  if [ -d "$$fw/Versions/A/Frameworks" ]; then \
	    rm -rf "$$stash/$$(basename $$d)-Frameworks"; \
	    cp -Rf "$$fw/Versions/A/Frameworks" "$$stash/$$(basename $$d)-Frameworks"; \
	  fi; \
	done
	rm -rf ${RAVYN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${RAVYN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks
	@stash=${.OBJDIR}/as-stash; \
	for d in "${RAVYN_SDKROOT}" "${SYSROOT_DIR}"; do \
	  fw="$$d/System/Library/Frameworks/ApplicationServices.framework"; \
	  src="$$stash/$$(basename $$d)-Frameworks"; \
	  if [ -d "$$src" ]; then \
	    mkdir -p "$$fw/Versions/A/Frameworks"; \
	    cp -Rf $$src/. "$$fw/Versions/A/Frameworks/" || true; \
	    ln -sfh Versions/A/Frameworks "$$fw/Frameworks"; \
	  fi; \
	done

AS_SUBFRAMEWORKS = ATS HIServices PrintCore QD ColorSyncLegacy SpeechSynthesis
AS_SUBFW_REL = System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks

_stage_subframework_stubs: .PHONY
	@mkdir -p ${.OBJDIR}/stubs
	@stage_stub() { \
	  _name="$$1"; _destfw="$$2"; _install="$$3"; \
	  if [ -f "${RAVYN_SDKROOT}/$$_destfw/Versions/A/$$_name" ] && \
	     [ -f "${SYSROOT_DIR}/$$_destfw/Versions/A/$$_name" ]; then \
	    return 0; \
	  fi; \
	  _bin="${.OBJDIR}/stubs/$$_name"; \
	  ${CC} -shared -dylib --sysroot=${RAVYN_SDKROOT} \
	    -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -o "$$_bin" ${ROOT_SOURCE_DIR}/tools/tests/B2-substub.c \
	    ${SYSROOT_DIR}/usr/lib/libSystem.B.dylib \
	    -Wl,-install_name,"$$_install" \
	    -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
	    -fuse-ld=${LD} || exit 1; \
	  for _base in "${RAVYN_SDKROOT}" "${SYSROOT_DIR}"; do \
	    _dir="$$_base/$$_destfw/Versions/A"; \
	    mkdir -p "$$_dir"; \
	    cp -f "$$_bin" "$$_dir/$$_name"; \
	    ln -sfn A "$$_base/$$_destfw/Versions/Current"; \
	    ln -sfn "Versions/A/$$_name" "$$_base/$$_destfw/$$_name"; \
	  done; \
	}; \
	for _sub in ${AS_SUBFRAMEWORKS}; do \
	  stage_stub "$$_sub" "${AS_SUBFW_REL}/$$_sub.framework" \
	    "/${AS_SUBFW_REL}/$$_sub.framework/Versions/A/$$_sub"; \
	done

.include <rvn.framework.mk>

${FRAMEWORK}: _stage_subframework_stubs
