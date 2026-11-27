/*
 * D3 SMP probe: report hw.ncpu/hw.activecpu and the distinct CPU ids that ran
 * four busy threads.  CPU identity comes from Mach's PROCESSOR_CPU_LOAD_INFO
 * (mach/processor_info.h in the macOS SDK): per-CPU user ticks are sampled
 * before and after the threads run, so a CPU id appears only if work ran on
 * it.  No private API and no kernel structure is used.
 */
#include <mach/mach.h>
#include <mach/processor_info.h>
#include <mach/host_info.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define NTHREADS 4
#define SECONDS 3

static volatile int running;

static void *spin(void *arg)
{
	volatile uint64_t x = (uint64_t)(uintptr_t)arg + 1;
	while (running) {
		x = x * 6364136223846793005ULL + 1;
	}
	(void)x;
	return NULL;
}

static int sysctl_int(const char *name)
{
	int value = 0;
	size_t len = sizeof(value);
	if (sysctlbyname(name, &value, &len, NULL, 0) != 0) {
		return -1;
	}
	return value;
}

int main(void)
{
	processor_cpu_load_info_t before = NULL, after = NULL;
	mach_msg_type_number_t nbefore = 0, nafter = 0;
	natural_t npre_count = 0, npost_count = 0;
	pthread_t threads[NTHREADS];
	int i, used = 0;

	printf("D3-NCPU=%d\n", sysctl_int("hw.ncpu"));
	printf("D3-ACTIVECPU=%d\n", sysctl_int("hw.activecpu"));

	if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO,
	    &npre_count, (processor_info_array_t *)&before, &nbefore) != KERN_SUCCESS ||
	    before == NULL) {
		printf("D3-CPUS=ERROR: before sample failed\n");
		return 1;
	}
	running = 1;
	for (i = 0; i < NTHREADS; i++) {
		if (pthread_create(&threads[i], NULL, spin,
		    (void *)(uintptr_t)i) != 0) {
			printf("D3-CPUS=ERROR: pthread_create %d failed\n", i);
			running = 0;
			return 1;
		}
	}
	sleep(SECONDS);
	running = 0;
	for (i = 0; i < NTHREADS; i++) {
		pthread_join(threads[i], NULL);
	}
	if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO,
	    &npost_count, (processor_info_array_t *)&after, &nafter) != KERN_SUCCESS ||
	    after == NULL) {
		printf("D3-CPUS=ERROR: after sample failed\n");
		return 1;
	}

	printf("D3-CPUS=");
	for (i = 0; i < (int)nbefore && i < (int)nafter; i++) {
		/* cpu_ticks[CPU_STATE_USER] advances only when a thread runs on
		 * this processor in user mode. */
		if (after[i].cpu_ticks[CPU_STATE_USER] >
		    before[i].cpu_ticks[CPU_STATE_USER]) {
			if (used) {
				printf(",");
			}
			printf("%d", i);
			used++;
		}
	}
	printf("\nD3-CPUS-USED=%d\n", used);
	printf("D3-THREADS=%d\n", NTHREADS);
	vm_deallocate(mach_task_self(), (vm_address_t)before,
	    nbefore * sizeof(processor_cpu_load_info_data_t));
	vm_deallocate(mach_task_self(), (vm_address_t)after,
	    nafter * sizeof(processor_cpu_load_info_data_t));
	return 0;
}
