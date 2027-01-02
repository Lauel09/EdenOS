/*
 * Copyright (c) 2005-2007 Apple Inc. All rights reserved.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. The rights granted to you under the License
 * may not be used to create, or enable the creation or redistribution of,
 * unlawful or unlicensed copies of an Apple operating system, or to
 * circumvent, violate, or enable the circumvention or violation of, any
 * terms of an Apple operating system software license agreement.
 *
 * Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_END@
 */
/*
 * @OSF_COPYRIGHT@
 */

/*
 *	File:		i386/tsc.c
 *	Purpose:	Initializes the TSC and the various conversion
 *			factors needed by other parts of the system.
 */


#include <mach/mach_types.h>

#include <kern/cpu_data.h>
#include <kern/cpu_number.h>
#include <kern/clock.h>
#include <kern/host_notify.h>
#include <kern/macro_help.h>
#include <kern/misc_protos.h>
#include <kern/spl.h>
#include <kern/assert.h>
#include <mach/vm_prot.h>
#include <vm/pmap.h>
#include <vm/vm_kern.h>         /* for kernel_map */
#include <architecture/i386/pio.h>
#include <i386/machine_cpu.h>
#include <i386/cpuid.h>
#include <i386/mp.h>
#include <i386/machine_routines.h>
#include <i386/proc_reg.h>
#include <i386/tsc.h>
#include <i386/x86_decode.h>
#include <i386/misc_protos.h>
#include <pexpert/pexpert.h>
#include <machine/limits.h>
#include <machine/commpage.h>
#include <sys/kdebug.h>
#include <pexpert/device_tree.h>

uint64_t        busFCvtt2n = 0;
uint64_t        busFCvtn2t = 0;
uint64_t        tscFreq = 0;
uint64_t        tscFCvtt2n = 0;
uint64_t        tscFCvtn2t = 0;
uint64_t        tscGranularity = 0;
uint64_t        bus2tsc = 0;
uint64_t        busFreq = 0;
uint32_t        flex_ratio = 0;
uint32_t        flex_ratio_min = 0;
uint32_t        flex_ratio_max = 0;

uint64_t        tsc_at_boot = 0;

/* Set when busFreq is not the local APIC timer frequency. */
boolean_t       tsc_apic_frequency_unknown = FALSE;

/* Frequencies outside this range mean a register was misread. */
#define TSC_FREQ_MIN    (400ULL * Mega)
#define TSC_FREQ_MAX    (10ULL * Giga)

#define bit(n)          (1ULL << (n))
#define bitmask(h, l)    ((bit(h)|(bit(h)-1)) & ~(bit(l)-1))
#define bitfield(x, h, l) (((x) & bitmask(h,l)) >> l)

/* Decimal powers: */
#define kilo (1000ULL)
#define Mega (kilo * kilo)
#define Giga (kilo * Mega)
#define Tera (kilo * Giga)
#define Peta (kilo * Tera)

#define CPU_FAMILY_PENTIUM_M    (0x6)

/*
 * This routine extracts a frequency property in Hz from the device tree.
 * Also reads any initial TSC value at boot from the device tree.
 */
static uint64_t
EFI_get_frequency(const char *prop)
{
	uint64_t        frequency = 0;
	DTEntry         entry;
	void const      *value;
	unsigned int    size;

	if (SecureDTLookupEntry(0, "/efi/platform", &entry) != kSuccess) {
		kprintf("EFI_get_frequency: didn't find /efi/platform\n");
		return 0;
	}

	/*
	 * While we're here, see if EFI published an initial TSC value.
	 */
	if (SecureDTGetProperty(entry, "InitialTSC", &value, &size) == kSuccess) {
		if (size == sizeof(uint64_t)) {
			tsc_at_boot = *(uint64_t const *) value;
			kprintf("EFI_get_frequency: read InitialTSC: %llu\n",
			    tsc_at_boot);
		}
	}

	if (SecureDTGetProperty(entry, prop, &value, &size) != kSuccess) {
		kprintf("EFI_get_frequency: property %s not found\n", prop);
		return 0;
	}
	if (size == sizeof(uint64_t)) {
		frequency = *(uint64_t const *) value;
		kprintf("EFI_get_frequency: read %s value: %llu\n",
		    prop, frequency);
	}

	return frequency;
}

