/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
/*
 * Host test of osfmk/i386/x86_decode.h and intel_stolen_decode.h. The CPUID
 * tables hold the fields the decoder reads, as the vendor manuals define
 * them for these processors.
 */

#include <stdio.h>
#include <string.h>

#include "intel_stolen_decode.h"
#include "x86_decode.h"

static int failures;

#define CHECK(expression) do {                                          \
	if (!(expression)) {                                            \
	        printf("FAIL line %d: %s\n", __LINE__, #expression);    \
	        failures++;                                             \
	}                                                               \
} while (0)

struct leaf {
	uint32_t        leaf, subleaf, eax, ebx, ecx, edx;
};

struct table {
	const struct leaf       *leaves;
	size_t                  count;
};

static void
read_table(void *ctx, uint32_t leaf, uint32_t subleaf, uint32_t regs[4])
{
	const struct table *t = ctx;
	size_t i;

	memset(regs, 0, 4 * sizeof(regs[0]));
	for (i = 0; i < t->count; i++) {
		if (t->leaves[i].leaf == leaf && t->leaves[i].subleaf == subleaf) {
			regs[0] = t->leaves[i].eax;
			regs[1] = t->leaves[i].ebx;
			regs[2] = t->leaves[i].ecx;
			regs[3] = t->leaves[i].edx;
		}
	}
}

#define HTT             (1U << 28)
#define CACHE(type, level, sharing) \
	((type) | ((level) << 5) | (((sharing) - 1U) << 14))

/* Core i5-1035G1, 4 cores and 8 threads. */
static const struct leaf ice_lake[] = {
	{ 0, 0, 0x1b, 0, 0, 0 },
	{ 1, 0, 0x706e5, 16U << 16, 0, HTT },
	{ 4, 0, CACHE(1, 1, 2), 0, 0, 0 },
	{ 4, 1, CACHE(2, 1, 2), 0, 0, 0 },
	{ 4, 2, CACHE(3, 2, 2), 0, 0, 0 },
	{ 4, 3, CACHE(3, 3, 16), 0, 0, 0 },
	{ 0xb, 0, 1, 2, 0x100, 0 },
	{ 0xb, 1, 4, 8, 0x201, 0 },
	{ 0xb, 2, 0, 0, 2, 0 },
	{ 0x80000000, 0, 0x80000008, 0, 0, 0 },
};

/* Core i7-12700K, 8 two-thread and 4 one-thread cores. */
static const struct leaf alder_lake[] = {
	{ 0, 0, 0x20, 0, 0, 0 },
	{ 1, 0, 0x90672, 128U << 16, 0, HTT },
	{ 4, 0, CACHE(1, 1, 2), 0, 0, 0 },
	{ 4, 1, CACHE(3, 3, 128), 0, 0, 0 },
	{ 0x1f, 0, 1, 2, 0x100, 0 },
	{ 0x1f, 1, 7, 20, 0x201, 0 },
	{ 0x80000000, 0, 0x80000008, 0, 0, 0 },
};

/* Ryzen 7 3700X, two 4-core complexes per package. */
static const struct leaf zen2[] = {
	{ 0, 0, 0x10, 0, 0, 0 },
	{ 1, 0, 0x870f10, 16U << 16, 0, HTT },
	{ 0x80000000, 0, 0x80000020, 0, 0, 0 },
	{ 0x80000001, 0, 0, 0, 1U << 22, 0 },
	{ 0x80000008, 0, 0, 0, 0x700f, 0 },
	{ 0x8000001d, 0, CACHE(1, 1, 2), 0, 0, 0 },
	{ 0x8000001d, 1, CACHE(2, 1, 2), 0, 0, 0 },
	{ 0x8000001d, 2, CACHE(3, 2, 2), 0, 0, 0 },
	{ 0x8000001d, 3, CACHE(3, 3, 8), 0, 0, 0 },
	{ 0x8000001e, 0, 0, 1U << 8, 0, 0 },
};

/* QEMU's default qemu64 model (AMD vendor) with -smp 4. */
static const struct leaf qemu64[] = {
	{ 0, 0, 0xd, 0, 0, 0 },
	{ 1, 0, 0x60fb1, 4U << 16, 1U << 31, HTT },
	{ 4, 0, CACHE(1, 1, 1), 0, 0, 0 },
	{ 0x80000000, 0, 0x8000000a, 0, 0, 0 },
	{ 0x80000008, 0, 0, 0, 0x2003, 0 },
};

/* A hypervisor that reports almost nothing. */
static const struct leaf bare[] = {
	{ 0, 0, 1, 0, 0, 0 },
};

#define TABLE(a) { a, sizeof(a) / sizeof(a[0]) }

static void
check_topology(struct table table, int vendor, uint32_t family,
    uint32_t smt, uint32_t die, uint32_t pkg, uint32_t logical, uint32_t tpc,
    const char *name)
{
	struct x86_topology t;

	x86_topology_decode(read_table, &table, vendor, family, &t);
	if (t.smt_shift != smt || t.die_shift != die || t.pkg_shift != pkg ||
	    t.logical_per_package != logical || t.threads_per_core != tpc) {
		printf("FAIL %s: smt %u die %u pkg %u logical %u tpc %u\n",
		    name, t.smt_shift, t.die_shift, t.pkg_shift,
		    t.logical_per_package, t.threads_per_core);
		failures++;
	}
}

