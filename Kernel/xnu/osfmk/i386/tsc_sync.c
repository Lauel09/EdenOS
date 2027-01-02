/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
/*
 * TSC agreement between a starting processor and the one starting it.
 *
 * The starting processor asks for the other's TSC several times and keeps
 * the round trip that took least: the offset is then known to within half of
 * it. A processor that is off by more than the margin plus that error
 * corrects itself, through IA32_TSC_ADJUST (Intel SDM vol. 3B, "IA32_TSC_ADJUST
 * MSR") or by writing the TSC, and is measured again. FreeBSD does the same
 * job in sys/x86/x86/tsc.c (test_tsc, adj_smp_tsc) by rendezvous.
 *
 * Nothing is printed here: both processors have interrupts disabled and the
 * others are held in a rendezvous. Every wait is bounded by the waiting
 * processor's own TSC.
 */

#include <kern/cpu_data.h>
#include <kern/cpu_number.h>
#include <i386/cpuid.h>
#include <i386/machine_cpu.h>
#include <i386/proc_reg.h>
#include <i386/tsc.h>
#include <i386/tsc_sync.h>
#include <i386/x86_decode.h>

#define TSC_SYNC_ROUNDS         32
#define TSC_SYNC_ATTEMPTS       3

enum tsc_sync_command {
	TSC_SYNC_READ,          /* answer with the TSC */
	TSC_SYNC_ADJUST,        /* add argument to the TSC */
	TSC_SYNC_QUIT,
};

static struct {
	int             cpu;            /* the one announced, -1 if none */
	uint32_t        ready;
	uint32_t        request;        /* bumped for each command */
	uint32_t        command;
	int64_t         argument;
	uint32_t        reply;          /* set to request once answered */
	uint64_t        value;
} tsc_sync __attribute__((aligned(64))) = { .cpu = -1 };

static uint64_t
tsc_sync_read(void)
{
	mfence();
	return rdtsc64();
}

/* Wait at most a tenth of a second for *word to become value. */
static boolean_t
tsc_sync_wait(const uint32_t *word, uint32_t value)
{
	uint64_t start = rdtsc64();

	while (__atomic_load_n(word, __ATOMIC_ACQUIRE) != value) {
		if (rdtsc64() - start > tscFreq / 10) {
			return FALSE;
		}
		cpu_pause();
	}
	return TRUE;
}

void
tsc_sync_prepare(int cpu)
{
	tsc_sync.ready = 0;
	tsc_sync.request = 0;
	tsc_sync.reply = 0;
	__atomic_store_n(&tsc_sync.cpu, cpu, __ATOMIC_RELEASE);
}

void
tsc_sync_finish(void)
{
	__atomic_store_n(&tsc_sync.cpu, -1, __ATOMIC_RELEASE);
}

static boolean_t
tsc_sync_call(enum tsc_sync_command command, int64_t argument, uint64_t *value)
{
	uint32_t request = tsc_sync.request + 1;

	tsc_sync.command = command;
	tsc_sync.argument = argument;
	__atomic_store_n(&tsc_sync.request, request, __ATOMIC_RELEASE);
	if (!tsc_sync_wait(&tsc_sync.reply, request)) {
		return FALSE;
	}
	*value = tsc_sync.value;
	return TRUE;
}

static boolean_t
tsc_sync_measure(struct x86_tsc_sample *best)
{
	struct x86_tsc_sample   sample;
	uint64_t                before, remote, after;
	unsigned int            i;

	best->offset = 0;
	best->error = UINT64_MAX;
	for (i = 0; i < TSC_SYNC_ROUNDS; i++) {
		before = tsc_sync_read();
		if (!tsc_sync_call(TSC_SYNC_READ, 0, &remote)) {
			return FALSE;
		}
		after = tsc_sync_read();
		sample = x86_tsc_round_trip(before, remote, after);
		if (sample.error < best->error) {
			*best = sample;
		}
	}
	return TRUE;
}

