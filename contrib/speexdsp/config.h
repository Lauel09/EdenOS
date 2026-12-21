/* SPDX-License-Identifier: BSD-3-Clause */
/* EdenOS build configuration for upstream xiph/speexdsp 1.2.1 */
#ifndef SPEEXDSP_CONFIG_H
#define SPEEXDSP_CONFIG_H

#define FLOATING_POINT 1
#define USE_SMALLFT 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_ALLOCA_H 1
#define STDC_HEADERS 1
#define EXPORT __attribute__((visibility("default")))

#if defined(__aarch64__) || defined(__arm64__)
#  define USE_NEON 1
#elif defined(__x86_64__)
#  define USE_SSE 1
#  define USE_SSE2 1
#endif

#endif /* SPEEXDSP_CONFIG_H */
