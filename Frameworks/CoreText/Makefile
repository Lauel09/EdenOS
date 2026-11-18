WARNS = 1
MK_WERROR = no

FRAMEWORK = CoreText
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS = CTFont.m KTFont.m
HEADERS = CoreText.h CoreTextExport.h CTFont.h KTFont.h
RESOURCES = Info.plist
LDFLAGS = -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Onyx2D -framework CoreGraphics -framework Foundation \
	-framework CoreFoundation -L${.OBJDIR}/libxml2 -lxml2 -lintl -lobjc

# fontconfig is built as a static library (libfontconfig.a, staged into the SDK
# sysroot) and linked into AppKit; gperf is run from the host.
SUBDIR = xz libiconv libxml2 fontconfig

${FRAMEWORK}: xz libiconv libxml2 fontconfig
libxml2: xz libiconv
fontconfig: libxml2

clean:
	rm -f ${.OBJDIR}/*.o ${.OBJDIR}/*.pico

CFLAGS = -I${.CURDIR:H}  -I${.CURDIR}/fontconfig/fontconfig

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

installresources: std_install_hook fontresources fontdata

# fonts.conf at the built-in FONTCONFIG_PATH (/etc/fonts, i.e. private/etc/fonts,
# which xnu-boot stages) plus a few TTFs.  xnu-boot does not stage
# /System/Library/Fonts, so the fonts also go into the framework Resources/Fonts
# (staged with the framework and listed in fonts.conf).
fontdata:
	mkdir -p ${SYSROOT_DIR}/private/etc/fonts ${SYSROOT_DIR}/System/Library/Fonts \
	    ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources/Fonts
	cp -f ${.CURDIR}/fonts.conf.ravyn ${SYSROOT_DIR}/private/etc/fonts/fonts.conf
.for f in Inter-Medium.ttf NimbusSans-Regular.ttf NimbusRoman-Regular.ttf
	cp -f ${ROOT_SOURCE_DIR}/SystemLibrary/Fonts/TTF/${f} ${SYSROOT_DIR}/System/Library/Fonts/
	cp -f ${ROOT_SOURCE_DIR}/SystemLibrary/Fonts/TTF/${f} \
	    ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources/Fonts/
.endfor

# Guest proof: FcInitLoadConfigAndFonts + FcFontList (libfontconfig.a is static).
fontstest: fontdata
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	${TOOLS}/clang -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${RAVYN_SDKROOT} \
	  --ld-path=${TOOLS}/ld64 -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -I${.CURDIR}/fontconfig -o ${SYSROOT_DIR}/usr/local/bin/fontstest ${.CURDIR}/tests/fontstest.c \
	  -framework Onyx2D -lfontconfig -lxml2 ${SYSROOT_DIR}/usr/lib/libiconv.2.dylib \
	  ${SYSROOT_DIR}/usr/lib/liblzma.5.dylib -lz

# xz and libiconv build before the bundle skeleton exists, so they leave their
# dylibs in ${.OBJDIR}/stage; copy them into Resources here.
fmwk-install-hook:
	mkdir -p ${RESOURCES_DIR}
	cp -f ${.OBJDIR}/stage/* ${RESOURCES_DIR}/
	# install names are /usr/lib/lib{iconv,charset,lzma}*.dylib
	mkdir -p ${SYSROOT_DIR}/usr/lib
	cp -f ${.OBJDIR}/stage/* ${SYSROOT_DIR}/usr/lib/
.for dir in ${RAVYN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