void
tsc_sync_starter(uint64_t margin, struct tsc_sync_result *result)
{
	struct x86_tsc_sample   sample;
	uint64_t                ignored;
	unsigned int            attempt;

	if (!tsc_sync_wait(&tsc_sync.ready, 1) || !tsc_sync_measure(&sample)) {
		goto out;
	}
	result->measured = TRUE;
	result->first_offset = sample.offset;

	for (attempt = 0; attempt < TSC_SYNC_ATTEMPTS &&
	    x86_tsc_disagrees(sample, margin); attempt++) {
		result->corrected = TRUE;
		if (!tsc_sync_call(TSC_SYNC_ADJUST, -sample.offset, &ignored) ||
		    !tsc_sync_measure(&sample)) {
			goto out;
		}
	}
	result->final_offset = sample.offset;
	result->error = sample.error;
	result->disagrees = x86_tsc_disagrees(sample, margin);
	result->completed = TRUE;
out:
	/*
	 * If the counters cannot be shown to agree, or software had to change
	 * one under a hypervisor, which may not keep it changed, make time
	 * monotonic in software.
	 */
	if (!result->completed || result->disagrees ||
	    (result->corrected && cpuid_vmm_present())) {
		rtc_keep_time_monotonic();
	}
	(void) tsc_sync_call(TSC_SYNC_QUIT, 0, &ignored);
}

/*
 * IA32_TSC_ADJUST is used only if CPUID reports it, on Intel, and the value
 * found in it is one firmware could sensibly have left there.
 */
static boolean_t
tsc_sync_adjust_value(uint64_t *adjust)
{
	if (cpuid_info()->cpuid_ven != CPUID_VEN_INTEL ||
	    (cpuid_leaf7_features() & CPUID_LEAF7_FEATURE_TSCOFF) == 0 ||
	    rdmsr64_carefully(MSR_IA32_TSC_ADJUST, adjust) != 0) {
		return FALSE;
	}
	return (int64_t)*adjust <= INT32_MAX && (int64_t)*adjust >= -INT32_MAX;
}

static void
tsc_sync_correct(int64_t delta, boolean_t use_adjust, uint64_t *adjust)
{
	if (use_adjust) {
		/* The MSR moves by exactly what the TSC moves by. */
		*adjust += (uint64_t)delta;
		if (wrmsr64_carefully(MSR_IA32_TSC_ADJUST, *adjust) == 0) {
			return;
		}
		*adjust -= (uint64_t)delta;
	}
	(void) wrmsr64_carefully(MSR_IA32_TSC, rdtsc64() + (uint64_t)delta);
}

void
tsc_sync_target(void)
{
	uint64_t        adjust = 0, start;
	uint32_t        seen = 0, request;
	boolean_t       use_adjust;
	uint32_t        command;

	if (__atomic_load_n(&tsc_sync.cpu, __ATOMIC_ACQUIRE) != cpu_number()) {
		return;
	}
	use_adjust = tsc_sync_adjust_value(&adjust);
	__atomic_store_n(&tsc_sync.ready, 1, __ATOMIC_RELEASE);

	start = rdtsc64();
	for (;;) {
		request = __atomic_load_n(&tsc_sync.request, __ATOMIC_ACQUIRE);
		if (request == seen) {
			if (rdtsc64() - start > tscFreq / 5) {
				return;
			}
			cpu_pause();
			continue;
		}
		seen = request;
		command = tsc_sync.command;
		if (command == TSC_SYNC_ADJUST) {
			tsc_sync_correct(tsc_sync.argument, use_adjust, &adjust);
		}
		tsc_sync.value = tsc_sync_read();
		__atomic_store_n(&tsc_sync.reply, request, __ATOMIC_RELEASE);
		if (command == TSC_SYNC_QUIT) {
			return;
		}
		/* Restart the limit: the TSC may just have been moved. */
		start = rdtsc64();
	}
}
