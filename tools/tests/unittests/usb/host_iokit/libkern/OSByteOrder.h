// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_LIBKERN_OSBYTEORDER_H
#define _HOST_LIBKERN_OSBYTEORDER_H
#include <stdint.h>

static inline uint16_t OSSwapInt16(uint16_t x) {
    return __builtin_bswap16(x);
}
static inline uint32_t OSSwapInt32(uint32_t x) {
    return __builtin_bswap32(x);
}
static inline uint64_t OSSwapInt64(uint64_t x) {
    return __builtin_bswap64(x);
}

static inline uint16_t OSSwapLittleToHostInt16(uint16_t x) {
    return x;
}
static inline uint32_t OSSwapLittleToHostInt32(uint32_t x) {
    return x;
}
static inline uint64_t OSSwapLittleToHostInt64(uint64_t x) {
    return x;
}
static inline uint16_t OSSwapHostToLittleInt16(uint16_t x) {
    return x;
}
static inline uint32_t OSSwapHostToLittleInt32(uint32_t x) {
    return x;
}
static inline uint64_t OSSwapHostToLittleInt64(uint64_t x) {
    return x;
}
static inline uint16_t OSSwapBigToHostInt16(uint16_t x) {
    return OSSwapInt16(x);
}
static inline uint32_t OSSwapBigToHostInt32(uint32_t x) {
    return OSSwapInt32(x);
}
static inline uint64_t OSSwapBigToHostInt64(uint64_t x) {
    return OSSwapInt64(x);
}
static inline uint16_t OSSwapHostToBigInt16(uint16_t x) {
    return OSSwapInt16(x);
}
static inline uint32_t OSSwapHostToBigInt32(uint32_t x) {
    return OSSwapInt32(x);
}
static inline uint64_t OSSwapHostToBigInt64(uint64_t x) {
    return OSSwapInt64(x);
}

#define USBToHostWord(x) OSSwapLittleToHostInt16(x)
#define HostToUSBWord(x) OSSwapHostToLittleInt16(x)
#define USBToHostLong(x) OSSwapLittleToHostInt32(x)
#define HostToUSBLong(x) OSSwapHostToLittleInt32(x)
#endif
