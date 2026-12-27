# SPDX-License-Identifier: MPL-2.0
# Libraries/libpcap/Makefile -- Dual-arch (arm64 + amd64) build/stage of
# upstream libpcap 1.11.1 (BSD-3-Clause) as /usr/lib/libpcap.A.dylib.

SUBDIR =
MK_WERROR = no
MK_MANCOMPRESS = no

GMAKE ?= gmake
SRCDIR ?= ${.CURDIR}

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
PCAP_ARCH = arm64
PCAP_HOST = aarch64-apple-darwin
PCAP_ARCH_FLAGS =
.else
PCAP_ARCH = x86_64
PCAP_HOST = x86_64-apple-darwin
PCAP_ARCH_FLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif

CONFIG_GUESS != sh ${SRCDIR}/config.guess 2>/dev/null || echo aarch64-apple-darwin

PCAP_BUILDDIR = ${.OBJDIR}/build
PCAP_CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-arch ${PCAP_ARCH} ${PCAP_ARCH_FLAGS} -O2 -fPIC -fno-common
PCAP_LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-arch ${PCAP_ARCH} ${PCAP_ARCH_FLAGS} \
	-L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib \
	-Wl,-search_paths_first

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
	cd ${PCAP_BUILDDIR} && \
	    CC=${CC} CFLAGS="${PCAP_CFLAGS}" LDFLAGS="${PCAP_LDFLAGS}" \
	    AR=${AR} RANLIB=${RANLIB} \
	    ${SRCDIR}/configure \
	        --build=${CONFIG_GUESS} --host=${PCAP_HOST} \
	        --prefix=/usr \
	        --disable-shared --enable-static --disable-universal \
	        --disable-dbus --disable-rdma --disable-bluetooth \
	        --disable-usb --disable-netmap
	cd ${PCAP_BUILDDIR} && MAKEFLAGS= ${GMAKE} -j4 libpcap.a
	${CC} ${PCAP_CFLAGS} -dynamiclib -fuse-ld=${LD} \
	    -Wl,-install_name,/usr/lib/libpcap.A.dylib \
	    -Wl,-compatibility_version,1.0.0 \
	    -Wl,-current_version,1.0.0 \
	    -Wl,-force_load,${PCAP_BUILDDIR}/libpcap.a \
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
