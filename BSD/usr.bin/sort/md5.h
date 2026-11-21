/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Local shim: FreeBSD sort uses libmd's MD5 API for its -R (random) sort
 * hash, but libmd is absent from the Apple SDK.  Apple's sort uses
 * CommonCrypto instead.  Map the libmd names onto Apple CommonCrypto (available
 * via libSystem's re-export of libcommonCrypto) so the unmodified FreeBSD
 * sort sources build against the Apple-faithful sysroot.
 */
#ifndef Y4_SORT_MD5_SHIM_H
#define Y4_SORT_MD5_SHIM_H

#include <CommonCrypto/CommonDigest.h>

typedef CC_MD5_CTX MD5_CTX;
#define MD5_DIGEST_LENGTH CC_MD5_DIGEST_LENGTH
#define MD5Init(c)        CC_MD5_Init(c)
#define MD5Update(c, d, n) CC_MD5_Update((c), (d), (CC_LONG)(n))
#define MD5Final(md, c)   CC_MD5_Final((md), (c))

#endif /* Y4_SORT_MD5_SHIM_H */