static void
tsc_set_bus_frequency(uint64_t frequency)
{
	busFreq = frequency;
	busFCvtt2n = ((1 * Giga) << 32) / busFreq;
	busFCvtn2t = 0xFFFFFFFFFFFFFFFFULL / busFCvtt2n;
	tscGranularity = MAX(tscFreq / busFreq, 1);
	bus2tsc = tmrCvt(busFCvtt2n, tscFCvtn2t);
}

/*
 * Set the conversion factors from a TSC frequency that is not derived from
 * a bus clock and ratio. The APIC timer frequency is then not known: it is
 * measured once the local APIC is mapped, see rtclock_init().
 */
static void
tsc_set_frequency(uint64_t frequency, const char *source)
{
	uint64_t bus;

	/* Also picks up InitialTSC. */
	bus = EFI_get_frequency("FSBFrequency");
	if (bus == 0) {
		bus = 100 * Mega;
	}

	tscFreq = frequency;
	tscFCvtt2n = ((1 * Giga) << 32) / tscFreq;
	tscFCvtn2t = 0xFFFFFFFFFFFFFFFFULL / tscFCvtt2n;
	tsc_set_bus_frequency(bus);
	tsc_apic_frequency_unknown = TRUE;

	kprintf(" TSC: Frequency = %6d.%06dMHz from %s\n",
	    (uint32_t)(tscFreq / Mega), (uint32_t)(tscFreq % Mega), source);
}

void
tsc_set_apic_frequency(uint64_t frequency)
{
	tsc_set_bus_frequency(frequency);
	tsc_apic_frequency_unknown = FALSE;
}

static void
tsc_init_measured(void)
{
	uint64_t frequency = tsc_pit_frequency();

	if (frequency < TSC_FREQ_MIN || frequency > TSC_FREQ_MAX) {
		panic("tsc_init: cannot measure the TSC against the 8254 PIT (%llu Hz)",
		    frequency);
	}
	tsc_set_frequency(frequency, "the 8254 PIT");
}

/*
 * The TSC of families 15h and later runs at the frequency of software
 * P-state P0 (AMD BKDGs and PPRs, MSRC001_0064 and MSRC001_0015
 * [TscFreqSel]). Before family 17h the boost states are listed first: their
 * number is D18F4x15C[NumBoostStates], reachable only if firmware enabled
 * extended configuration space (MSRC001_001F[EnableCf8ExtCfg]). Returns
 * zero if the frequency cannot be read.
 */
static uint64_t
tsc_amd_p0_frequency(void)
{
	uint32_t        family = cpuid_family();
	uint32_t        boost_states = 0;
	uint64_t        value, frequency;

	if (family < 0x15 || family > 0x1a || cpuid_vmm_present()) {
		return 0;
	}
	if (family < 0x17) {
		if (rdmsr64_carefully(MSR_AMD_NB_CFG, &value) != 0 ||
		    (value & MSR_AMD_NB_CFG_CF8_EXT) == 0) {
			return 0;
		}
		/* Bus 0, device 18h, function 4, register 15Ch. */
		outl(cfgAdr, AMD_CFG_BOOST_CONTROL);
		value = inl(cfgDat);
		if (value == 0xffffffff) {
			return 0;
		}
		boost_states = (value >> 2) & 0x7;
	}
	if (rdmsr64_carefully(MSR_AMD_PSTATE_DEF0 + boost_states, &value) != 0) {
		return 0;
	}
	frequency = x86_amd_pstate_hz(family, value);
	if (frequency < TSC_FREQ_MIN || frequency > TSC_FREQ_MAX) {
		return 0;
	}
	return frequency;
}

/*
 * Core crystal clock of the processors that enumerate CPUID leaf 15H, in
 * Hz, or zero if it is not known.
 */
