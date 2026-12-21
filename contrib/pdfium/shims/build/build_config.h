// SPDX-License-Identifier: MPL-2.0
// Minimal Chromium build/build_config.h shim for GN-free PDFium on EdenOS (Darwin arm64/amd64).
// Uses POSIX + FreeType + AGG backend (IS_LINUX=1, IS_APPLE=0) to avoid circular dependency
// on CoreGraphics (CoreGraphics -> Onyx2D -> libpdfium).
#ifndef EDEN_PDFIUM_BUILD_BUILD_CONFIG_H_
#define EDEN_PDFIUM_BUILD_BUILD_CONFIG_H_

#define BUILDFLAG_CAT_INDIRECT(a, b) a##b
#define BUILDFLAG_CAT(a, b) BUILDFLAG_CAT_INDIRECT(a, b)
#define BUILDFLAG(flag) (BUILDFLAG_CAT(BUILDFLAG_INTERNAL_, flag)())

#define BUILDFLAG_INTERNAL_IS_APPLE() (0)
#define BUILDFLAG_INTERNAL_IS_MAC() (0)
#define BUILDFLAG_INTERNAL_IS_IOS() (0)
#define BUILDFLAG_INTERNAL_IS_POSIX() (1)
#define BUILDFLAG_INTERNAL_IS_WIN() (0)
#define BUILDFLAG_INTERNAL_IS_LINUX() (1)
#define BUILDFLAG_INTERNAL_IS_CHROMEOS() (0)
#define BUILDFLAG_INTERNAL_IS_ANDROID() (0)
#define BUILDFLAG_INTERNAL_IS_FUCHSIA() (0)
#define BUILDFLAG_INTERNAL_IS_BSD() (0)
#define BUILDFLAG_INTERNAL_IS_FREEBSD() (0)
#define BUILDFLAG_INTERNAL_IS_OPENBSD() (0)
#define BUILDFLAG_INTERNAL_IS_NETBSD() (0)
#define BUILDFLAG_INTERNAL_IS_SOLARIS() (0)
#define BUILDFLAG_INTERNAL_IS_AIX() (0)
#define BUILDFLAG_INTERNAL_IS_ASMJS() (0)
#define BUILDFLAG_INTERNAL_IS_WASM() (0)

#define OS_POSIX 1
#define OS_LINUX 1

#if defined(__clang__) || defined(__GNUC__)
#define COMPILER_GCC 1
#endif

#if defined(__aarch64__) || defined(__arm64__)
#define ARCH_CPU_ARM_FAMILY 1
#define ARCH_CPU_ARM64 1
#define ARCH_CPU_64_BITS 1
#define ARCH_CPU_LITTLE_ENDIAN 1
#elif defined(__x86_64__) || defined(__amd64__)
#define ARCH_CPU_X86_FAMILY 1
#define ARCH_CPU_X86_64 1
#define ARCH_CPU_64_BITS 1
#define ARCH_CPU_LITTLE_ENDIAN 1
#else
#error "Unsupported EdenOS target architecture for PDFium"
#endif

#define WCHAR_T_IS_32_BIT 1
#define WCHAR_T_IS_UTF32 1

#endif  // EDEN_PDFIUM_BUILD_BUILD_CONFIG_H_
