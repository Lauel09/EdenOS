/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Byte order helpers; both target architectures are little-endian.
 */
#ifndef EDEN_USB_SYS_ENDIAN_H
#define EDEN_USB_SYS_ENDIAN_H

#define	_LITTLE_ENDIAN 1234
#define	_BIG_ENDIAN 4321
#define	_BYTE_ORDER _LITTLE_ENDIAN
#define	BYTE_ORDER _BYTE_ORDER
#define	LITTLE_ENDIAN _LITTLE_ENDIAN
#define	BIG_ENDIAN _BIG_ENDIAN

#define	le16toh(x) ((uint16_t)(x))
#define	htole16(x) ((uint16_t)(x))
#define	le32toh(x) ((uint32_t)(x))
#define	htole32(x) ((uint32_t)(x))
#define	le64toh(x) ((uint64_t)(x))
#define	htole64(x) ((uint64_t)(x))
#define	be16toh(x) __builtin_bswap16((uint16_t)(x))
#define	htobe16(x) __builtin_bswap16((uint16_t)(x))
#define	be32toh(x) __builtin_bswap32((uint32_t)(x))
#define	htobe32(x) __builtin_bswap32((uint32_t)(x))

#endif /* EDEN_USB_SYS_ENDIAN_H */
