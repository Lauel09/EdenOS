/* SPDX-License-Identifier: MPL-2.0 */
/* Eden Security: certificate OID and code-signing info/error CFString keys.
 * Values are host-pinned (tools/tests/B65-probe.host.txt): each key is the exact
 * string the macOS host returns. */
#include "SecEden.h"
#include "B65Consts.h"

static CFStringRef b65_cs(const char *s) {
    return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
}

#define X(n, v) CFStringRef n;
B65_CONSTS(X)
#undef X

__attribute__((constructor)) static void b65_init_constants(void) {
#define X(n, v) n = b65_cs(v);
    B65_CONSTS(X)
#undef X
}
