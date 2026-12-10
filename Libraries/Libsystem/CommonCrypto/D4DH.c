/* D4 DH (RFC 2409/3526) - ungated work in progress for sprint-11 D4 leg 2.
 * Split from D4BNapi.c; not in Makefile until its host-vector gate passes.
 */
#include "D4BN.h"
#include <stdlib.h>
#include <string.h>
extern int CCRandomGenerateBytes(void *, size_t);
/* ------------------------------- DH ------------------------------------- */
typedef struct CCDHRef_s *CCDHRef;
typedef struct CCDHParameters_s *CCDHParameters;
struct CCDHParameters_s { d4bn p, g; };
struct CCDHRef_s { CCDHParameters parms; d4bn x, y; };
static struct CCDHParameters_s dh2, dh5;
/* RFC 2409 group 2 (1024-bit MODP) and RFC 3526 group 5 (1536-bit MODP). */
static const char *dh2_p =
"ffffffffffffffffc90fdaa22168c234c4c6628b80dc1cd129024e088a67cc74"
"020bbea63b139b22514a08798e3404ddef9519b3cd3a431b302b0a6df25f1437"
"4fe1356d6d51c245e485b576625e7ec6f44c42e9a637ed6b0bff5cb6f406b7ed"
"ee386bfb5a899fa5ae9f24117c4b1fe649286651ece65381ffffffffffffffff";
static const char *dh5_p =
"ffffffffffffffffc90fdaa22168c234c4c6628b80dc1cd129024e088a67cc74"
"020bbea63b139b22514a08798e3404ddef9519b3cd3a431b302b0a6df25f1437"
"4fe1356d6d51c245e485b576625e7ec6f44c42e9a637ed6b0bff5cb6f406b7ed"
"ee386bfb5a899fa5ae9f24117c4b1fe649286651ece45b3dc2007cb8a163bf05"
"98da48361c55d39a69163fa8fd24cf5f83655d23dca3ad961c62f356208552bb"
"9ed529077096966d670c354e4abc9804f1746c08ca237327ffffffffffffffff";
static void dh_init(void) {
    static int done = 0;
    if (done) return;
    d4bn_from_hex(&dh2.p, dh2_p); d4bn_set_u32(&dh2.g, 2);
    d4bn_from_hex(&dh5.p, dh5_p); d4bn_set_u32(&dh5.g, 2);
    done = 1;
}
const CCDHParameters kCCDHRFC2409Group2 = (void *)&dh2;
const CCDHParameters kCCDHRFC3526Group5 = (void *)&dh5;
CCDHRef CCDHCreate(CCDHParameters p) {
    dh_init();
    if (!p) return NULL;
    CCDHRef r = calloc(1, sizeof *r);
    if (r) r->parms = p;
    return r;
}
void CCDHRelease(CCDHRef r) { free(r); }
/* Test/derivation hook: install a fixed private exponent x and publish y. */
void D4DHSetPrivate(CCDHRef r, const void *priv, size_t len) {
    if (!r || !priv || !len) return;
    d4bn_from_be(&r->x, priv, len);
    dh_init();
    d4bn_modexp(&r->y, &r->parms->g, &r->x, &r->parms->p);
}
int CCDHGenerateKey(CCDHRef r, void *out, size_t *outLen) {
    if (!r || !out || !outLen) return -1;
    size_t n = (size_t)d4bn_bytelen(&r->parms->p);
    if (*outLen < n) { *outLen = n; return -1; }
    unsigned char buf[256];
    if (n > sizeof buf) return -1;
    if (CCRandomGenerateBytes(buf, n)) return -1;
    d4bn_from_be(&r->x, buf, n);
    d4bn_mod(&r->x, &r->x, &r->parms->p);
    if (!r->x.used) d4bn_set_u32(&r->x, 1);
    d4bn_modexp(&r->y, &r->parms->g, &r->x, &r->parms->p);
    d4bn_to_be(&r->y, out, n); *outLen = n; return (int)n;
}
int CCDHComputeKey(unsigned char *shared, size_t *sharedLen, const void *peer,
                   size_t peerLen, CCDHRef r) {
    if (!r || !shared || !sharedLen || !peer) return -1;
    size_t n = (size_t)d4bn_bytelen(&r->parms->p);
    if (*sharedLen < n) { *sharedLen = n; return -1; }
    d4bn py; d4bn_from_be(&py, peer, peerLen);
    d4bn s; d4bn_modexp(&s, &py, &r->x, &r->parms->p);
    d4bn_to_be(&s, shared, n); *sharedLen = n; return (int)n;
}
CCDHParameters CCDHParametersCreateFromData(const void *p, size_t pl, const void *g, size_t gl, size_t l) {
    if (!p || !g) return NULL;
    struct CCDHParameters_s *r = calloc(1, sizeof *r);
    if (r) { d4bn_from_be(&r->p, p, pl); d4bn_from_be(&r->g, g, gl); }
    (void)l; return r;
}
void CCDHParametersRelease(CCDHParameters p) { free(p); }
