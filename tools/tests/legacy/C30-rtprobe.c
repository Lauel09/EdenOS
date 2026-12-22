/* SPDX-License-Identifier: MPL-2.0 */
/* C30 differential probe: imports every symbol the arm64 host
   libcompiler_rt.dylib exports (73) and pins functional values.
   Build with the host SDK, run on macOS and in the guest; outputs must match. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stddef.h>

/* One address reference per host export: forces a dyld import at launch. */
extern void f_atomic_compare_exchange(void) __asm("___atomic_compare_exchange"); static void *volatile r_atomic_compare_exchange = (void *)&f_atomic_compare_exchange;
extern void f_atomic_compare_exchange_1(void) __asm("___atomic_compare_exchange_1"); static void *volatile r_atomic_compare_exchange_1 = (void *)&f_atomic_compare_exchange_1;
extern void f_atomic_compare_exchange_2(void) __asm("___atomic_compare_exchange_2"); static void *volatile r_atomic_compare_exchange_2 = (void *)&f_atomic_compare_exchange_2;
extern void f_atomic_compare_exchange_4(void) __asm("___atomic_compare_exchange_4"); static void *volatile r_atomic_compare_exchange_4 = (void *)&f_atomic_compare_exchange_4;
extern void f_atomic_compare_exchange_8(void) __asm("___atomic_compare_exchange_8"); static void *volatile r_atomic_compare_exchange_8 = (void *)&f_atomic_compare_exchange_8;
extern void f_atomic_exchange(void) __asm("___atomic_exchange"); static void *volatile r_atomic_exchange = (void *)&f_atomic_exchange;
extern void f_atomic_exchange_1(void) __asm("___atomic_exchange_1"); static void *volatile r_atomic_exchange_1 = (void *)&f_atomic_exchange_1;
extern void f_atomic_exchange_2(void) __asm("___atomic_exchange_2"); static void *volatile r_atomic_exchange_2 = (void *)&f_atomic_exchange_2;
extern void f_atomic_exchange_4(void) __asm("___atomic_exchange_4"); static void *volatile r_atomic_exchange_4 = (void *)&f_atomic_exchange_4;
extern void f_atomic_exchange_8(void) __asm("___atomic_exchange_8"); static void *volatile r_atomic_exchange_8 = (void *)&f_atomic_exchange_8;
extern void f_atomic_fetch_add_1(void) __asm("___atomic_fetch_add_1"); static void *volatile r_atomic_fetch_add_1 = (void *)&f_atomic_fetch_add_1;
extern void f_atomic_fetch_add_2(void) __asm("___atomic_fetch_add_2"); static void *volatile r_atomic_fetch_add_2 = (void *)&f_atomic_fetch_add_2;
extern void f_atomic_fetch_add_4(void) __asm("___atomic_fetch_add_4"); static void *volatile r_atomic_fetch_add_4 = (void *)&f_atomic_fetch_add_4;
extern void f_atomic_fetch_add_8(void) __asm("___atomic_fetch_add_8"); static void *volatile r_atomic_fetch_add_8 = (void *)&f_atomic_fetch_add_8;
extern void f_atomic_fetch_and_1(void) __asm("___atomic_fetch_and_1"); static void *volatile r_atomic_fetch_and_1 = (void *)&f_atomic_fetch_and_1;
extern void f_atomic_fetch_and_2(void) __asm("___atomic_fetch_and_2"); static void *volatile r_atomic_fetch_and_2 = (void *)&f_atomic_fetch_and_2;
extern void f_atomic_fetch_and_4(void) __asm("___atomic_fetch_and_4"); static void *volatile r_atomic_fetch_and_4 = (void *)&f_atomic_fetch_and_4;
extern void f_atomic_fetch_and_8(void) __asm("___atomic_fetch_and_8"); static void *volatile r_atomic_fetch_and_8 = (void *)&f_atomic_fetch_and_8;
extern void f_atomic_fetch_or_1(void) __asm("___atomic_fetch_or_1"); static void *volatile r_atomic_fetch_or_1 = (void *)&f_atomic_fetch_or_1;
extern void f_atomic_fetch_or_2(void) __asm("___atomic_fetch_or_2"); static void *volatile r_atomic_fetch_or_2 = (void *)&f_atomic_fetch_or_2;
extern void f_atomic_fetch_or_4(void) __asm("___atomic_fetch_or_4"); static void *volatile r_atomic_fetch_or_4 = (void *)&f_atomic_fetch_or_4;
extern void f_atomic_fetch_or_8(void) __asm("___atomic_fetch_or_8"); static void *volatile r_atomic_fetch_or_8 = (void *)&f_atomic_fetch_or_8;
extern void f_atomic_fetch_sub_1(void) __asm("___atomic_fetch_sub_1"); static void *volatile r_atomic_fetch_sub_1 = (void *)&f_atomic_fetch_sub_1;
extern void f_atomic_fetch_sub_2(void) __asm("___atomic_fetch_sub_2"); static void *volatile r_atomic_fetch_sub_2 = (void *)&f_atomic_fetch_sub_2;
extern void f_atomic_fetch_sub_4(void) __asm("___atomic_fetch_sub_4"); static void *volatile r_atomic_fetch_sub_4 = (void *)&f_atomic_fetch_sub_4;
extern void f_atomic_fetch_sub_8(void) __asm("___atomic_fetch_sub_8"); static void *volatile r_atomic_fetch_sub_8 = (void *)&f_atomic_fetch_sub_8;
extern void f_atomic_fetch_xor_1(void) __asm("___atomic_fetch_xor_1"); static void *volatile r_atomic_fetch_xor_1 = (void *)&f_atomic_fetch_xor_1;
extern void f_atomic_fetch_xor_2(void) __asm("___atomic_fetch_xor_2"); static void *volatile r_atomic_fetch_xor_2 = (void *)&f_atomic_fetch_xor_2;
extern void f_atomic_fetch_xor_4(void) __asm("___atomic_fetch_xor_4"); static void *volatile r_atomic_fetch_xor_4 = (void *)&f_atomic_fetch_xor_4;
extern void f_atomic_fetch_xor_8(void) __asm("___atomic_fetch_xor_8"); static void *volatile r_atomic_fetch_xor_8 = (void *)&f_atomic_fetch_xor_8;
extern void f_atomic_is_lock_free(void) __asm("___atomic_is_lock_free"); static void *volatile r_atomic_is_lock_free = (void *)&f_atomic_is_lock_free;
extern void f_atomic_load(void) __asm("___atomic_load"); static void *volatile r_atomic_load = (void *)&f_atomic_load;
extern void f_atomic_load_1(void) __asm("___atomic_load_1"); static void *volatile r_atomic_load_1 = (void *)&f_atomic_load_1;
extern void f_atomic_load_2(void) __asm("___atomic_load_2"); static void *volatile r_atomic_load_2 = (void *)&f_atomic_load_2;
extern void f_atomic_load_4(void) __asm("___atomic_load_4"); static void *volatile r_atomic_load_4 = (void *)&f_atomic_load_4;
extern void f_atomic_load_8(void) __asm("___atomic_load_8"); static void *volatile r_atomic_load_8 = (void *)&f_atomic_load_8;
extern void f_atomic_store(void) __asm("___atomic_store"); static void *volatile r_atomic_store = (void *)&f_atomic_store;
extern void f_atomic_store_1(void) __asm("___atomic_store_1"); static void *volatile r_atomic_store_1 = (void *)&f_atomic_store_1;
extern void f_atomic_store_2(void) __asm("___atomic_store_2"); static void *volatile r_atomic_store_2 = (void *)&f_atomic_store_2;
extern void f_atomic_store_4(void) __asm("___atomic_store_4"); static void *volatile r_atomic_store_4 = (void *)&f_atomic_store_4;
extern void f_atomic_store_8(void) __asm("___atomic_store_8"); static void *volatile r_atomic_store_8 = (void *)&f_atomic_store_8;
extern void f_clear_cache(void) __asm("___clear_cache"); static void *volatile r_clear_cache = (void *)&f_clear_cache;
extern void f_clzti2(void) __asm("___clzti2"); static void *volatile r_clzti2 = (void *)&f_clzti2;
extern void f_divti3(void) __asm("___divti3"); static void *volatile r_divti3 = (void *)&f_divti3;
extern void f_enable_execute_stack(void) __asm("___enable_execute_stack"); static void *volatile r_enable_execute_stack = (void *)&f_enable_execute_stack;
extern void f_extendhfsf2(void) __asm("___extendhfsf2"); static void *volatile r_extendhfsf2 = (void *)&f_extendhfsf2;
extern void f_fixdfti(void) __asm("___fixdfti"); static void *volatile r_fixdfti = (void *)&f_fixdfti;
extern void f_fixsfti(void) __asm("___fixsfti"); static void *volatile r_fixsfti = (void *)&f_fixsfti;
extern void f_fixunsdfti(void) __asm("___fixunsdfti"); static void *volatile r_fixunsdfti = (void *)&f_fixunsdfti;
extern void f_fixunssfti(void) __asm("___fixunssfti"); static void *volatile r_fixunssfti = (void *)&f_fixunssfti;
extern void f_floattidf(void) __asm("___floattidf"); static void *volatile r_floattidf = (void *)&f_floattidf;
extern void f_floattisf(void) __asm("___floattisf"); static void *volatile r_floattisf = (void *)&f_floattisf;
extern void f_floatuntidf(void) __asm("___floatuntidf"); static void *volatile r_floatuntidf = (void *)&f_floatuntidf;
extern void f_floatuntisf(void) __asm("___floatuntisf"); static void *volatile r_floatuntisf = (void *)&f_floatuntisf;
extern void f_gcc_personality_v0(void) __asm("___gcc_personality_v0"); static void *volatile r_gcc_personality_v0 = (void *)&f_gcc_personality_v0;
extern void f_gnu_f2h_ieee(void) __asm("___gnu_f2h_ieee"); static void *volatile r_gnu_f2h_ieee = (void *)&f_gnu_f2h_ieee;
extern void f_gnu_h2f_ieee(void) __asm("___gnu_h2f_ieee"); static void *volatile r_gnu_h2f_ieee = (void *)&f_gnu_h2f_ieee;
extern void f_modti3(void) __asm("___modti3"); static void *volatile r_modti3 = (void *)&f_modti3;
extern void f_muldc3(void) __asm("___muldc3"); static void *volatile r_muldc3 = (void *)&f_muldc3;
extern void f_mulsc3(void) __asm("___mulsc3"); static void *volatile r_mulsc3 = (void *)&f_mulsc3;
extern void f_powidf2(void) __asm("___powidf2"); static void *volatile r_powidf2 = (void *)&f_powidf2;
extern void f_powisf2(void) __asm("___powisf2"); static void *volatile r_powisf2 = (void *)&f_powisf2;
extern void f_truncdfhf2(void) __asm("___truncdfhf2"); static void *volatile r_truncdfhf2 = (void *)&f_truncdfhf2;
extern void f_truncsfhf2(void) __asm("___truncsfhf2"); static void *volatile r_truncsfhf2 = (void *)&f_truncsfhf2;
extern void f_udivmodti4(void) __asm("___udivmodti4"); static void *volatile r_udivmodti4 = (void *)&f_udivmodti4;
extern void f_udivti3(void) __asm("___udivti3"); static void *volatile r_udivti3 = (void *)&f_udivti3;
extern void f_umodti3(void) __asm("___umodti3"); static void *volatile r_umodti3 = (void *)&f_umodti3;
extern void f_atomic_flag_clear(void) __asm("_atomic_flag_clear"); static void *volatile r_atomic_flag_clear = (void *)&f_atomic_flag_clear;
extern void f_atomic_flag_clear_explicit(void) __asm("_atomic_flag_clear_explicit"); static void *volatile r_atomic_flag_clear_explicit = (void *)&f_atomic_flag_clear_explicit;
extern void f_atomic_flag_test_and_set(void) __asm("_atomic_flag_test_and_set"); static void *volatile r_atomic_flag_test_and_set = (void *)&f_atomic_flag_test_and_set;
extern void f_atomic_flag_test_and_set_explicit(void) __asm("_atomic_flag_test_and_set_explicit"); static void *volatile r_atomic_flag_test_and_set_explicit = (void *)&f_atomic_flag_test_and_set_explicit;
extern void f_atomic_signal_fence(void) __asm("_atomic_signal_fence"); static void *volatile r_atomic_signal_fence = (void *)&f_atomic_signal_fence;
extern void f_atomic_thread_fence(void) __asm("_atomic_thread_fence"); static void *volatile r_atomic_thread_fence = (void *)&f_atomic_thread_fence;
static const struct { const char *n; void *volatile *p; } refs[] = {
    {"___atomic_compare_exchange", &r_atomic_compare_exchange},
    {"___atomic_compare_exchange_1", &r_atomic_compare_exchange_1},
    {"___atomic_compare_exchange_2", &r_atomic_compare_exchange_2},
    {"___atomic_compare_exchange_4", &r_atomic_compare_exchange_4},
    {"___atomic_compare_exchange_8", &r_atomic_compare_exchange_8},
    {"___atomic_exchange", &r_atomic_exchange},
    {"___atomic_exchange_1", &r_atomic_exchange_1},
    {"___atomic_exchange_2", &r_atomic_exchange_2},
    {"___atomic_exchange_4", &r_atomic_exchange_4},
    {"___atomic_exchange_8", &r_atomic_exchange_8},
    {"___atomic_fetch_add_1", &r_atomic_fetch_add_1},
    {"___atomic_fetch_add_2", &r_atomic_fetch_add_2},
    {"___atomic_fetch_add_4", &r_atomic_fetch_add_4},
    {"___atomic_fetch_add_8", &r_atomic_fetch_add_8},
    {"___atomic_fetch_and_1", &r_atomic_fetch_and_1},
    {"___atomic_fetch_and_2", &r_atomic_fetch_and_2},
    {"___atomic_fetch_and_4", &r_atomic_fetch_and_4},
    {"___atomic_fetch_and_8", &r_atomic_fetch_and_8},
    {"___atomic_fetch_or_1", &r_atomic_fetch_or_1},
    {"___atomic_fetch_or_2", &r_atomic_fetch_or_2},
    {"___atomic_fetch_or_4", &r_atomic_fetch_or_4},
    {"___atomic_fetch_or_8", &r_atomic_fetch_or_8},
    {"___atomic_fetch_sub_1", &r_atomic_fetch_sub_1},
    {"___atomic_fetch_sub_2", &r_atomic_fetch_sub_2},
    {"___atomic_fetch_sub_4", &r_atomic_fetch_sub_4},
    {"___atomic_fetch_sub_8", &r_atomic_fetch_sub_8},
    {"___atomic_fetch_xor_1", &r_atomic_fetch_xor_1},
    {"___atomic_fetch_xor_2", &r_atomic_fetch_xor_2},
    {"___atomic_fetch_xor_4", &r_atomic_fetch_xor_4},
    {"___atomic_fetch_xor_8", &r_atomic_fetch_xor_8},
    {"___atomic_is_lock_free", &r_atomic_is_lock_free},
    {"___atomic_load", &r_atomic_load},
    {"___atomic_load_1", &r_atomic_load_1},
    {"___atomic_load_2", &r_atomic_load_2},
    {"___atomic_load_4", &r_atomic_load_4},
    {"___atomic_load_8", &r_atomic_load_8},
    {"___atomic_store", &r_atomic_store},
    {"___atomic_store_1", &r_atomic_store_1},
    {"___atomic_store_2", &r_atomic_store_2},
    {"___atomic_store_4", &r_atomic_store_4},
    {"___atomic_store_8", &r_atomic_store_8},
    {"___clear_cache", &r_clear_cache},
    {"___clzti2", &r_clzti2},
    {"___divti3", &r_divti3},
    {"___enable_execute_stack", &r_enable_execute_stack},
    {"___extendhfsf2", &r_extendhfsf2},
    {"___fixdfti", &r_fixdfti},
    {"___fixsfti", &r_fixsfti},
    {"___fixunsdfti", &r_fixunsdfti},
    {"___fixunssfti", &r_fixunssfti},
    {"___floattidf", &r_floattidf},
    {"___floattisf", &r_floattisf},
    {"___floatuntidf", &r_floatuntidf},
    {"___floatuntisf", &r_floatuntisf},
    {"___gcc_personality_v0", &r_gcc_personality_v0},
    {"___gnu_f2h_ieee", &r_gnu_f2h_ieee},
    {"___gnu_h2f_ieee", &r_gnu_h2f_ieee},
    {"___modti3", &r_modti3},
    {"___muldc3", &r_muldc3},
    {"___mulsc3", &r_mulsc3},
    {"___powidf2", &r_powidf2},
    {"___powisf2", &r_powisf2},
    {"___truncdfhf2", &r_truncdfhf2},
    {"___truncsfhf2", &r_truncsfhf2},
    {"___udivmodti4", &r_udivmodti4},
    {"___udivti3", &r_udivti3},
    {"___umodti3", &r_umodti3},
    {"_atomic_flag_clear", &r_atomic_flag_clear},
    {"_atomic_flag_clear_explicit", &r_atomic_flag_clear_explicit},
    {"_atomic_flag_test_and_set", &r_atomic_flag_test_and_set},
    {"_atomic_flag_test_and_set_explicit", &r_atomic_flag_test_and_set_explicit},
    {"_atomic_signal_fence", &r_atomic_signal_fence},
    {"_atomic_thread_fence", &r_atomic_thread_fence},
};
/* Functional entry points under local names so clang cannot special-case them. */
typedef unsigned __int128 u128;
typedef __int128 i128;
extern i128 g_divti3(i128, i128) __asm("___divti3");
extern i128 g_modti3(i128, i128) __asm("___modti3");
extern u128 g_udivti3(u128, u128) __asm("___udivti3");
extern u128 g_umodti3(u128, u128) __asm("___umodti3");
extern u128 g_udivmodti4(u128, u128, u128 *) __asm("___udivmodti4");
extern int g_clzti2(u128) __asm("___clzti2");
extern i128 g_fixdfti(double) __asm("___fixdfti");
extern i128 g_fixsfti(float) __asm("___fixsfti");
extern i128 g_fixunsdfti(double) __asm("___fixunsdfti");
extern i128 g_fixunssfti(float) __asm("___fixunssfti");
extern double g_floattidf(i128) __asm("___floattidf");
extern float g_floattisf(i128) __asm("___floattisf");
extern double g_floatuntidf(u128) __asm("___floatuntidf");
extern float g_floatuntisf(u128) __asm("___floatuntisf");
extern float g_extendhfsf2(uint16_t) __asm("___extendhfsf2");
extern uint16_t g_truncsfhf2(float) __asm("___truncsfhf2");
extern uint16_t g_truncdfhf2(double) __asm("___truncdfhf2");
extern uint16_t g_gnu_f2h_ieee(float) __asm("___gnu_f2h_ieee");
extern float g_gnu_h2f_ieee(uint16_t) __asm("___gnu_h2f_ieee");
extern _Complex double g_muldc3(double, double, double, double) __asm("___muldc3");
extern _Complex float g_mulsc3(float, float, float, float) __asm("___mulsc3");
extern double g_powidf2(double, int) __asm("___powidf2");
extern float g_powisf2(float, int) __asm("___powisf2");
extern uint32_t g_atomic_fetch_add_4(void *, uint32_t) __asm("___atomic_fetch_add_4");
extern uint64_t g_atomic_fetch_sub_8(void *, uint64_t) __asm("___atomic_fetch_sub_8");
extern bool g_atomic_compare_exchange_4(void *, uint32_t *, uint32_t) __asm("___atomic_compare_exchange_4");
extern uint32_t g_atomic_exchange_4(void *, uint32_t) __asm("___atomic_exchange_4");
extern uint32_t g_atomic_load_4(void *) __asm("___atomic_load_4");
extern void g_atomic_store_4(void *, uint32_t) __asm("___atomic_store_4");
extern bool g_atomic_is_lock_free(size_t, const void *) __asm("___atomic_is_lock_free");
extern void g_atomic_load(size_t, const void *, void *, int) __asm("___atomic_load");
extern void g_atomic_store(size_t, void *, const void *, int) __asm("___atomic_store");
extern void g_atomic_exchange(size_t, void *, void *, void *, int) __asm("___atomic_exchange");
extern bool g_atomic_compare_exchange(size_t, void *, void *, void *, bool, int, int) __asm("___atomic_compare_exchange");
extern bool g_atomic_flag_test_and_set(volatile atomic_flag *) __asm("_atomic_flag_test_and_set");
extern void g_atomic_flag_clear(volatile atomic_flag *) __asm("_atomic_flag_clear");
extern void g_atomic_thread_fence(int) __asm("_atomic_thread_fence");
extern void g_atomic_signal_fence(int) __asm("_atomic_signal_fence");
extern void g_clear_cache(void *, void *) __asm("___clear_cache");

