#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
# Run the kernel PRNG (Fortuna, from the corecrypto extension) on the build
# host: known answers, unseeded and refresh behaviour, and many threads
# generating while another reseeds. The kernel headers it includes are replaced
# by the stubs written below. Set KPRNG_SANITIZE=thread or address where those
# sanitizers run.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
KEXT=$ROOT/Kernel/Extensions/corecrypto
WORK=$(mktemp -d "${TMPDIR:-/tmp}/eden-kprng.XXXXXX")
trap 'rm -rf "$WORK"' EXIT

S=$WORK/stub
mkdir -p "$S/kern" "$S/machine" "$S/mach"
cat > "$S/kern/debug.h" <<'STUB'
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#define panic(...) do { fprintf(stderr, "panic: "); fprintf(stderr, __VA_ARGS__); \
	fputc('\n', stderr); _exit(42); } while (0)
STUB
cat > "$S/kern/locks.h" <<'STUB'
#pragma once
#include <pthread.h>
#include <stdlib.h>
typedef pthread_mutex_t lck_spin_t;
typedef int lck_grp_t;
#define LCK_GRP_ATTR_NULL 0
#define LCK_ATTR_NULL 0
static inline lck_spin_t *lck_spin_alloc_init(lck_grp_t *g, int a)
{
	lck_spin_t *l = malloc(sizeof(*l));
	(void)g; (void)a;
	pthread_mutex_init(l, 0);
	return l;
}
#define lck_spin_lock(l) pthread_mutex_lock(l)
#define lck_spin_unlock(l) pthread_mutex_unlock(l)
STUB
cat > "$S/kern/lock_group.h" <<'STUB'
#pragma once
#include <kern/locks.h>
static inline lck_grp_t *lck_grp_alloc_init(const char *n, int a)
{
	static lck_grp_t g;
	(void)n; (void)a;
	return &g;
}
STUB
cat > "$S/kern/clock.h" <<'STUB'
#pragma once
#include <stdint.h>
/* One absolute time unit is one nanosecond here. */
static inline void nanoseconds_to_absolutetime(uint64_t ns, uint64_t *t) { *t = ns; }
STUB
cat > "$S/mach/mach_time.h" <<'STUB'
#pragma once
#include <stdint.h>
/* Renamed: the host's own function of this name must stay. */
#define mach_absolute_time kprng_test_time
uint64_t mach_absolute_time(void);
STUB
cat > "$S/machine/machine_routines.h" <<'STUB'
#pragma once
#include <stdbool.h>
typedef int boolean_t;
#define FALSE 0
#define TRUE 1
boolean_t ml_set_interrupts_enabled(boolean_t);
boolean_t ml_get_interrupts_enabled(void);
boolean_t ml_at_interrupt_context(void);
STUB
cat > "$S/kern/sched_prim.h" <<'STUB'
#pragma once
#include <machine/machine_routines.h>
static inline boolean_t preemption_enabled(void) { return TRUE; }
STUB

${CC:-cc} -std=gnu11 -O2 -g -Wall -Werror -Wno-unused-function -pthread \
    -fsanitize="${KPRNG_SANITIZE:-undefined}" -fno-sanitize-recover=all \
    -I"$S" -I"$KEXT/include" -I"$KEXT/algorithms" \
    "$SCRIPT_DIR/kprng-host-test.c" \
    "$KEXT/algorithms/cckprng.c" \
    "$KEXT/algorithms/fortuna/fortuna.c" \
    "$KEXT/algorithms/fortuna/hash.c" \
    "$KEXT/algorithms/e7_aes.c" \
    "$KEXT/algorithms/e7_digests.c" \
    "$KEXT/algorithms/e7_utils.c" \
    -o "$WORK/test"
"$WORK/test"
