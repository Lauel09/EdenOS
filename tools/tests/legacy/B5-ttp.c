#include <mach/mach.h>
#include <mach/host_info.h>
#include <mach/mach_vm.h>
#include <mach/vm_region.h>
#include <mach/arm/thread_status.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int
read_mem(task_t task, uint64_t addr, void *buf, size_t len)
{
	vm_size_t out = 0;
	kern_return_t kr = vm_read_overwrite(task, (vm_address_t)addr,
	    (vm_size_t)len, (vm_address_t)buf, &out);

	if (kr != KERN_SUCCESS || out != len) {
		mach_vm_size_t mout = 0;
		kern_return_t kr2 = mach_vm_read_overwrite(task, (mach_vm_address_t)addr,
		    (mach_vm_size_t)len, (mach_vm_address_t)(uintptr_t)buf, &mout);
		if (kr2 != KERN_SUCCESS || mout != len) {
			printf("TTP read addr=%llx len=%llx kr=%d out=%llu kr2=%d mout=%llu\n",
			    (unsigned long long)addr, (unsigned long long)len,
			    kr, (unsigned long long)out, kr2, (unsigned long long)mout);
			fflush(stdout);
			return -1;
		}
	}
	return 0;
}

static uint64_t
text_size(task_t task, uint64_t hdr_addr)
{
	struct mach_header_64 mh;
	uint8_t cmds[65536];
	uint64_t off = 0;

	if (read_mem(task, hdr_addr, &mh, sizeof(mh)) != 0) {
		printf("TTP TEXTHDR-READFAIL addr=%llx\n", (unsigned long long)hdr_addr);
		fflush(stdout);
		return 0;
	}
	if (mh.magic != MH_MAGIC_64) {
		printf("TTP TEXTHDR-BADMAGIC addr=%llx magic=%x\n", (unsigned long long)hdr_addr, mh.magic);
		fflush(stdout);
		return 0;
	}
	if (mh.sizeofcmds > sizeof(cmds) || read_mem(task, hdr_addr + sizeof(mh), cmds, mh.sizeofcmds) != 0) {
		printf("TTP TEXTHDR-BADCMDS addr=%llx sizeofcmds=%u\n", (unsigned long long)hdr_addr, mh.sizeofcmds);
		fflush(stdout);
		return 0;
	}
	while (off + sizeof(struct load_command) <= mh.sizeofcmds) {
		struct load_command *lc = (struct load_command *)(cmds + off);
		if (lc->cmd == LC_SEGMENT_64 && lc->cmdsize >= sizeof(struct segment_command_64)) {
			struct segment_command_64 *seg = (struct segment_command_64 *)lc;
			if (strncmp(seg->segname, "__TEXT", 16) == 0)
				return seg->vmsize;
		}
		if (lc->cmdsize < sizeof(struct load_command))
			break;
		off += lc->cmdsize;
	}
	return 0;
}

static void
region_info(task_t task, uint64_t addr)
{
	mach_vm_address_t a = addr & ~0xfffULL;
	mach_vm_size_t size = 0;
	vm_region_extended_info_data_t info;
	mach_msg_type_number_t cnt = VM_REGION_EXTENDED_INFO_COUNT;
	mach_port_t object = MACH_PORT_NULL;
	kern_return_t kr = mach_vm_region(task, &a, &size, VM_REGION_EXTENDED_INFO,
	    (vm_region_info_t)&info, &cnt, &object);

	printf("TTP REGION addr=%llx kr=%d start=%llx size=%llx prot=%d share=%d resident=%u swapped=%u dirtied=%u refcnt=%u extpager=%d\n",
	    (unsigned long long)addr, kr, (unsigned long long)a, (unsigned long long)size,
	    info.protection, info.share_mode, info.pages_resident,
	    info.pages_swapped_out, info.pages_dirtied, info.ref_count, info.external_pager);
	fflush(stdout);
	if (object != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), object);
}

static void
task_stats(task_t task)
{
	struct mach_task_basic_info mtbi;
	mach_msg_type_number_t c = MACH_TASK_BASIC_INFO_COUNT;
	kern_return_t kr = task_info(task, MACH_TASK_BASIC_INFO, (task_info_t)&mtbi, &c);

	printf("TTP TASKINFO kr=%d virtual=%llu resident=%llu suspend=%d\n", kr,
	    (unsigned long long)mtbi.virtual_size, (unsigned long long)mtbi.resident_size,
	    mtbi.suspend_count);
	fflush(stdout);
}

static void
host_vm(void)
{
	vm_statistics64_data_t vs;
	mach_msg_type_number_t c = HOST_VM_INFO64_COUNT;
	kern_return_t kr = host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vs, &c);

	printf("TTP HOSTVM kr=%d free=%u active=%u inactive=%u wire=%u compressor=%u pageins=%llu pageouts=%llu\n",
	    kr, vs.free_count, vs.active_count, vs.inactive_count, vs.wire_count,
	    vs.compressor_page_count, (unsigned long long)vs.pageins,
	    (unsigned long long)vs.pageouts);
	fflush(stdout);
}

