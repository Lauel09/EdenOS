/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
/*
 * Pure decoding of x86 processor data: CPUID topology, AMD P-state
 * frequency, memory range clipping and TSC offset estimation. Nothing here
 * touches hardware, so tools/tests/x86-decode-host-test.sh runs it on the
 * build host.
 *
 * Intel SDM vol. 2A (CPUID leaves 01h, 04h, 0Bh, 1Fh) and vol. 3A
 * (programming considerations for multi-threading hardware); AMD APM vol. 3
 * (CPUID Fn8000_0008, Fn8000_001D, Fn8000_001E) and the P-state MSR
 * definitions in the AMD BKDGs and PPRs for families 15h to 1Ah.
 */
#ifndef _I386_X86_DECODE_H_
#define _I386_X86_DECODE_H_

#include <stdint.h>

#define X86_DECODE_VEN_UNKNOWN  0
#define X86_DECODE_VEN_INTEL    1
#define X86_DECODE_VEN_AMD      2

/* No processor enumerates anywhere near this many CPUID subleaves. */
#define X86_CPUID_MAX_SUBLEAF   16

typedef void (*x86_cpuid_read_t)(void *ctx, uint32_t leaf, uint32_t subleaf,
    uint32_t regs[4]);

struct x86_topology {
	/* APIC ID >> shift names the core, die (last level cache) or package. */
	uint32_t        smt_shift;
	uint32_t        die_shift;
	uint32_t        pkg_shift;
	/* Never zero. */
	uint32_t        logical_per_package;
	uint32_t        threads_per_core;
};

/* Bits needed to number count items: ceil(log2(count)). */
static inline uint32_t
x86_id_width(uint32_t count)
{
	uint32_t        width = 0;

	while (width < 31 && (1U << width) < count) {
		width++;
	}
	return width;
}

/*
 * Extended topology enumeration, leaf 1Fh or 0Bh. Returns 0 if the leaf
 * does not describe anything.
 */
static inline int
x86_topology_extended(x86_cpuid_read_t read, void *ctx, uint32_t leaf,
    struct x86_topology *topo)
{
	uint32_t        r[4];
	uint32_t        sub;
	uint32_t        type;
	uint32_t        shift;

	read(ctx, leaf, 0, r);
	if ((r[1] & 0xffff) == 0) {
		return 0;
	}
	for (sub = 0; sub < X86_CPUID_MAX_SUBLEAF; sub++) {
		read(ctx, leaf, sub, r);
		type = (r[2] >> 8) & 0xff;
		shift = r[0] & 0x1f;
		if (type == 0) {
			break;
		}
		/* A level cannot be narrower than the one below it. */
		if (shift < topo->pkg_shift) {
			continue;
		}
		/* The package is the domain above the last level listed. */
		topo->pkg_shift = shift;
		if ((r[1] & 0xffff) != 0) {
			topo->logical_per_package = r[1] & 0xffff;
		}
		if (type == 1) {
			topo->smt_shift = shift;
			if ((r[1] & 0xffff) != 0) {
				topo->threads_per_core = r[1] & 0xffff;
			}
		}
	}
	return 1;
}

static inline void
x86_topology_decode(x86_cpuid_read_t read, void *ctx, int vendor,
    uint32_t family, struct x86_topology *topo)
{
	uint32_t        r[4];
	uint32_t        max_basic, max_ext;
	uint32_t        leaf1_logical, cores, tpc, sharing, level, highest;
	uint32_t        cache_leaf = 0;
	uint32_t        sub;
	int             topoext = 0;

	topo->smt_shift = 0;
	topo->die_shift = 0;
	topo->pkg_shift = 0;
	topo->logical_per_package = 1;
	topo->threads_per_core = 1;

	read(ctx, 0, 0, r);
	max_basic = r[0];
	read(ctx, 0x80000000, 0, r);
	max_ext = r[0] >= 0x80000000 ? r[0] : 0;
	if (max_ext >= 0x80000001) {
		read(ctx, 0x80000001, 0, r);
		topoext = (r[2] >> 22) & 1;
	}
	read(ctx, 1, 0, r);
	leaf1_logical = (r[3] & (1U << 28)) ? (r[1] >> 16) & 0xff : 1;
	if (leaf1_logical == 0) {
		leaf1_logical = 1;
	}

	if (vendor == X86_DECODE_VEN_AMD && max_ext >= 0x80000008) {
		read(ctx, 0x80000008, 0, r);
		topo->logical_per_package = (r[2] & 0xff) + 1;
		if (leaf1_logical == 1) {
			topo->logical_per_package = 1;
		}
		topo->pkg_shift = (r[2] >> 12) & 0xf;
		if (topo->pkg_shift == 0) {
			topo->pkg_shift = x86_id_width((r[2] & 0xff) + 1);
		}
		/*
		 * Before family 17h Fn8000_001E counts the cores of a compute
		 * unit, which are not SMT threads.
		 */
		if (family >= 0x17 && topoext && max_ext >= 0x8000001E) {
			read(ctx, 0x8000001E, 0, r);
			tpc = ((r[1] >> 8) & 0xff) + 1;
			topo->threads_per_core = tpc;
			topo->smt_shift = x86_id_width(tpc);
		}
	} else if (!(max_basic >= 0x1f &&
	    x86_topology_extended(read, ctx, 0x1f, topo)) &&
	    !(max_basic >= 0xb &&
	    x86_topology_extended(read, ctx, 0xb, topo))) {
		cores = 1;
		if (max_basic >= 4) {
			read(ctx, 4, 0, r);
			if ((r[0] & 0x1f) != 0) {
				cores = (r[0] >> 26) + 1;
			}
		}
		if (cores > leaf1_logical) {
			cores = leaf1_logical;
		}
		tpc = leaf1_logical / cores;
		topo->logical_per_package = leaf1_logical;
		topo->threads_per_core = tpc;
		topo->smt_shift = x86_id_width(tpc);
		topo->pkg_shift = topo->smt_shift + x86_id_width(cores);
	}

	if (topo->threads_per_core > topo->logical_per_package) {
		topo->threads_per_core = topo->logical_per_package;
	}
	if (topo->smt_shift > topo->pkg_shift) {
		topo->smt_shift = topo->pkg_shift;
	}

	/* The die is the set of processors sharing the last level cache. */
	topo->die_shift = topo->pkg_shift;
	if (vendor == X86_DECODE_VEN_AMD) {
		if (topoext && max_ext >= 0x8000001D) {
			cache_leaf = 0x8000001D;
		}
	} else if (max_basic >= 4) {
		cache_leaf = 4;
	}
	highest = 0;
	for (sub = 0; cache_leaf != 0 && sub < X86_CPUID_MAX_SUBLEAF; sub++) {
		read(ctx, cache_leaf, sub, r);
		if ((r[0] & 0x1f) == 0) {
			break;
		}
		level = (r[0] >> 5) & 0x7;
		if (level > highest) {
			highest = level;
			sharing = ((r[0] >> 14) & 0xfff) + 1;
			topo->die_shift = x86_id_width(sharing);
		}
	}
	if (topo->die_shift < topo->smt_shift) {
		topo->die_shift = topo->smt_shift;
	}
	if (topo->die_shift > topo->pkg_shift) {
		topo->die_shift = topo->pkg_shift;
	}
}