static void
test_topology(void)
{
	check_topology((struct table)TABLE(ice_lake),
	    X86_DECODE_VEN_INTEL, 6, 1, 4, 4, 8, 2, "Ice Lake");
	check_topology((struct table)TABLE(alder_lake),
	    X86_DECODE_VEN_INTEL, 6, 1, 7, 7, 20, 2, "Alder Lake");
	check_topology((struct table)TABLE(zen2),
	    X86_DECODE_VEN_AMD, 0x17, 1, 3, 7, 16, 2, "Zen 2");
	check_topology((struct table)TABLE(qemu64),
	    X86_DECODE_VEN_AMD, 0xf, 0, 2, 2, 4, 1, "qemu64");
	check_topology((struct table)TABLE(bare),
	    X86_DECODE_VEN_UNKNOWN, 6, 0, 0, 0, 1, 1, "bare");
	CHECK(x86_id_width(0) == 0 && x86_id_width(1) == 0);
	CHECK(x86_id_width(2) == 1 && x86_id_width(6) == 3);
}

#define PSTATE_EN       (1ULL << 63)

static void
test_pstate(void)
{
	CHECK(x86_amd_pstate_hz(0x17, PSTATE_EN | (8 << 8) | 0x90) == 3600000000ULL);
	CHECK(x86_amd_pstate_hz(0x19, PSTATE_EN | (8 << 8) | 0x94) == 3700000000ULL);
	CHECK(x86_amd_pstate_hz(0x15, PSTATE_EN | 0x18) == 4000000000ULL);
	CHECK(x86_amd_pstate_hz(0x16, PSTATE_EN | (1 << 6) | 0x18) == 2000000000ULL);
	CHECK(x86_amd_pstate_hz(0x1a, PSTATE_EN | 0x2f8) == 3800000000ULL);
	CHECK(x86_amd_pstate_hz(0x17, (8 << 8) | 0x90) == 0);   /* disabled */
	CHECK(x86_amd_pstate_hz(0x17, PSTATE_EN | 0x90) == 0);  /* divisor 0 */
	CHECK(x86_amd_pstate_hz(0x15, PSTATE_EN | (7 << 6)) == 0);
	CHECK(x86_amd_pstate_hz(0x1a, PSTATE_EN | 0xf) == 0);
	CHECK(x86_amd_pstate_hz(0x10, PSTATE_EN | 0x90) == 0);
}

static void
test_stolen(void)
{
	/* Gen9 and Gen11 encodings, GMS in bits 15:8. */
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN9, 0x02 << 8) == INTEL_MIB(64));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN11, 0x01 << 8) == INTEL_MIB(32));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN9, 0xf0 << 8) == INTEL_MIB(4));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN11, 0xfe << 8) == INTEL_MIB(60));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN8, 0x04 << 8) == INTEL_MIB(128));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN6, 0x01 << 3) == INTEL_MIB(32));
	CHECK(intel_stolen_size(INTEL_STOLEN_CHV, 0x11 << 3) == INTEL_MIB(8));
	CHECK(intel_stolen_size(INTEL_STOLEN_CHV, 0x17 << 3) == INTEL_MIB(36));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN3,
	    I915_GMCH_GMS_STOLEN_64M) == INTEL_MIB(64));
	CHECK(intel_stolen_size(INTEL_STOLEN_GEN3, 0) == 0);
	CHECK(intel_stolen_base(0x8c800001, 0) == 0x8c800000ULL);
	CHECK(intel_stolen_base(0x00100001, 1) == 0x100100000ULL);
}

static void
test_clip(void)
{
	struct x86_page_range out[2];

	/* No hole, or a hole elsewhere. */
	CHECK(x86_clip_page_range(100, 199, 0, 0, out) == 1);
	CHECK(out[0].base == 100 && out[0].top == 199);
	CHECK(x86_clip_page_range(100, 199, 200, 300, out) == 1);
	CHECK(x86_clip_page_range(100, 199, 50, 100, out) == 1);
	CHECK(out[0].base == 100 && out[0].top == 199);
	/* In the middle. */
	CHECK(x86_clip_page_range(100, 199, 120, 130, out) == 2);
	CHECK(out[0].base == 100 && out[0].top == 119);
	CHECK(out[1].base == 130 && out[1].top == 199);
	/* At either end, and covering everything. */
	CHECK(x86_clip_page_range(100, 199, 50, 130, out) == 1);
	CHECK(out[0].base == 130 && out[0].top == 199);
	CHECK(x86_clip_page_range(100, 199, 199, 300, out) == 1);
	CHECK(out[0].base == 100 && out[0].top == 198);
	CHECK(x86_clip_page_range(100, 199, 100, 200, out) == 0);
	CHECK(x86_clip_page_range(100, 199, 0, 1000, out) == 0);
}

static void
test_tsc(void)
{
	struct x86_tsc_sample s;

	s = x86_tsc_round_trip(1000, 1100, 1200);
	CHECK(s.offset == 0 && s.error == 101);
	CHECK(!x86_tsc_disagrees(s, 1));
	s = x86_tsc_round_trip(1000000, 500, 1000200);
	CHECK(s.offset == -999600);
	CHECK(x86_tsc_disagrees(s, 1000));
	CHECK(!x86_tsc_disagrees(s, 999600));
}

int
main(void)
{
	test_topology();
	test_pstate();
	test_stolen();
	test_clip();
	test_tsc();
	if (failures != 0) {
		printf("%d failures\n", failures);
		return 1;
	}
	printf("X86-DECODE-HOST-TEST-PASS\n");
	return 0;
}
