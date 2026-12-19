# SPDX-License-Identifier: MPL-2.0
# /usr/lib/liblzma.5.dylib — XZ Utils 5.8.3 (0BSD) built with macOS 26 ABI
# install name (/usr/lib/liblzma.5.dylib, compat 6.0.0, current 6.3.0)
# exporting all 114 XZ 5.8.3 symbols (107 host SDK + lzma_mt_block_size + 6 BCJ).

MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = lzma.5

XZ_ROOT = ${.CURDIR}/../../Frameworks/CoreText/xz/src
LZMA_DIR = ${XZ_ROOT}/liblzma

.PATH: ${XZ_ROOT}/common \
	${LZMA_DIR}/check \
	${LZMA_DIR}/common \
	${LZMA_DIR}/delta \
	${LZMA_DIR}/lz \
	${LZMA_DIR}/lzma \
	${LZMA_DIR}/rangecoder \
	${LZMA_DIR}/simple

SRCS = \
	tuklib_cpucores.c \
	tuklib_physmem.c \
	check.c crc32_fast.c crc64_fast.c sha256.c \
	alone_decoder.c alone_encoder.c auto_decoder.c \
	block_buffer_decoder.c block_buffer_encoder.c \
	block_decoder.c block_encoder.c \
	block_header_decoder.c block_header_encoder.c block_util.c \
	common.c \
	easy_buffer_encoder.c easy_decoder_memusage.c \
	easy_encoder.c easy_encoder_memusage.c easy_preset.c \
	file_info.c \
	filter_buffer_decoder.c filter_buffer_encoder.c \
	filter_common.c filter_decoder.c filter_encoder.c \
	filter_flags_decoder.c filter_flags_encoder.c \
	hardware_cputhreads.c hardware_physmem.c \
	index.c index_decoder.c index_encoder.c index_hash.c \
	lzip_decoder.c microlzma_decoder.c microlzma_encoder.c \
	outqueue.c \
	stream_buffer_decoder.c stream_buffer_encoder.c \
	stream_decoder.c stream_decoder_mt.c \
	stream_encoder.c stream_encoder_mt.c \
	stream_flags_common.c stream_flags_decoder.c stream_flags_encoder.c \
	string_conversion.c \
	vli_decoder.c vli_encoder.c vli_size.c \
	delta_common.c delta_decoder.c delta_encoder.c \
	lz_decoder.c lz_encoder.c lz_encoder_mf.c \
	fastpos_table.c lzma2_decoder.c lzma2_encoder.c \
	lzma_decoder.c lzma_encoder.c \
	lzma_encoder_optimum_fast.c lzma_encoder_optimum_normal.c \
	lzma_encoder_presets.c \
	price_table.c \
	arm.c arm64.c armthumb.c ia64.c powerpc.c riscv.c \
	simple_coder.c simple_decoder.c simple_encoder.c sparc.c x86.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DHAVE_CONFIG_H -DPIC -fPIC -fvisibility=hidden -O2 \
	-I${.CURDIR} \
	-I${LZMA_DIR}/api \
	-I${LZMA_DIR}/common \
	-I${LZMA_DIR}/check \
	-I${LZMA_DIR}/lz \
	-I${LZMA_DIR}/rangecoder \
	-I${LZMA_DIR}/lzma \
	-I${LZMA_DIR}/delta \
	-I${LZMA_DIR}/simple \
	-I${XZ_ROOT}/common \
	-Wno-unused-parameter

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/usr/lib/liblzma.5.dylib \
	-Wl,-compatibility_version,6.0.0 \
	-Wl,-current_version,6.3.0 \
	-Wl,-exported_symbols_list,${.CURDIR}/exports.txt \
	-L${EDEN_SDKROOT}/usr/lib -lSystem

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include/lzma
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/liblzma.5.dylib
	ln -sfn liblzma.5.dylib ${SYSROOT_DIR}/usr/lib/liblzma.dylib
	cp -f ${LZMA_DIR}/api/lzma.h ${SYSROOT_DIR}/usr/include/
	cp -f ${LZMA_DIR}/api/lzma/*.h ${SYSROOT_DIR}/usr/include/lzma/
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/usr/lib" ]; then \
		mkdir -p ${EDEN_SDKROOT}/usr/include/lzma; \
		cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/liblzma.5.dylib; \
		ln -sfn liblzma.5.dylib ${EDEN_SDKROOT}/usr/lib/liblzma.dylib; \
		cp -f ${LZMA_DIR}/api/lzma.h ${EDEN_SDKROOT}/usr/include/; \
		cp -f ${LZMA_DIR}/api/lzma/*.h ${EDEN_SDKROOT}/usr/include/lzma/; \
	fi

.include <bsd.obj.mk>
