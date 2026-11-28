/*
 * E7 clean-room cc_abort glue.  Written from the corecrypto header contract
 * (CC_KERNEL selects the kernel panic path, otherwise stderr + abort);
 * no Apple corecrypto source was read.  Install name is unchanged because
 * other components include <corecrypto/cc_abort.h>.
 */
#include <corecrypto/cc_config.h>

#if CC_KERNEL
#include <kern/debug.h>
#define cc_abort panic
#else
#include <stdio.h>
#include <stdlib.h>
#define cc_abort(msg, ...) do { fprintf(stderr, msg, __VA_ARGS__); abort(); } while (0)
#endif
