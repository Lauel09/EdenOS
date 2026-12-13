// SPDX-License-Identifier: MPL-2.0
__attribute__((noinline)) int c20_target(void) { return 1234; }
int main(void) { return c20_target() == 1234 ? 0 : 1; }