static uint64_t
tsc_crystal_frequency(const i386_cpu_info_t *infop)
{
	uint64_t        frequency;
	uint32_t        reg[4];

	frequency = EFI_get_frequency("ARTFrequency");
	if (frequency != 0) {
		return frequency;
	}
	if (infop->cpuid_max_basic >= 0x15) {
		do_cpuid(0x15, reg);
		if (reg[ecx] != 0) {
			return reg[ecx];
		}
	}
	/* Intel SDM vol. 3B, "Determining the processor base frequency". */
	switch (infop->cpuid_model) {
	case CPUID_MODEL_SKYLAKE_W:
		/*
		 * Intel Scalable Processor (Xeon-SP) CPUs use a different
		 * ART frequency.  Since Xeon-SP uses the same
		 * DisplayModel / DisplayFamily as Xeon-W, we need to
		 * use the platform ID (or, as XNU calls it, the "processor
		 * flag") to differentiate the two.
		 */
		return is_xeon_sp(infop->cpuid_processor_flag) ?
		       BASE_ART_CLOCK_SOURCE_SP : BASE_ART_CLOCK_SOURCE;
	case CPUID_MODEL_SKYLAKE:
	case CPUID_MODEL_SKYLAKE_DT:
	case CPUID_MODEL_KABYLAKE:
	case CPUID_MODEL_KABYLAKE_DT:
	case CPUID_MODEL_COMETLAKE_DT:
	case CPUID_MODEL_COMETLAKE_ULT:
		return BASE_ART_CLOCK_SOURCE;
	case CPUID_MODEL_ICELAKE_X:
	case CPUID_MODEL_ICELAKE_D:
	case CPUID_MODEL_SAPPHIRERAPIDS:
	case CPUID_MODEL_EMERALDRAPIDS:
	case CPUID_MODEL_GOLDMONT_X:
		return BASE_ART_CLOCK_SOURCE_SP;
	case CPUID_MODEL_GOLDMONT:
	case CPUID_MODEL_GOLDMONT_PLUS:
		return BASE_ART_CLOCK_SOURCE_ATOM;
	default:
		return 0;
	}
}

/*
 * Initialize the various conversion factors needed by code referencing
 * the TSC.
 */
