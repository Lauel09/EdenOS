# SPDX-License-Identifier: MPL-2.0
# Libraries/libpcap/Makefile -- Dual-arch (arm64 + amd64) direct build/stage of
# upstream libpcap 1.11.1 (BSD-3-Clause) as /usr/lib/libpcap.A.dylib.

SUBDIR =
MK_WERROR = no
MK_MANCOMPRESS = no

GMAKE ?= gmake
SRCDIR ?= ${.CURDIR}

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
PCAP_ARCH = arm64
PCAP_ARCH_FLAGS =
.else
PCAP_ARCH = x86_64
PCAP_ARCH_FLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

PCAP_BUILDDIR = ${.OBJDIR}/build
PCAP_CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-arch ${PCAP_ARCH} ${PCAP_ARCH_FLAGS} -O2 -fPIC -fno-common -fvisibility=hidden \
	-DBUILDING_PCAP -Dpcap_EXPORTS -DHAVE_CONFIG_H -I${SRCDIR} -I${PCAP_BUILDDIR}
PCAP_LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-arch ${PCAP_ARCH} ${PCAP_ARCH_FLAGS} \
	-L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-Wl,-search_paths_first

PCAP_SRCS = \
	pcap-bpf.c \
	fad-getad.c \
	pcap.c \
	gencode.c \
	optimize.c \
	nametoaddr.c \
	etherent.c \
	fmtutils.c \
	pcap-util.c \
	pcap-new.c \
	savefile.c \
	sf-pcap.c \
	sf-pcapng.c \
	pcap-common.c \
	bpf_image.c \
	bpf_filter.c \
	bpf_dump.c

PCAP_GENSRCS = scanner.c grammar.c

PCAP_PUBHDR = \
	pcap.h \
	pcap-bpf.h \
	pcap-namedb.h \
	pcap/bluetooth.h \
	pcap/bpf.h \
	pcap/can_socketcan.h \
	pcap/compiler-tests.h \
	pcap/dlt.h \
	pcap/funcattrs.h \
	pcap/ipnet.h \
	pcap/namedb.h \
	pcap/nflog.h \
	pcap/pcap-inttypes.h \
	pcap/pcap.h \
	pcap/sll.h \
	pcap/socket.h \
	pcap/usb.h \
	pcap/vlan.h

all:
	rm -rf ${PCAP_BUILDDIR}
	mkdir -p ${PCAP_BUILDDIR}
	sed 's/@REENTRANT_PARSER@/%pure-parser/' ${SRCDIR}/grammar.y.in > ${PCAP_BUILDDIR}/grammar.y
	cd ${PCAP_BUILDDIR} && flex -P pcap_ --header-file=scanner.h --nounput -o scanner.c ${SRCDIR}/scanner.l
	cd ${PCAP_BUILDDIR} && bison -p pcap_ -o grammar.c -d grammar.y
	for _s in ${PCAP_SRCS}; do ${CC} ${PCAP_CFLAGS} -c ${SRCDIR}/$$_s -o ${PCAP_BUILDDIR}/$${_s%.c}.o || exit 1; done
	for _s in ${PCAP_GENSRCS}; do ${CC} ${PCAP_CFLAGS} -c ${PCAP_BUILDDIR}/$$_s -o ${PCAP_BUILDDIR}/$${_s%.c}.o || exit 1; done
	${CC} ${PCAP_CFLAGS} -dynamiclib -fuse-ld=${LD} \
	    -Wl,-install_name,/usr/lib/libpcap.A.dylib \
	    -Wl,-compatibility_version,1.0.0 \
	    -Wl,-current_version,1.0.0 \
	    ${PCAP_BUILDDIR}/*.o \
	    -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	    -lSystem -o ${.OBJDIR}/libpcap.A.dylib
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include/pcap \
	    ${EDEN_SDKROOT}/usr/lib ${EDEN_SDKROOT}/usr/include/pcap
	cp -f ${.OBJDIR}/libpcap.A.dylib ${SYSROOT_DIR}/usr/lib/libpcap.A.dylib
	cp -f ${.OBJDIR}/libpcap.A.dylib ${EDEN_SDKROOT}/usr/lib/libpcap.A.dylib
.for _h in ${PCAP_PUBHDR}
	mkdir -p ${SYSROOT_DIR}/usr/include/${_h:H} ${EDEN_SDKROOT}/usr/include/${_h:H}
	cp -f ${SRCDIR}/${_h} ${SYSROOT_DIR}/usr/include/${_h}
	cp -f ${SRCDIR}/${_h} ${EDEN_SDKROOT}/usr/include/${_h}
.endfor
