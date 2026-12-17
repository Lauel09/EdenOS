# x86_64 set (unchanged): all 18 kexts.  arm64 set: the QEMU virt guest
# needs (PCIe via device tree, AHCI on PCIe, USB xHCI) minus the x86-only
# AppleAPIC/AppleI386PCI/ApplePS2Controller/IOATAFamily/AppleIntelPIIXATA.
# IOACPIFamily stays x86-only here: the in-tree import is the i386 ACPI
# platform expert (ACPICPU/ACPIRTC include <i386/...>); arm64 IOPCIFamily
# gets PCIe ECAM ranges from the device tree instead (Docs/arm64/A5.md).
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
SUBDIR = IOPCIFamily IOStorageFamily IONVMEFamily IOVirtIOFamily \
	 IOVirtIOBlock msdosfs hfs AppleFileSystemDriver \
	 RavynAHCIPort IOGraphics corecrypto pthread IOHIDFamily \
	 RavynVirtIOHID RavynXHCIPort IOUSBFamily \
	 IONetworkingFamily RavynVirtIONet RavynVirtIOConsole IOSurface
.else
SUBDIR = AppleAPIC IOACPIFamily IOPCIFamily AppleI386PCI IOStorageFamily IONVMEFamily \
	 IOVirtIOFamily IOVirtIOBlock IOATAFamily \
	 AppleIntelPIIXATA msdosfs hfs AppleFileSystemDriver RavynAHCIPort \
	 IOGraphics corecrypto pthread IOHIDFamily ApplePS2Controller \
         RavynVirtIOHID RavynXHCIPort IOUSBFamily \
	 IONetworkingFamily RavynVirtIONet RavynVirtIOConsole IOSurface
.endif

# All 18 kexts must build on every host; only the prelinked cache is
# host-dependent.  plktool is a Linux port (OpenSSL, glibc <byteswap.h>, the
# in-tree CoreFoundation) and cannot be built on macOS, so skip the cache there
# with an explicit message rather than failing after every kext has been built.
# The D1 gate consumes System/Library/Kernels/kernel, which this does not touch;
# a Darwin boot still needs Apple's kextcache or a real plktool port.
.if "${.MAKE.OS}" == "Darwin"
all: ${SUBDIR}
	@echo "Skipping prelinked kernel cache: plktool is Linux-only (see Developer/Default.xctoolchain/plktool/Makefile)"
.else
all: kernelcache
.endif
# hfs_encodings is a SUBDIR of hfs, so the ${SUBDIR} loop misses it;
# hfs.kext needs it at boot (cf. the kernelcache list below).
.for target_dir in ${RAVYN_SDKROOT}/System/Library/Extensions \
  ${SYSROOT_DIR}/System/Library/Extensions
	mkdir -p ${target_dir}
.for kext in ${SUBDIR}
	cp -fR ${.OBJDIR}/${kext}/${kext:S/IOGraphics/IOGOPFramebuffer/:S/IOSurface/IOSurfaceRoot/}.kext ${target_dir}/
.endfor
	cp -fR ${.OBJDIR}/hfs/hfs_encodings/hfs_encodings.kext ${target_dir}/
.endfor

EXTENSIONS = ${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/Extensions
XNU_OBJDIR = ${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu

kernelcache: ${SUBDIR}
	@echo Generating prelinked kernel cache
	${TOOLS}/plktool ${.OBJDIR}/${.TARGET}.tmp \
	${XNU_OBJDIR}/sym/kernel \
	${XNU_OBJDIR}/sym/System.kext \
	${XNU_OBJDIR}/sym/System.kext/PlugIns/* \
	${EXTENSIONS}/IOACPIFamily/IOACPIFamily.kext \
	${EXTENSIONS}/AppleAPIC/AppleAPIC.kext \
	${EXTENSIONS}/ApplePS2Controller/ApplePS2Controller.kext \
	${EXTENSIONS}/IOPCIFamily/IOPCIFamily.kext \
	${EXTENSIONS}/AppleI386PCI/AppleI386PCI.kext \
	${EXTENSIONS}/corecrypto/corecrypto.kext \
	${EXTENSIONS}/pthread/pthread.kext \
	${EXTENSIONS}/RavynAHCIPort/RavynAHCIPort.kext \
	${EXTENSIONS}/IOATAFamily/IOATAFamily.kext \
	${EXTENSIONS}/IOStorageFamily/IOStorageFamily.kext \
	${EXTENSIONS}/AppleFileSystemDriver/AppleFileSystemDriver.kext \
	${EXTENSIONS}/hfs/hfs_encodings/hfs_encodings.kext \
	${EXTENSIONS}/hfs/hfs.kext \
	${EXTENSIONS}/IOGraphics/IOGOPFramebuffer.kext \
	${EXTENSIONS}/IOHIDFamily/IOHIDFamily.kext \
	${EXTENSIONS}/IOUSBFamily/IOUSBFamily.kext \
	${EXTENSIONS}/RavynXHCIPort/RavynXHCIPort.kext \
	${EXTENSIONS}/RavynVirtIOConsole/RavynVirtIOConsole.kext \
	${EXTENSIONS}/IOSurface/IOSurfaceRoot.kext
	chmod 0644 ${.TARGET}.tmp
	${LIPO} -create -output ${.OBJDIR}/${.TARGET} \
	  -arch x86_64 ${.OBJDIR}/${.TARGET}.tmp
	cp -f ${.OBJDIR}/${.TARGET} ${ROOT_BINARY_DIR}

.include <bsd.subdir.mk>
