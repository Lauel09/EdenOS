WARNS = 1
MK_WERROR = no

FRAMEWORK = CoreText
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS = CTFont.m KTFont.m CTLine.m CTFontDescriptor.m CTFontTraits.m CTStringAttributes.m \
	CTParagraphStyle.m CTTextTab.m CTGlyphInfo.m CTRunDelegate.m CTTypesetter.m CTFontCollection.m CTFontManager.m \
	CTRubyAnnotation.m KTHarfBuzz.m
HEADERS = CoreText.h CoreTextExport.h CTFont.h KTFont.h CTLine.h CTFrame.h CTFramesetter.h \
	CTFontDescriptor.h CTFontTraits.h CTStringAttributes.h CTParagraphStyle.h CTTextTab.h \
	CTGlyphInfo.h CTRunDelegate.h CTTypesetter.h CTFontCollection.h CTFontManager.h \
	CTRubyAnnotation.h
RESOURCES = Info.plist
# LC versions per SDK CoreText.tbd (MacOSX26.2.sdk): cur 877.2, compat absent (=1).
LDFLAGS = -F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-framework Onyx2D -framework CoreGraphics -framework Foundation \
	-framework CoreFoundation -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system -lharfbuzz -licucore -lobjc \
	-Wl,-current_version,877.2 -Wl,-compatibility_version,1.0.0

# fontconfig is built as a static library (libfontconfig.a, staged into the SDK
# sysroot) and linked into AppKit; gperf is run from the host.
# Shared libxml2, libiconv, and liblzma are provided by Libraries/libxml2,
# Libraries/libiconv, and BSD/lib/liblzma in ${SYSROOT_DIR}/usr/lib.
SUBDIR = fontconfig

clean:
	rm -f ${.OBJDIR}/*.o ${.OBJDIR}/*.pico

_CT_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}
CFLAGS = -I${.CURDIR:H} -I${SYSROOT_DIR}/usr/include/harfbuzz
.if "${TARGET_ARCH:U${MACHINE_ARCH}}" == "x86_64" || "${TARGET_ARCH:U${MACHINE_ARCH}}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

fontresources:
	cp -fv ${.CURDIR}/fontconfig/conf.d/*.conf ${FRAMEWORK_DIR}/Versions/A/Resources/
.for f in  \
	10-hinting-medium.conf \
	10-scale-bitmap-fonts.conf \
	10-sub-pixel-bgr.conf \
	10-yes-antialias.conf \
	11-lcdfilter-default.conf \
	20-unhint-small-vera.conf \
	25-unhint-nonlatin.conf \
	30-metric-aliases.conf \
	35-lang-normalize.conf \
	40-nonlatin.conf \
	45-generic.conf \
	45-latin.conf \
	48-spacing.conf \
	49-sansserif.conf \
	50-user.conf \
	51-local.conf \
	60-generic.conf \
	60-latin.conf \
	65-fonts-persian.conf \
	65-khmer.conf \
	65-nonlatin.conf \
	69-unifont.conf \
	70-yes-bitmaps.conf \
	80-delicious.conf \
	90-synthetic.conf
	ln -sf /System/Library/Frameworks/CoreText.framework/Resources/${f} \
		${SYSROOT_DIR}/etc/fonts/conf.d/
.endfor

installresources: std_install_hook fontdata

# fonts.conf at the built-in FONTCONFIG_PATH (/etc/fonts, i.e. private/etc/fonts,
# which xnu-boot stages) plus a few TTFs.  xnu-boot does not stage
# /System/Library/Fonts, so the fonts also go into the framework Resources/Fonts
# (staged with the framework and listed in fonts.conf).
fontdata:
	mkdir -p ${SYSROOT_DIR}/private/etc/fonts ${SYSROOT_DIR}/System/Library/Fonts \
	    ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources/Fonts
	cp -f ${.CURDIR}/fonts.conf.eden ${SYSROOT_DIR}/private/etc/fonts/fonts.conf
.for f in InterVariable.ttf LiberationSans-Regular.ttf LiberationSerif-Regular.ttf
	cp -f ${ROOT_SOURCE_DIR}/SystemLibrary/Fonts/TTF/${f} ${SYSROOT_DIR}/System/Library/Fonts/
	cp -f ${ROOT_SOURCE_DIR}/SystemLibrary/Fonts/TTF/${f} \
	    ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources/Fonts/
.endfor

# Guest proof: FcInitLoadConfigAndFonts + FcFontList (libfontconfig.a is static).
fontstest: fontdata
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TOOLS}/clang -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${EDEN_SDKROOT} \
	  --ld-path=${TOOLS}/ld64 -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -I${.CURDIR}/fontconfig -o ${SYSROOT_DIR}/usr/local/bin/fontstest ${.CURDIR}/tests/fontstest.c \
	  -framework Onyx2D -lfontconfig -lxml2 ${SYSROOT_DIR}/usr/lib/libiconv.2.dylib \
	  ${SYSROOT_DIR}/usr/lib/liblzma.5.dylib -lz

# Stage CoreText.framework into both EDEN_SDKROOT and SYSROOT_DIR.
# Shared /usr/lib/lib{xml2.2,iconv.2,lzma.5}.dylib are provided by
# Libraries/libxml2, Libraries/libiconv, and BSD/lib/liblzma; never stage
# private duplicate dylibs into CoreText.framework/Versions/A/Resources/.
fmwk-install-hook:
	mkdir -p ${RESOURCES_DIR}
	rm -f ${RESOURCES_DIR}/libcharset*.dylib ${RESOURCES_DIR}/libiconv*.dylib \
	    ${RESOURCES_DIR}/liblzma*.dylib ${RESOURCES_DIR}/libxml2*.dylib
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		_sdk_ok=0; \
		case "${_CT_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi; \
	fi

.include <rvn.framework.mk>
