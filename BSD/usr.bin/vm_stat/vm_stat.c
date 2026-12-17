/* SPDX-License-Identifier: MPL-2.0 */
/*
 * vm_stat - report Mach virtual memory statistics (EdenOS).
 */

#include <mach/mach.h>
#include <mach/mach_host.h>
#include <stdio.h>
#include <stdlib.h>

static void
field(const char *label, uint64_t value)
{
	printf("%-30s%17llu.\n", label, (unsigned long long)value);
}

int
main(int argc, char *argv[])
{
	vm_statistics64_data_t vm;
	mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
	vm_size_t page_size = 0;
	mach_port_t host = mach_host_self();
	kern_return_t kr;

	(void)argc;
	(void)argv;
	kr = host_page_size(host, &page_size);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "vm_stat: host_page_size failed (%d)\n", (int)kr);
		return 1;
	}
	kr = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &count);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "vm_stat: host_statistics64 failed (%d)\n", (int)kr);
		return 1;
	}

	printf("Mach Virtual Memory Statistics: (page size of %u bytes)\n",
	    (unsigned)page_size);
	field("Pages free:", vm.free_count);
	field("Pages active:", vm.active_count);
	field("Pages inactive:", vm.inactive_count);
	field("Pages speculative:", vm.speculative_count);
	field("Pages throttled:", vm.throttled_count);
	field("Pages wired down:", vm.wire_count);
	field("Pages purgeable:", vm.purgeable_count);
	field("\"Translation faults\":", vm.faults);
	field("Pages copy-on-write:", vm.cow_faults);
	field("Pages zero filled:", vm.zero_fill_count);
	field("Pages reactivated:", vm.reactivations);
	field("Pages purged:", vm.purges);
	field("File-backed pages:", vm.external_page_count);
	field("Anonymous pages:", vm.internal_page_count);
	field("Pages stored in compressor:", vm.total_uncompressed_pages_in_compressor);
	field("Pages occupied by compressor:", vm.compressor_page_count);
	field("Decompressions:", vm.decompressions);
	field("Compressions:", vm.compressions);
	field("Pageins:", vm.pageins);
	field("Pageouts:", vm.pageouts);
	field("Swapins:", vm.swapins);
	field("Swapouts:", vm.swapouts);
	return 0;
}