void
tsc_init(void)
{
	boolean_t       N_by_2_bus_ratio = FALSE;

	if (cpuid_vmm_present()) {
		kprintf("VMM vendor %s TSC frequency %u KHz bus frequency %u KHz\n",
		    cpuid_vmm_family_string(),
		    cpuid_vmm_info()->cpuid_vmm_tsc_frequency,
		    cpuid_vmm_info()->cpuid_vmm_bus_frequency);

		if (cpuid_vmm_info()->cpuid_vmm_tsc_frequency &&
		    cpuid_vmm_info()->cpuid_vmm_bus_frequency) {
			busFreq = (uint64_t)cpuid_vmm_info()->cpuid_vmm_bus_frequency * kilo;
			busFCvtt2n = ((1 * Giga) << 32) / busFreq;
			busFCvtn2t = 0xFFFFFFFFFFFFFFFFULL / busFCvtt2n;

			tscFreq = (uint64_t)cpuid_vmm_info()->cpuid_vmm_tsc_frequency * kilo;
			tscFCvtt2n = ((1 * Giga) << 32) / tscFreq;
			tscFCvtn2t = 0xFFFFFFFFFFFFFFFFULL / tscFCvtt2n;

			tscGranularity = tscFreq / busFreq;

			bus2tsc = tmrCvt(busFCvtt2n, tscFCvtn2t);

			return;
		}
		/* A hypervisor's MSRs are not the processor's: measure. */
		if (cpuid_vmm_info()->cpuid_vmm_tsc_frequency) {
			tsc_set_frequency((uint64_t)
			    cpuid_vmm_info()->cpuid_vmm_tsc_frequency * kilo,
			    "the hypervisor");
		} else {
			tsc_init_measured();
		}
		return;
	}

	if (cpuid_info()->cpuid_ven == CPUID_VEN_AMD) {
		uint64_t frequency = tsc_amd_p0_frequency();

		if (frequency != 0) {
			tsc_set_frequency(frequency, "the P0 P-state");
		} else {
			tsc_init_measured();
		}
		return;
	}

	switch (cpuid_cpufamily()) {
	case CPUFAMILY_INTEL_KABYLAKE:
	case CPUFAMILY_INTEL_ICELAKE:
	case CPUFAMILY_INTEL_COMETLAKE:
	case CPUFAMILY_INTEL_SKYLAKE:
	case CPUFAMILY_INTEL_GOLDMONT:
	case CPUFAMILY_INTEL_GOLDMONTPLUS:
	case CPUFAMILY_INTEL_TIGERLAKE:
	case CPUFAMILY_INTEL_ROCKETLAKE:
	case CPUFAMILY_INTEL_ALDERLAKE:
	case CPUFAMILY_INTEL_RAPTORLAKE:
	case CPUFAMILY_INTEL_METEORLAKE:
	case CPUFAMILY_INTEL_SAPPHIRERAPIDS:
	case CPUFAMILY_INTEL_EMERALDRAPIDS: {
		/*
		 * SkyLake and later has an Always Running Timer (ART) providing
		 * the reference frequency. CPUID leaf 0x15 determines the
		 * rationship between this and the TSC frequency expressed as
		 *   -	multiplier (numerator, N), and
		 *   -	divisor (denominator, M).
		 * So that TSC = ART * N / M.
		 */
		i386_cpu_info_t *infop = cpuid_info();
		cpuid_tsc_leaf_t *tsc_leafp = &infop->cpuid_tsc_leaf;
		uint64_t         N = (uint64_t) tsc_leafp->numerator;
		uint64_t         M = (uint64_t) tsc_leafp->denominator;
		uint64_t         refFreq = tsc_crystal_frequency(infop);

		if (N == 0 || M == 0 || refFreq == 0) {
			tsc_init_measured();
			return;
		}
		tscFreq = refFreq * N / M;
		busFreq = tscFreq;              /* bus is APIC frequency */
		tsc_apic_frequency_unknown = TRUE;

		kprintf(" ART: Frequency = %6d.%06dMHz, N/M = %lld/%llu\n",
		    (uint32_t)(refFreq / Mega),
		    (uint32_t)(refFreq % Mega),
		    N, M);

		break;
	}
	case CPUFAMILY_INTEL_NEHALEM:
	case CPUFAMILY_INTEL_WESTMERE:
	case CPUFAMILY_INTEL_SANDYBRIDGE:
	case CPUFAMILY_INTEL_IVYBRIDGE:
	case CPUFAMILY_INTEL_HASWELL:
	case CPUFAMILY_INTEL_BROADWELL: {
		uint64_t msr_flex_ratio;
		uint64_t msr_platform_info;

		if (rdmsr64_carefully(MSR_PLATFORM_INFO, &msr_platform_info) != 0 ||
		    bitfield(msr_platform_info, 15, 8) == 0) {
			tsc_init_measured();
			return;
		}
		/* See if FLEX_RATIO is being used */
		if (rdmsr64_carefully(MSR_FLEX_RATIO, &msr_flex_ratio) != 0) {
			msr_flex_ratio = 0;
		}
		flex_ratio_min = (uint32_t)bitfield(msr_platform_info, 47, 40);
		flex_ratio_max = (uint32_t)bitfield(msr_platform_info, 15, 8);
		/* No BIOS-programed flex ratio. Use hardware max as default */
		tscGranularity = flex_ratio_max;
		if (msr_flex_ratio & bit(16)) {
			/* Flex Enabled: Use this MSR if less than max */
			flex_ratio = (uint32_t)bitfield(msr_flex_ratio, 15, 8);
			if (flex_ratio != 0 && flex_ratio < flex_ratio_max) {
				tscGranularity = flex_ratio;
			}
		}

		busFreq = EFI_get_frequency("FSBFrequency");
		/* If EFI isn't configured correctly, use a constant
		 * value. See 6036811.
		 */
		if (busFreq == 0) {
			busFreq = BASE_NHM_CLOCK_SOURCE;
		}

		break;
	}
	case CPUFAMILY_INTEL_PENRYN: {
		uint64_t        prfsts;

		if (rdmsr64_carefully(IA32_PERF_STS, &prfsts) != 0 ||
		    bitfield(prfsts, 44, 40) == 0) {
			tsc_init_measured();
			return;
		}
		tscGranularity = (uint32_t)bitfield(prfsts, 44, 40);
		N_by_2_bus_ratio = (prfsts & bit(46)) != 0;

		busFreq = EFI_get_frequency("FSBFrequency");
		if (busFreq == 0) {
			tsc_init_measured();
			return;
		}
		break;
	}
	default:
		tsc_init_measured();
		return;
	}

	if (busFreq != 0) {
		busFCvtt2n = ((1 * Giga) << 32) / busFreq;
		busFCvtn2t = 0xFFFFFFFFFFFFFFFFULL / busFCvtt2n;
	} else {
		panic("tsc_init: no bus frequency");
	}

	kprintf(" BUS: Frequency = %6d.%06dMHz, "
	    "cvtt2n = %08X.%08X, cvtn2t = %08X.%08X\n",
	    (uint32_t)(busFreq / Mega),
	    (uint32_t)(busFreq % Mega),
	    (uint32_t)(busFCvtt2n >> 32), (uint32_t)busFCvtt2n,
	    (uint32_t)(busFCvtn2t >> 32), (uint32_t)busFCvtn2t);

	if (tscFreq == busFreq) {
		bus2tsc = 1;
		tscGranularity = 1;
		tscFCvtn2t = busFCvtn2t;
		tscFCvtt2n = busFCvtt2n;
	} else {
		/*
		 * Get the TSC increment.  The TSC is incremented by this
		 * on every bus tick.  Calculate the TSC conversion factors
		 * to and from nano-seconds.
		 * The tsc granularity is also called the "bus ratio".
		 * If the N/2 bit is set this indicates the bus ration is
		 * 0.5 more than this - i.e.  that the true bus ratio
		 * is (2*tscGranularity + 1)/2.
		 */
		if (N_by_2_bus_ratio) {
			tscFCvtt2n = busFCvtt2n * 2 / (1 + 2 * tscGranularity);
		} else {
			tscFCvtt2n = busFCvtt2n / tscGranularity;
		}

		tscFreq = ((1 * Giga) << 32) / tscFCvtt2n;
		tscFCvtn2t = 0xFFFFFFFFFFFFFFFFULL / tscFCvtt2n;

		/*
		 * Calculate conversion from BUS to TSC
		 */
		bus2tsc = tmrCvt(busFCvtt2n, tscFCvtn2t);
	}

	kprintf(" TSC: Frequency = %6d.%06dMHz, "
	    "cvtt2n = %08X.%08X, cvtn2t = %08X.%08X, gran = %lld%s\n",
	    (uint32_t)(tscFreq / Mega),
	    (uint32_t)(tscFreq % Mega),
	    (uint32_t)(tscFCvtt2n >> 32), (uint32_t)tscFCvtt2n,
	    (uint32_t)(tscFCvtn2t >> 32), (uint32_t)tscFCvtn2t,
	    tscGranularity, N_by_2_bus_ratio ? " (N/2)" : "");
}

