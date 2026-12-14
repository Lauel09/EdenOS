// SPDX-License-Identifier: MPL-2.0
// C51 corpus: plain dylib (rebases + binds + marker string), malformed variants are made from it.
extern int c51_dep(void);
int c51_g = 5;
int* c51_gp = &c51_g;
int (*c51_fp)(void) = c51_dep;
const char c51_marker[] = "C51-MOD-OK";
int c51_call(void) { return c51_fp() + *c51_gp; }
