// SPDX-License-Identifier: MPL-2.0
// C51 corpus: dylib with rebases, binds, weak imports and a marker string.
extern int c51_dep(void);
__attribute__((weak_import)) extern int c51_nope(void);
__attribute__((weak_import)) extern int c51_depweak(void);
int c51_g = 5;
int* c51_gp = &c51_g;
int (*c51_fp)(void) = c51_dep;
const char c51_marker[] = "C51-MOD-OK";
int c51_call(void) { return c51_fp() + *c51_gp; }
int c51_weak_result(void) {
    return (c51_nope ? c51_nope() : -1) + (c51_depweak ? c51_depweak() : -2) + (int)c51_marker[0];
}
