#include <mach/mach.h>
#include <stdio.h>

int
main(void)
{
	mach_port_t host;
	host_basic_info_data_t info;
	mach_msg_type_number_t count = HOST_BASIC_INFO_COUNT;
	kern_return_t kr;

	printf("HOSTINFO begin\n");
	fflush(stdout);
	host = mach_host_self();
	printf("HOSTINFO port=%u\n", host);
	fflush(stdout);
	kr = host_info(host, HOST_BASIC_INFO, (host_info_t)&info, &count);
	printf("HOSTINFO kr=%d cpus=%d mem=%llu\n", kr, info.avail_cpus,
	    (unsigned long long)info.memory_size);
	fflush(stdout);
	return kr != KERN_SUCCESS;
}
