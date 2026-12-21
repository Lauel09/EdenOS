# liblzma 5.4.3 -- Apple macOS's xz version (tukaani-project/xz v5.4.3,
# 0BSD/public-domain source; COPYING retained).  Built as
# /usr/lib/liblzma.5.dylib with the SDK's install name and current version.
MK_WERROR = no
LIB = lzma
MAJOR = 5

SRCS = \
	check/check.c check/crc32_fast.c check/crc32_table.c \
	check/crc64_fast.c check/crc64_table.c check/sha256.c \
	common/alone_decoder.c common/alone_encoder.c common/auto_decoder.c \
	common/block_buffer_decoder.c common/block_buffer_encoder.c \
	common/block_decoder.c common/block_encoder.c \
	common/block_header_decoder.c common/block_header_encoder.c \
	common/block_util.c common/common.c common/easy_buffer_encoder.c \
	common/easy_decoder_memusage.c common/easy_encoder_memusage.c \
	common/easy_encoder.c common/easy_preset.c common/file_info.c \
	common/filter_buffer_decoder.c common/filter_buffer_encoder.c \
	common/filter_common.c common/filter_decoder.c common/filter_encoder.c \
	common/filter_flags_decoder.c common/filter_flags_encoder.c \
	common/hardware_cputhreads.c common/hardware_physmem.c \
	common/index_decoder.c common/index_encoder.c common/index_hash.c \
	common/index.c common/lzip_decoder.c \
	common/microlzma_decoder.c common/microlzma_encoder.c \
	common/outqueue.c common/stream_buffer_decoder.c \
	common/stream_buffer_encoder.c common/stream_decoder_mt.c \
	common/stream_decoder.c common/stream_encoder_mt.c \
	common/stream_encoder.c common/stream_flags_common.c \
	common/stream_flags_decoder.c common/stream_flags_encoder.c \
	common/string_conversion.c common/vli_decoder.c common/vli_encoder.c \
	common/vli_size.c common/tuklib_cpucores.c common/tuklib_physmem.c \
	delta/delta_common.c delta/delta_decoder.c delta/delta_encoder.c \
	lz/lz_decoder.c lz/lz_encoder_mf.c lz/lz_encoder.c \
	lzma/fastpos_table.c lzma/lzma_decoder.c \
	lzma/lzma_encoder_optimum_fast.c lzma/lzma_encoder_optimum_normal.c \
	lzma/lzma_encoder_presets.c lzma/lzma_encoder.c \
	lzma/lzma2_decoder.c lzma/lzma2_encoder.c \
	rangecoder/price_table.c \
	simple/arm.c simple/arm64.c simple/armthumb.c simple/ia64.c \
	simple/powerpc.c simple/simple_coder.c simple/simple_decoder.c \
	simple/simple_encoder.c simple/sparc.c simple/x86.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${.CURDIR} -I${.CURDIR}/api -I${.CURDIR}/common -I${.CURDIR}/check \
	-I${.CURDIR}/lz -I${.CURDIR}/rangecoder -I${.CURDIR}/lzma \
	-I${.CURDIR}/delta -I${.CURDIR}/simple \
	-DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_ -Wno-everything
ACFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}
LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: lib${LIB}.${MAJOR}.dylib

lib${LIB}.${MAJOR}.dylib: lib${LIB}.a
	${NM} -gU lib${LIB}.a | awk 'NF >= 3 {print $$NF}' \
	    | sort -u > all-symbols.txt
	grep '^_' ${.CURDIR}/exports.txt | sort -u > sdk-symbols.txt
	comm -23 all-symbols.txt sdk-symbols.txt > unexported.txt
	${CC} ${LDFLAGS} -dynamiclib -o ${.TARGET} \
	    -Wl,-force_load,lib${LIB}.a \
	    -Wl,-unexported_symbols_list,${.OBJDIR}/unexported.txt \
	    -Wl,-current_version,6.3 -Wl,-compatibility_version,6 \
	    -Wl,-install_name,/usr/lib/lib${LIB}.${MAJOR}.dylib
	mkdir -p ${SYSROOT_DIR}/usr/lib
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/lib${LIB}.${MAJOR}.dylib
.for dest in ${SYSROOT_DIR} ${EDEN_SDKROOT}
	mkdir -p ${dest}/usr/include/lzma
	cp -f ${.CURDIR}/api/lzma.h ${dest}/usr/include/
	cp -f ${.CURDIR}/api/lzma/*.h ${dest}/usr/include/lzma/
	mkdir -p ${dest}/usr/lib
	cp -f ${.TARGET} ${dest}/usr/lib/lib${LIB}.${MAJOR}.dylib
	ln -sfn lib${LIB}.${MAJOR}.dylib ${dest}/usr/lib/lib${LIB}.dylib
.endfor

.include <bsd.lib.mk>