void
tsc_get_info(tscInfo_t *info)
{
	info->busFCvtt2n     = busFCvtt2n;
	info->busFCvtn2t     = busFCvtn2t;
	info->tscFreq        = tscFreq;
	info->tscFCvtt2n     = tscFCvtt2n;
	info->tscFCvtn2t     = tscFCvtn2t;
	info->tscGranularity = tscGranularity;
	info->bus2tsc        = bus2tsc;
	info->busFreq        = busFreq;
	info->flex_ratio     = flex_ratio;
	info->flex_ratio_min = flex_ratio_min;
	info->flex_ratio_max = flex_ratio_max;
}

#if DEVELOPMENT || DEBUG
void
cpu_data_tsc_sync_deltas_string(char *buf, uint32_t buflen,
    uint32_t start_cpu, uint32_t end_cpu)
{
	int cnt;
	uint32_t offset = 0;

	if (start_cpu >= real_ncpus || end_cpu >= real_ncpus) {
		if (buflen >= 1) {
			buf[0] = 0;
		}
		return;
	}

	for (uint32_t curcpu = start_cpu; curcpu <= end_cpu; curcpu++) {
		cnt = snprintf(buf + offset, buflen - offset, "0x%llx ", cpu_datap(curcpu)->tsc_sync_delta);
		if (cnt < 0 || (offset + (unsigned) cnt >= buflen)) {
			break;
		}
		offset += cnt;
	}
	if (offset >= 1) {
		buf[offset - 1] = 0;    /* Clip the final, trailing space */
	}
}
#endif /* DEVELOPMENT || DEBUG */
