/* SPDX-License-Identifier: MPL-2.0 */
/* Eden Security: certificate OID and code-signing info/error CFString keys.
 * Values are host-pinned (tools/tests/B65-probe.host.txt): each key is the exact
 * string the macOS host returns. */
#include "SecEden.h"
#include "B65Consts.h"

/* Compile-time CFSTR constants: Security may be initialized by dyld before
 * CoreFoundation's constructor in a dependency cycle. */
#define X(n, v) CFStringRef n = CFSTR(v);
B65_CONSTS(X)
#undef X