/*
 * Core clock of a P-state definition, MSRC001_0064 and up, in Hz. Zero if
 * the P-state is not enabled, reads as reserved, or the family is unknown.
 */
static inline uint64_t
x86_amd_pstate_hz(uint32_t family, uint64_t msr)
{
	uint64_t        fid, did;

	if ((msr >> 63) == 0) {
		return 0;
	}
	switch (family) {
	case 0x15:
	case 0x16:
		/* CoreCOF = 100 * (CpuFid + 10h) / 2^CpuDid MHz */
		fid = msr & 0x3f;
		did = (msr >> 6) & 0x7;
		if (did > 4) {
			return 0;
		}
		return ((fid + 0x10) * 100000000ULL) >> did;
	case 0x17:
	case 0x18:
	case 0x19:
		/* CoreCOF = (CpuFid / CpuDfsId) * 200 MHz */
		fid = msr & 0xff;
		did = (msr >> 8) & 0x3f;
		if (fid == 0 || did == 0) {
			return 0;
		}
		return fid * 200000000ULL / did;
	case 0x1a:
		/* CoreCOF = CpuFid * 5 MHz; values below 10h are reserved. */
		fid = msr & 0xfff;
		if (fid < 0x10) {
			return 0;
		}
		return fid * 5000000ULL;
	default:
		return 0;
	}
}

struct x86_page_range {
	uint32_t        base;   /* first page */
	uint32_t        top;    /* last page */
};

/*
 * Remove the pages [hole_start, hole_end) from [base, top]. Writes the zero,
 * one or two pieces that remain to out, lowest first.
 */
static inline int
x86_clip_page_range(uint32_t base, uint32_t top, uint64_t hole_start,
    uint64_t hole_end, struct x86_page_range out[2])
{
	int             n = 0;

	if (hole_end <= hole_start || hole_start > top || hole_end <= base) {
		out[0].base = base;
		out[0].top = top;
		return 1;
	}
	if (hole_start > base) {
		out[n].base = base;
		out[n].top = (uint32_t)(hole_start - 1);
		n++;
	}
	if (hole_end <= top) {
		out[n].base = (uint32_t)hole_end;
		out[n].top = top;
		n++;
	}
	return n;
}

/*
 * One round trip of a TSC comparison: the local counter read t0 before
 * asking and t2 after the answer, the remote counter read t1 in between.
 * The true offset (remote minus local) is within error of offset.
 */
struct x86_tsc_sample {
	int64_t         offset;
	uint64_t        error;
};

static inline struct x86_tsc_sample
x86_tsc_round_trip(uint64_t t0, uint64_t t1, uint64_t t2)
{
	struct x86_tsc_sample   s;
	uint64_t                half = (t2 - t0) / 2;

	s.offset = (int64_t)(t1 - (t0 + half));
	s.error = half + 1;
	return s;
}

/* Whether the counters differ by more than margin plus measurement error. */
static inline int
x86_tsc_disagrees(struct x86_tsc_sample s, uint64_t margin)
{
	uint64_t        magnitude = s.offset < 0 ?
	    0 - (uint64_t)s.offset : (uint64_t)s.offset;

	return magnitude > margin + s.error;
}

#endif /* _I386_X86_DECODE_H_ */
