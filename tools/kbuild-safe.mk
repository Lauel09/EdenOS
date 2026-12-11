.include "${.CURDIR}/Makefile"
kseq: .PHONY
	REPO=${.CURDIR} BUILD=${.CURDIR:H}/build sh ${.CURDIR}/tools/kbuild-safe.sh

# Lane A1: arm64 XNU kernel (RELEASE ARM64 BCM2837) -> ../build/sysroot-arm64.
# Outputs stay in out/arm64-*; the x86_64 ../build/sysroot is never written.
karm64: .PHONY
	REPO=${.CURDIR} BUILD=${.CURDIR:H}/build TARGET_ARCH=arm64 sh ${.CURDIR}/tools/kbuild-arm64.sh
