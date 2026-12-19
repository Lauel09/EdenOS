/* SPDX-License-Identifier: MPL-2.0 */
/*
 * config.h — EdenOS dual-arch (arm64 + x86_64) configuration for XZ 5.8.3 liblzma.
 * Targets /usr/lib/liblzma.5.dylib (macOS 26 ABI: compat 6.0.0, current 6.3.0).
 */
#ifndef EDEN_LIBLZMA_CONFIG_H
#define EDEN_LIBLZMA_CONFIG_H

#define PACKAGE_NAME "XZ Utils"
#define PACKAGE_VERSION "5.8.3"
#define PACKAGE_BUGREPORT "xz@tukaani.org"
#define PACKAGE_URL "https://tukaani.org/xz/"

#define ASSUME_RAM 128

/* Threading: POSIX pthreads (macOS/EdenOS has no pthread_condattr_setclock). */
#define MYTHREAD_POSIX 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_DECL_CLOCK_MONOTONIC 1

/* Hardware detection via Darwin sysctl. */
#define TUKLIB_CPUCORES_SYSCTL 1
#define TUKLIB_PHYSMEM_SYSCTL 1
#define TUKLIB_FAST_UNALIGNED_ACCESS 1

/* Integrity checks. */
#define HAVE_CHECK_CRC32 1
#define HAVE_CHECK_CRC64 1
#define HAVE_CHECK_SHA256 1

/* Encoders & Decoders. */
#define HAVE_ENCODERS 1
#define HAVE_DECODERS 1
#define HAVE_LZIP_DECODER 1
#define HAVE_MICROLZMA 1

#define HAVE_ENCODER_LZMA1 1
#define HAVE_ENCODER_LZMA2 1
#define HAVE_ENCODER_DELTA 1
#define HAVE_ENCODER_X86 1
#define HAVE_ENCODER_POWERPC 1
#define HAVE_ENCODER_IA64 1
#define HAVE_ENCODER_ARM 1
#define HAVE_ENCODER_ARMTHUMB 1
#define HAVE_ENCODER_ARM64 1
#define HAVE_ENCODER_SPARC 1
#define HAVE_ENCODER_RISCV 1

#define HAVE_DECODER_LZMA1 1
#define HAVE_DECODER_LZMA2 1
#define HAVE_DECODER_DELTA 1
#define HAVE_DECODER_X86 1
#define HAVE_DECODER_POWERPC 1
#define HAVE_DECODER_IA64 1
#define HAVE_DECODER_ARM 1
#define HAVE_DECODER_ARMTHUMB 1
#define HAVE_DECODER_ARM64 1
#define HAVE_DECODER_SPARC 1
#define HAVE_DECODER_RISCV 1

/* Match finders. */
#define HAVE_MF_HC3 1
#define HAVE_MF_HC4 1
#define HAVE_MF_BT2 1
#define HAVE_MF_BT3 1
#define HAVE_MF_BT4 1

/* Standard C / POSIX / Darwin headers and compiler features. */
#define HAVE_DLFCN_H 1
#define HAVE_FCNTL_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDBOOL_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_VISIBILITY 1
#define HAVE___BUILTIN_ASSUME_ALIGNED 1
#define HAVE___BUILTIN_BSWAPXX 1
#define HAVE_FUNC_ATTRIBUTE_CONSTRUCTOR 1
#define SIZEOF_SIZE_T 8

#endif /* EDEN_LIBLZMA_CONFIG_H */
