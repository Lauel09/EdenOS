#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
typedef unsigned __int128 u128;
typedef __int128 i128;
i128 __divti3(i128, i128); i128 __modti3(i128, i128);
u128 __udivti3(u128, u128); u128 __umodti3(u128, u128);
int __clzti2(u128);
i128 __fixdfti(double); i128 __fixsfti(float); i128 __fixunsdfti(double); i128 __fixunssfti(float);
double __floattidf(i128); float __floattisf(i128); double __floatuntidf(u128); float __floatuntisf(u128);
float __extendhfsf2(uint16_t); uint16_t __truncsfhf2(float); uint16_t __truncdfhf2(double);
uint16_t __gnu_f2h_ieee(float); float __gnu_h2f_ieee(uint16_t);
_Complex double __muldc3(double, double, double, double);
_Complex double __divdc3(double, double, double, double);
double __powidf2(double, int);
uint32_t __atomic_fetch_add_4(void *, uint32_t);
bool __atomic_compare_exchange_4(void *, uint32_t *, uint32_t);
uint32_t __atomic_load_4(void *);
int __absvsi2(int); long long __divdi3(long long, long long);
long long __fixdfdi(double); double __floatdidf(long long);
int __popcountdi2(unsigned long long);
void atomic_flag_clear(volatile void *); bool atomic_flag_test_and_set(volatile void *);
static void p128(const char *n, u128 v) { char b[64]; int i = 63; b[i] = 0; if (!v) { printf("%s=0\n", n); return; } while (v) { b[--i] = (char)('0' + (int)(v % 10)); v /= 10; } printf("%s=%s\n", n, b + i); }
static void pi128(const char *n, i128 v) { if (v < 0) { printf("%s=-", n); p128("", (u128)(-(v + 1)) + 1); } else p128(n, (u128)v); }
static uint64_t dbits(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
static uint32_t fbits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
int main(void) {
    int fails = 0;
    pi128("divti3", __divti3((i128)1 << 100, 3));
    pi128("modti3", __modti3(-((i128)1 << 100), 7));
    p128("udivti3", __udivti3(((u128)1 << 120) + 5, 11));
    p128("umodti3", __umodti3(((u128)1 << 120) + 5, 11));
    printf("clzti2=%d\n", __clzti2(((u128)1 << 100) | 1));
    pi128("fixdfti", __fixdfti(3.99e30));
    pi128("fixsfti", __fixsfti(-12345.75f));
    pi128("fixunsdfti", __fixunsdfti(1.5e25));
    printf("floattidf.bits=%016llx\n", (unsigned long long)dbits(__floattidf(((i128)1 << 70) + 12345)));
    printf("floattisf.bits=%08x\n", fbits(__floattisf(-((i128)1 << 60))));
    printf("floatuntidf.bits=%016llx\n", (unsigned long long)dbits(__floatuntidf(((u128)1 << 90) + 7)));
    printf("floatuntisf.bits=%08x\n", fbits(__floatuntisf(((u128)1 << 80) + 3)));
    printf("extendhfsf2.bits=%08x\n", fbits(__extendhfsf2(0x3c00)));
    printf("truncsfhf2=%04x\n", __truncsfhf2(1.5f));
    printf("truncdfhf2=%04x\n", __truncdfhf2(-2.25));
    printf("gnu_f2h=%04x\n", __gnu_f2h_ieee(65504.0f));
    printf("gnu_h2f.bits=%08x\n", fbits(__gnu_h2f_ieee(0x0001)));
    _Complex double m = __muldc3(1.0, 2.0, 3.0, 4.0);
    printf("muldc3=%.17g,%.17g\n", __real__ m, __imag__ m);
    _Complex double q = __divdc3(1.0, 2.0, 3.0, 4.0);
    printf("divdc3=%.17g,%.17g\n", __real__ q, __imag__ q);
    printf("powidf2.bits=%016llx\n", (unsigned long long)dbits(__powidf2(2.0, 10)));
    uint32_t c = 40; uint32_t old = __atomic_fetch_add_4(&c, 2);
    printf("fetch_add old=%u now=%u\n", old, c);
    uint32_t exp = 41; int ce = __atomic_compare_exchange_4(&c, &exp, 42);
    printf("ce ok=%d now=%u exp=%u\n", ce, c, exp);
    uint32_t lv = __atomic_load_4(&c);
    printf("load=%u\n", lv);
    unsigned char flag = 0;
    int t1 = atomic_flag_test_and_set(&flag);
    atomic_flag_clear(&flag);
    int t2 = atomic_flag_test_and_set(&flag);
    printf("flag t1=%d t2=%d lockfree16=%d lockfree8=%d\n", t1, t2, (int)__atomic_is_lock_free(16, &c), (int)__atomic_is_lock_free(8, &c));
    printf("absv=%d divdi=%lld fixdfdi=%lld floatdidf.bits=%016llx pop=%d\n", __absvsi2(-7), __divdi3(-100, 7), __fixdfdi(-9.7), (unsigned long long)dbits(__floatdidf(-123456789)), __popcountdi2(0xff00ff00ffULL));
    printf("C2RT-PROBE-DONE fails=%d\n", fails);
    return 0;
}
