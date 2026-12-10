/* D4 step 3 probe: CCBigNum* public API + RFC 3526 DH, host vs guest. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int CCStatus;
typedef struct _CCBigNumRef *CCBigNumRef;
extern CCBigNumRef CCCreateBigNum(CCStatus *);
extern void CCBigNumFree(CCBigNumRef);
extern CCBigNumRef CCBigNumFromHexString(CCStatus *, const char *);
extern char *CCBigNumToHexString(CCStatus *, const CCBigNumRef);
extern CCBigNumRef CCBigNumFromDecimalString(CCStatus *, const char *);
extern char *CCBigNumToDecimalString(CCStatus *, const CCBigNumRef);
extern uint32_t CCBigNumBitCount(const CCBigNumRef);
extern uint32_t CCBigNumByteCount(const CCBigNumRef);
extern uint32_t CCBigNumZeroLSBCount(const CCBigNumRef);
extern int CCBigNumCompare(const CCBigNumRef, const CCBigNumRef);
extern int CCBigNumCompareI(const CCBigNumRef, uint32_t);

extern int CCBigNumIsZero(CCStatus *, const CCBigNumRef);
extern int CCBigNumIsPrime(CCStatus *, const CCBigNumRef);
extern CCStatus CCBigNumSetI(CCBigNumRef, uint64_t);
extern uint32_t CCBigNumGetI(CCStatus *, const CCBigNumRef);
extern CCStatus CCBigNumAdd(CCBigNumRef, const CCBigNumRef, const CCBigNumRef);
extern CCStatus CCBigNumSub(CCBigNumRef, const CCBigNumRef, const CCBigNumRef);
extern CCStatus CCBigNumMul(CCBigNumRef, const CCBigNumRef, const CCBigNumRef);
extern CCStatus CCBigNumDiv(CCBigNumRef, CCBigNumRef, const CCBigNumRef, const CCBigNumRef);
extern CCStatus CCBigNumMod(CCBigNumRef, CCBigNumRef, CCBigNumRef);


extern CCStatus CCBigNumModExp(CCBigNumRef, const CCBigNumRef, const CCBigNumRef, const CCBigNumRef);






static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static void hexline(const char *tag, CCBigNumRef b) {
    CCStatus st; char *s = CCBigNumToHexString(&st, b);
    printf("%s %d %s\n", tag, st, s ? s : "(null)"); free(s);
}
int main(void) {
    setbuf(stdout, NULL);
    CCStatus st;
    CCBigNumRef a = CCBigNumFromHexString(&st, "0f1e2d3c4b5a69788796a5b4c3d2e1f0");
    hexline("FROMHEX", a);
    printf("COUNTS %u %u %u\n", CCBigNumBitCount(a), CCBigNumByteCount(a), CCBigNumZeroLSBCount(a));
    CCBigNumRef b = CCBigNumFromDecimalString(&st, "123456789012345678901234567890");
    char *dec = CCBigNumToDecimalString(&st, b); printf("DEC %d %s\n", st, dec); free(dec);
    CCBigNumRef z = CCCreateBigNum(&st);
    printf("ZERO %d %d %d\n", CCBigNumIsZero(&st, z), 0, CCBigNumCompare(a, z));
    CCBigNumSetI(z, 65537);
    printf("SETI %u %d %d\n", CCBigNumGetI(&st, z), CCBigNumCompareI(z, 65537), CCBigNumCompareI(z, 65536));
    CCBigNumRef r = CCCreateBigNum(&st);
    CCBigNumAdd(r, a, z); hexline("ADD", r);
    CCBigNumSub(r, a, z); hexline("SUB", r);
    CCBigNumMul(r, a, z); hexline("MUL", r);
    CCBigNumRef m = CCBigNumFromHexString(&st, "ffffffffffffffffffffffffffffffff");
    CCBigNumRef q = CCCreateBigNum(&st), rem = CCCreateBigNum(&st);
    CCBigNumDiv(q, rem, a, z); hexline("DIVQ", q); hexline("DIVR", rem);
    CCBigNumMod(rem, a, m); hexline("MOD", rem);
    CCBigNumRef bs = CCBigNumFromHexString(&st, "3"), pw = CCBigNumFromHexString(&st, "5");
    CCBigNumModExp(r, bs, pw, z); hexline("MODEXP", r);
    CCBigNumRef small = CCBigNumFromHexString(&st, "10001");
    printf("PRIME %d %d\n", CCBigNumIsPrime(&st, small), CCBigNumIsPrime(&st, z));
    CCBigNumFree(a); CCBigNumFree(b); CCBigNumFree(z); CCBigNumFree(r); CCBigNumFree(bs); CCBigNumFree(pw);
    CCBigNumFree(m); CCBigNumFree(q); CCBigNumFree(rem); CCBigNumFree(small);
    return 0;
}
