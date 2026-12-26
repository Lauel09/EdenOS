/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * fault_lib_helper.c -- Helper dylib sources for missing-symbol and missing-library tests.
 */

#if defined(LIB_WITH_SYMBOL)
int apptrace_missing_test_symbol(void) {
    return 7;
}
#elif defined(LIB_EMPTY)
int apptrace_other_present_symbol(void) {
    return 0;
}
#elif defined(LIB_REMOVED)
int apptrace_missing_lib_fn(void) {
    return 9;
}
#endif