int
main(int argc, char **argv)
{
	pid_t pid;
	task_t task = MACH_PORT_NULL;
	kern_return_t kr;
	thread_act_array_t threads = NULL;
	mach_msg_type_number_t count = 0, i;
	struct task_dyld_info tdi;
	mach_msg_type_number_t tdi_cnt = TASK_DYLD_INFO_COUNT;
	struct dyld_all_image_infos hdr;
	uint64_t pcs[64];
	int npcs = 0;

	if (argc < 2) {
		fprintf(stderr, "usage: B5ttp pid\n");
		return 2;
	}
	pid = (strcmp(argv[1], "self") == 0) ? getpid() : atoi(argv[1]);
	kr = task_for_pid(mach_task_self(), pid, &task);
	printf("TTP pid=%d kr=%d task=%u\n", pid, kr, task);
	fflush(stdout);
	if (kr != KERN_SUCCESS)
		return 1;
	kr = task_threads(task, &threads, &count);
	printf("TTP threads kr=%d count=%u\n", kr, count);
	fflush(stdout);
	for (i = 0; i < count; i++) {
		arm_thread_state64_t st;
		mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;

		kr = thread_get_state(threads[i], ARM_THREAD_STATE64, (thread_state_t)&st, &cnt);
		printf("TTP th%u kr=%d pc=%llx lr=%llx sp=%llx fp=%llx x16=%llx x0=%llx x1=%llx x2=%llx\n",
		    i, kr,
		    (unsigned long long)st.__pc, (unsigned long long)st.__lr,
		    (unsigned long long)st.__sp, (unsigned long long)st.__fp,
		    (unsigned long long)st.__x[16], (unsigned long long)st.__x[0],
		    (unsigned long long)st.__x[1], (unsigned long long)st.__x[2]);
		fflush(stdout);
		if (kr == KERN_SUCCESS && npcs < 64)
			pcs[npcs++] = (uint64_t)st.__pc;
		mach_port_deallocate(mach_task_self(), threads[i]);
	}
	if (threads)
		vm_deallocate(mach_task_self(), (vm_address_t)threads, count * sizeof(threads[0]));
	for (i = 0; i < (mach_msg_type_number_t)npcs; i++)
		region_info(task, pcs[i]);
	task_stats(task);
	host_vm();

	memset(&tdi, 0, sizeof(tdi));
	kr = task_info(task, TASK_DYLD_INFO, (task_info_t)&tdi, &tdi_cnt);
	printf("TTP dyld-info kr=%d aii=%llx\n", kr, (unsigned long long)tdi.all_image_info_addr);
	fflush(stdout);
	if (kr == KERN_SUCCESS && tdi.all_image_info_addr &&
	    read_mem(task, tdi.all_image_info_addr, &hdr, sizeof(hdr)) == 0) {
		printf("TTP aii version=%u count=%u infoArray=%p\n",
		    hdr.version, hdr.infoArrayCount, (void *)hdr.infoArray);
		fflush(stdout);
		uint64_t bases[256], texts[256];
		char paths[256][512];
		int nimg = 0;
		for (i = 0; i < hdr.infoArrayCount && nimg < 256; i++) {
			struct dyld_image_info info;
			char path[512];
			uint64_t base, tsize;
			int j;

			if (read_mem(task, (uint64_t)(uintptr_t)hdr.infoArray + i * sizeof(info),
			    &info, sizeof(info)) != 0)
				continue;
			memset(path, 0, sizeof(path));
			read_mem(task, (uint64_t)(uintptr_t)info.imageFilePath, path, sizeof(path) - 1);
			base = (uint64_t)(uintptr_t)info.imageLoadAddress;
			tsize = text_size(task, base);
			printf("TTP IMG %u base=%llx text=%llx %s\n", i,
			    (unsigned long long)base, (unsigned long long)tsize, path);
			fflush(stdout);
			for (j = 0; j < npcs; j++) {
				if (pcs[j] >= base && pcs[j] < base + tsize) {
					printf("TTP PC-MATCH pc=%llx image=%s base=%llx off=%llx\n",
					    (unsigned long long)pcs[j], path,
					    (unsigned long long)base,
					    (unsigned long long)(pcs[j] - base));
					fflush(stdout);
				}
			}
			bases[nimg] = base;
			texts[nimg] = tsize;
			strncpy(paths[nimg], path, sizeof(paths[nimg]) - 1);
			paths[nimg][sizeof(paths[nimg]) - 1] = 0;
			nimg++;
		}
		for (i = 0; i < (mach_msg_type_number_t)npcs; i++) {
			int near = -1, next = -1, k;
			for (k = 0; k < nimg; k++) {
				if (bases[k] <= pcs[i] && (near < 0 || bases[k] > bases[near]))
					near = k;
				if (bases[k] > pcs[i] && (next < 0 || bases[k] < bases[next]))
					next = k;
			}
			if (near >= 0)
				printf("TTP NEAR pc=%llx image=%s base=%llx text=%llx off=%llx\n",
				    (unsigned long long)pcs[i], paths[near],
				    (unsigned long long)bases[near], (unsigned long long)texts[near],
				    (unsigned long long)(pcs[i] - bases[near]));
			if (next >= 0)
				printf("TTP NEXT pc=%llx image=%s base=%llx gap=%llx\n",
				    (unsigned long long)pcs[i], paths[next],
				    (unsigned long long)bases[next],
				    (unsigned long long)(bases[next] - pcs[i]));
			fflush(stdout);
		}
	}
	mach_port_deallocate(mach_task_self(), task);
	return 0;
}
