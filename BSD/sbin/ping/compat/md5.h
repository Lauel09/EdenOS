// SPDX-License-Identifier: MPL-2.0
// libmd MD5 API on Darwin, backed by CommonCrypto.
#ifndef _PING_COMPAT_MD5_H
#define _PING_COMPAT_MD5_H

#include <CommonCrypto/CommonDigest.h>

typedef CC_MD5_CTX MD5_CTX;

#define MD5Init(c)		CC_MD5_Init(c)
#define MD5Update(c, data, len)	CC_MD5_Update((c), (data), (CC_LONG)(len))
#define MD5Final(digest, c)	CC_MD5_Final((digest), (c))

#endif
