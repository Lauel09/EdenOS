/*
 * Copyright (c) 2026 ravynOS contributors. BSD-3-Clause. See LICENSES.md.
 *
 * PSCI calls for QEMU virt (AArch64), lane A2d. Conduit comes from
 * the DT /psci node `method` property published by the loader
 * (BOOT-CONTRACT.md §6): "hvc" on QEMU virt. Function IDs are the
 * PSCI AArch64 encodings (VERSION 0x84000000, FEATURES 0x8400000A,
 * CPU_ON 0xC4000003); the SMP probe
 * (tools/bootloader/test/gic_timer_probe_arm64.c) validates them
 * empirically under HVF before kernel SMP relies on this file.
 * Round 10 (probe cycle120): QEMU PSCI matches target_cpu against
 * the machine MPIDRs (plain Aff0..N). DT reg affinities carry the
 * boot MPIDR's upper bits — under HVF `-cpu host` that Aff3 reads
 * the host CPU's 0x80, and CPU_ON with those affinities returns
 * INVALID_PARAMETERS (-2) while plain Aff0 starts the CPU. On real
 * hardware the DT affinity equals the machine MPIDR, so the retry
 * masks below never trigger there (first attempt already matches).
 */
#include <pexpert/pexpert.h>
#include <pexpert/protos.h>
#include <pexpert/device_tree.h>
#include <pexpert/arm/pe_psci.h>

#if defined(__arm64__)

#define PSCI_VERSION_ID   0x84000000ULL
#define PSCI_FEATURES_ID  0x8400000AULL
#define PSCI_CPU_ON_ID    0xC4000003ULL
#define PSCI_SYSTEM_OFF_ID   0x84000008ULL
#define PSCI_SYSTEM_RESET_ID 0x84000009ULL
#define PSCI_INVALID_PARAMETERS (-2)
#define PSCI_NOT_SUPPORTED (-1)

static boolean_t psci_checked;
static boolean_t psci_present;
static boolean_t psci_use_smc; /* FALSE=hvc (QEMU virt default) */

static void
psci_check_dt(void)
{
	DTEntry entryP;
	char   *method = NULL;
	uint32_t mlen = 0;

	if (psci_checked) {
		return;
	}
	psci_checked = TRUE;
	if (SecureDTFindEntry("name", "psci", &entryP) != kSuccess) {
		return;
	}
	psci_present = TRUE;
	if (SecureDTGetProperty(entryP, "method", (void **)&method, &mlen) == kSuccess &&
	    method != NULL && strncmp(method, "smc", 3) == 0) {
		psci_use_smc = TRUE;
	}
}

boolean_t
pe_psci_present(void)
{
	psci_check_dt();
	return psci_present;
}

static uint64_t
psci_call(uint64_t fn, uint64_t a1, uint64_t a2, uint64_t a3)
{
	/* Pinned registers: plain "r" constraints let the compiler place an
	 * input in x0 while an earlier mov already wrote x0 (clobbered). */
	register uint64_t r0 __asm__("x0") = fn;
	register uint64_t r1 __asm__("x1") = a1;
	register uint64_t r2 __asm__("x2") = a2;
	register uint64_t r3 __asm__("x3") = a3;

	if (psci_use_smc) {
		__asm__ volatile ("smc #0" : "+r"(r0)
		    : "r"(r1), "r"(r2), "r"(r3) : "memory");
	} else {
		__asm__ volatile ("hvc #0" : "+r"(r0)
		    : "r"(r1), "r"(r2), "r"(r3) : "memory");
	}
	return r0;
}

uint32_t
pe_psci_version(void)
{
	psci_check_dt();
	if (!psci_present) {
		return 0;
	}
	return (uint32_t)psci_call(PSCI_VERSION_ID, 0, 0, 0);
}

int32_t
pe_psci_cpu_on(uint32_t cpu_affinity, vm_offset_t entry_phys, vm_offset_t context)
{
	static const uint32_t aff_masks[3] = {
		0xffffffffu, /* full DT/MPIDR affinity (real hardware) */
		0x0000ffffu, /* Aff0+Aff1 */
		0x000000ffu, /* Aff0 only (QEMU machine MPIDRs under HVF) */
	};
	int32_t ret = PSCI_INVALID_PARAMETERS;
	unsigned i;

	psci_check_dt();
	if (!psci_present) {
		return PSCI_INVALID_PARAMETERS; /* no PSCI conduit published */
	}
	/* Retry with progressively masked affinities only on
	 * INVALID_PARAMETERS (probe cycle120 evidence); any other result
	 * (SUCCESS / ALREADY_ON / errors from a started CPU) is final. */
	for (i = 0; i < 3; i++) {
		uint32_t aff = cpu_affinity & aff_masks[i];

		if (i > 0 && aff == (cpu_affinity & aff_masks[i - 1])) {
			continue; /* same encoding already tried */
		}
		ret = (int32_t)(uint32_t)psci_call(PSCI_CPU_ON_ID,
		    (uint64_t)aff, (uint64_t)entry_phys, (uint64_t)context);
		if (ret != PSCI_INVALID_PARAMETERS) {
			break;
		}
	}
	return ret;
}

int32_t
pe_psci_system_off(void)
{
	psci_check_dt();
	if (!psci_present) {
		return PSCI_NOT_SUPPORTED;
	}
	return (int32_t)(uint32_t)psci_call(PSCI_SYSTEM_OFF_ID, 0, 0, 0);
}

int32_t
pe_psci_system_reset(void)
{
	psci_check_dt();
	if (!psci_present) {
		return PSCI_NOT_SUPPORTED;
	}
	return (int32_t)(uint32_t)psci_call(PSCI_SYSTEM_RESET_ID, 0, 0, 0);
}

#endif /* __arm64__ */