static void fmtu(u128 v, char *out) {
    char b[64];
    int i = 63;
    b[i] = 0;
    if (!v) { out[0] = '0'; out[1] = 0; return; }
    while (v) { b[--i] = (char)('0' + (int)(v % 10)); v /= 10; }
    strcpy(out, b + i);
}
static void pu(const char *n, u128 v) { char s[64]; fmtu(v, s); printf("C30-FUNC %s=%s\n", n, s); }
static void pi(const char *n, i128 v) {
    char s[64];
    if (v < 0) { fmtu((u128)(-(v + 1)) + 1, s); printf("C30-FUNC %s=-%s\n", n, s); }
    else { fmtu((u128)v, s); printf("C30-FUNC %s=%s\n", n, s); }
}
static uint64_t dbits(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
static uint32_t fbits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }

int main(void) {
    int fails = 0;
    printf("C30-BEGIN\n");
    for (size_t i = 0; i < sizeof(refs) / sizeof(refs[0]); i++) {
        int ok = *refs[i].p != 0;
        printf("C30-REF %s ok=%d\n", refs[i].n, ok);
        fails += !ok;
    }

    i128 a = ((i128)1 << 100) + 12345, b = -37;
    i128 q = g_divti3(a, b), r = g_modti3(a, b);
    pi("divti3", q);
    pi("modti3", r);
    fails += (q * b + r != a);
    u128 ua = ((u128)1 << 120) + 999, ub = 11;
    u128 uq = g_udivti3(ua, ub), ur = g_umodti3(ua, ub);
    pu("udivti3", uq);
    pu("umodti3", ur);
    fails += (uq * ub + ur != ua);
    u128 rem = 0;
    u128 dq = g_udivmodti4(ua, ub, &rem);
    pu("udivmodti4.q", dq);
    pu("udivmodti4.r", rem);
    fails += (dq != uq || rem != ur);
    fails += (g_udivmodti4(ua, ub, 0) != uq);
    printf("C30-FUNC clzti2_100=%d\n", g_clzti2(((u128)1 << 100) | 1));
    fails += (g_clzti2(0) != 128 || g_clzti2(1) != 127);

    pi("fixdfti", g_fixdfti(3.99e30));
    pi("fixsfti", g_fixsfti(-12345.75f));
    pi("fixunsdfti", g_fixunsdfti(1.5e25));
    pi("fixunssfti", g_fixunssfti(1.5e20f));
    printf("C30-FUNC floattidf=%016llx\n", (unsigned long long)dbits(g_floattidf(((i128)1 << 70) + 12345)));
    printf("C30-FUNC floattisf=%08x\n", fbits(g_floattisf(-((i128)1 << 60))));
    printf("C30-FUNC floatuntidf=%016llx\n", (unsigned long long)dbits(g_floatuntidf(((u128)1 << 90) + 7)));
    printf("C30-FUNC floatuntisf=%08x\n", fbits(g_floatuntisf(((u128)1 << 80) + 3)));

    printf("C30-FUNC extendhfsf2=%08x\n", fbits(g_extendhfsf2(0x3c00)));
    printf("C30-FUNC truncsfhf2=%04x\n", g_truncsfhf2(1.5f));
    printf("C30-FUNC truncdfhf2=%04x\n", g_truncdfhf2(-2.25));
    printf("C30-FUNC gnu_f2h=%04x\n", g_gnu_f2h_ieee(65504.0f));
    printf("C30-FUNC gnu_h2f=%08x\n", fbits(g_gnu_h2f_ieee(0x0001)));
    fails += (fbits(g_extendhfsf2(0x3c00)) != 0x3f800000);

    _Complex double m = g_muldc3(1.0, 2.0, 3.0, 4.0);
    printf("C30-FUNC muldc3=%016llx,%016llx\n",
           (unsigned long long)dbits(__real__ m), (unsigned long long)dbits(__imag__ m));
    _Complex float ms = g_mulsc3(1.0f, 2.0f, 3.0f, 4.0f);
    printf("C30-FUNC mulsc3=%08x,%08x\n", fbits(__real__ ms), fbits(__imag__ ms));
    printf("C30-FUNC powidf2=%016llx\n", (unsigned long long)dbits(g_powidf2(2.0, 10)));
    printf("C30-FUNC powisf2=%08x\n", fbits(g_powisf2(1.5f, 3)));

    _Atomic uint32_t x = 40;
    uint32_t old = g_atomic_fetch_add_4(&x, 2);
    printf("C30-FUNC fetch_add_4 old=%u now=%u\n", old, atomic_load(&x));
    fails += (old != 40 || atomic_load(&x) != 42);
    _Atomic uint64_t y = 100;
    uint64_t olds = g_atomic_fetch_sub_8(&y, 1);
    printf("C30-FUNC fetch_sub_8 old=%llu now=%llu\n",
           (unsigned long long)olds, (unsigned long long)atomic_load(&y));
    fails += (olds != 100 || atomic_load(&y) != 99);
    uint32_t expected = 42, desired = 7;
    bool ok = g_atomic_compare_exchange_4(&x, &expected, desired);
    printf("C30-FUNC cas_4 ok=%d now=%u expected=%u\n", ok, atomic_load(&x), expected);
    fails += (!ok || atomic_load(&x) != 7);
    expected = 999;
    ok = g_atomic_compare_exchange_4(&x, &expected, 1);
    printf("C30-FUNC cas_4_fail ok=%d now=%u expected=%u\n", ok, atomic_load(&x), expected);
    fails += (ok || expected != 7);
    uint32_t ex = g_atomic_exchange_4(&x, 55);
    printf("C30-FUNC exchange_4 old=%u now=%u\n", ex, atomic_load(&x));
    g_atomic_store_4(&x, 77);
    printf("C30-FUNC store_4 now=%u load=%u\n", atomic_load(&x), g_atomic_load_4(&x));

    uint32_t src = 0x11223344, dst = 0;
    g_atomic_load(4, &src, &dst, 5);
    printf("C30-FUNC generic_load=%08x\n", dst);
    uint32_t nv = 0xaabbccdd;
    g_atomic_store(4, &src, &nv, 5);
    printf("C30-FUNC generic_store=%08x\n", src);
    uint32_t ev = 0x01020304, er = 0;
    g_atomic_exchange(4, &src, &ev, &er, 5);
    printf("C30-FUNC generic_exchange ret=%08x now=%08x\n", er, src);
    uint32_t ge = 0x01020304, gd = 0xdeadbeef;
    bool gok = g_atomic_compare_exchange(4, &src, &ge, &gd, false, 5, 5);
    printf("C30-FUNC generic_cas ok=%d now=%08x expected=%08x\n", gok, src, ge);
    fails += (!gok || src != 0xdeadbeef);

    atomic_flag fl = ATOMIC_FLAG_INIT;
    bool t1 = g_atomic_flag_test_and_set(&fl);
    bool t2 = g_atomic_flag_test_and_set(&fl);
    g_atomic_flag_clear(&fl);
    bool t3 = g_atomic_flag_test_and_set(&fl);
    printf("C30-FUNC flag=%d%d%d\n", t1, t2, t3);
    fails += (t1 || !t2 || t3);
    g_atomic_thread_fence(5);
    g_atomic_signal_fence(5);
    printf("C30-FUNC fences=ok\n");

    char code[32];
    memset(code, 0, sizeof code);
    g_clear_cache(code, code + sizeof code);
    printf("C30-FUNC clear_cache=ok\n");

    int lf1 = g_atomic_is_lock_free(1, &x);
    int lf4 = g_atomic_is_lock_free(4, &x);
    int lf16 = g_atomic_is_lock_free(16, &x);
    printf("C30-FUNC is_lock_free 1=%d 4=%d 16=%d\n", lf1, lf4, lf16);
    fails += (!lf1 || !lf4);

    printf("C30-PROBE-DONE fails=%d\n", fails);
    return fails != 0;
}
