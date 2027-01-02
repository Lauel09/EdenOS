// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027
//
// Links kexts with the kernel's own KXLD sources, built as the kernel builds
// them, against the kernel laid out as it is in memory. The allocator checks
// what kalloc checks on a free: heap, size and double free. Run by run.py.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/machine.h>
#include <mach-o/loader.h>
#include <kern/kalloc.h>
#include <libkern/kxld.h>
#include "kxld_util.h"

/* The checking kernel heap. */

struct kalloc_heap {
	const char *name;
};
static struct kalloc_heap heap_default = { "default" };
static struct kalloc_heap heap_data = { "data" };
kalloc_heap_t KHEAP_DEFAULT = &heap_default;
kalloc_heap_t KHEAP_DATA_PRIVATE = &heap_data;

#define MAX_BLOCKS 65536

static struct block {
	void *ptr;
	size_t size;
	kalloc_heap_t heap;
} blocks[MAX_BLOCKS];
static size_t nblocks;
static unsigned long nallocs, nfrees;

static void
fail(const char *what, void *ptr, size_t size)
{
	fprintf(stderr, "FAIL heap: %s, address %p, size %zu\n", what, ptr, size);
	abort();
}

void *
test_alloc(kalloc_heap_t heap, size_t size)
{
	void *p = calloc(1, size ? size : 1);
	if (!p || nblocks == MAX_BLOCKS) {
		fail("out of memory", NULL, size);
	}
	blocks[nblocks++] = (struct block){ p, size, heap };
	nallocs++;
	return p;
}

void
test_free(kalloc_heap_t heap, void *ptr, size_t size)
{
	if (!ptr) {
		return;
	}
	for (size_t i = nblocks; i-- > 0;) {
		if (blocks[i].ptr != ptr) {
			continue;
		}
		if (blocks[i].heap != heap) {
			fprintf(stderr, "FAIL heap: allocated from %s, freed to %s\n",
			    blocks[i].heap->name, heap->name);
			fail("wrong heap", ptr, size);
		}
		if (blocks[i].size != size) {
			fprintf(stderr, "FAIL heap: allocated %zu bytes\n", blocks[i].size);
			fail("wrong size", ptr, size);
		}
		blocks[i] = blocks[--nblocks];
		nfrees++;
		free(ptr);
		return;
	}
	fail("double free or not allocated", ptr, size);
}

/* OSKext.cpp defines it; the linker only takes its address. */
void
kext_weak_symbol_referenced(void)
{
	abort();
}

/* The link. */

#define KEXT_BASE 0xffffff7f90000000ULL /* within 2GB below the kernel */

static kxld_addr_t next_address = KEXT_BASE;
static u_long last_size;

static kxld_addr_t
allocate(u_long size, KXLDAllocateFlags *flags, void *user)
{
	(void)user;
	kxld_addr_t address = next_address;
	last_size = (size + 4095) & ~4095UL;
	next_address += (last_size + 0xfffff) & ~0xfffffULL;
	*flags = 0;
	return address;
}

static void
log_message(KXLDLogSubsystem subsystem, KXLDLogLevel level, const char *format,
    va_list ap, void *user)
{
	(void)subsystem;
	(void)user;
	if (level <= (getenv("KXLD_LOG") ? atoi(getenv("KXLD_LOG")) : kKxldLogErr)) {
		vfprintf(stderr, format, ap);
		fputc('\n', stderr);
	}
}

static u_char *
slurp(const char *path, u_long *size)
{
	FILE *f = fopen(path, "rb");
	if (!f || fseek(f, 0, SEEK_END)) {
		perror(path);
		exit(2);
	}
	*size = ftell(f);
	rewind(f);
	u_char *data = malloc(*size);
	if (fread(data, 1, *size, f) != *size) {
		exit(2);
	}
	fclose(f);
	return data;
}

/* The kernel's linkedExecutable: its header and segments as loaded, up to the
 * last address (OSKext::allocAndInitFakeKext). */
static u_char *
kernel_image(const char *path, u_long *size)
{
	u_long file_size;
	u_char *file = slurp(path, &file_size);
	const struct mach_header_64 *mh = (const void *)file;
	const struct load_command *lc = (const void *)(mh + 1);
	uint64_t base = 0, end = 0;
	u_char *image = NULL;

	for (int pass = 0; pass < 2; pass++) {
		lc = (const void *)(mh + 1);
		for (uint32_t i = 0; i < mh->ncmds; i++,
		    lc = (const void *)((const char *)lc + lc->cmdsize)) {
			const struct segment_command_64 *seg = (const void *)lc;
			if (lc->cmd != LC_SEGMENT_64 || !seg->vmsize) {
				continue;
			}
			if (pass == 0) {
				if (!strcmp(seg->segname, "__TEXT")) {
					base = seg->vmaddr;
				}
				if (seg->vmaddr + seg->vmsize > end) {
					end = seg->vmaddr + seg->vmsize;
				}
			} else if (seg->vmaddr >= base) {
				memcpy(image + (seg->vmaddr - base), file + seg->fileoff,
				    seg->filesize);
			}
		}
		if (pass == 0) {
			image = calloc(1, end - base);
		}
	}
	/* KXLD reads the kernel's symbols through __LINKEDIT's address. */
	struct load_command *cmd = (void *)(image + sizeof(*mh));
	for (uint32_t i = 0; i < mh->ncmds; i++,
	    cmd = (void *)((char *)cmd + cmd->cmdsize)) {
		struct segment_command_64 *seg = (void *)cmd;
		if (cmd->cmd == LC_SEGMENT_64 && !strcmp(seg->segname, "__LINKEDIT")) {
			seg->vmaddr = (uintptr_t)image + (seg->vmaddr - base);
		}
	}
	free(file);
	*size = end - base;
	return image;
}

static struct {
	char *name;
	u_char *image;
	u_long size;
	int interface;
} kexts[128];
static int nkexts;

static int
find(const char *name)
{
	for (int i = 0; i < nkexts; i++) {
		if (!strcmp(kexts[i].name, name)) {
			return i;
		}
	}
	fprintf(stderr, "FAIL %s: not linked before its user\n", name);
	exit(1);
}

/* One line of the list: "interface id path" or
 * "link id path dependency[:d|:i]...", the dependencies in the order of
 * OSKext::loadExecutable, ":d" direct. */
static int
link_line(KXLDContext *context, char *line, u_char *kernel, u_long kernel_size,
    int keep)
{
	char *p = line, *kind = strsep(&p, "\t"), *name = strsep(&p, "\t");
	char *path = strsep(&p, "\t"), *dep;
	KXLDDependency deps[128] = {};
	u_int n = 0;

	if (!strcmp(kind, "interface")) {
		kexts[nkexts].name = strdup(name);
		kexts[nkexts].image = slurp(path, &kexts[nkexts].size);
		kexts[nkexts++].interface = 1;
		return 0;
	}
	while ((dep = strsep(&p, "\t")) && *dep) {
		char *direct = strrchr(dep, ':');
		*direct++ = 0;
		deps[n].is_direct_dependency = *direct == 'd';
		if (!strcmp(dep, "com.apple.kernel")) {
			deps[n].kext = kernel;
			deps[n].kext_size = kernel_size;
			deps[n].kext_name = (char *)"com.apple.kernel";
		} else {
			int k = find(dep);
			if (kexts[k].interface) {
				deps[n].kext = kernel;
				deps[n].kext_size = kernel_size;
				deps[n].kext_name = (char *)"com.apple.kernel";
				deps[n].interface = kexts[k].image;
				deps[n].interface_size = kexts[k].size;
				deps[n].interface_name = kexts[k].name;
			} else {
				deps[n].kext = kexts[k].image;
				deps[n].kext_size = kexts[k].size;
				deps[n].kext_name = kexts[k].name;
			}
		}
		n++;
	}

	u_long size;
	u_char *file = slurp(path, &size), *linked = NULL;
	kxld_addr_t kmod = 0;
	kern_return_t kr = kxld_link_file(context, file, size, name, NULL, deps, n,
	    &linked, &kmod);
	free(file);
	if (kr || !linked || !kmod) {
		printf("FAIL %s: kxld_link_file %d\n", name, kr);
		return 1;
	}
	if (keep) {
		kexts[nkexts].name = strdup(name);
		kexts[nkexts].image = linked;
		kexts[nkexts++].size = last_size;
	} else {
		kxld_page_free_untracked(linked, last_size);
	}
	return 0;
}

int
main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 3) {
		return 2;
	}
	u_long kernel_size;
	u_char *kernel = kernel_image(argv[1], &kernel_size);
	FILE *list = fopen(argv[2], "r");
	static char line[65536], again[65536];
	KXLDContext *context = NULL;
	int linked = 0, failed = 0;

	if (!list || kxld_create_context(&context, allocate, log_message, 0,
	    CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, 0)) {
		return 2;
	}
	while (fgets(line, sizeof(line), list)) {
		line[strcspn(line, "\n")] = 0;
		int is_link = !strncmp(line, "link\t", 5);
		if (is_link) {
			strcpy(again, line);
		}
		int r = link_line(context, line, kernel, kernel_size, 1);
		failed += r;
		linked += is_link && !r;
	}
	/* OSKext::considerUnloads drops the context; the next load makes a new one. */
	kxld_destroy_context(context);
	size_t held = nblocks - linked;
	if (kxld_create_context(&context, allocate, log_message, 0,
	    CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, 0)) {
		return 2;
	}
	failed += link_line(context, again, kernel, kernel_size, 0);
	kxld_destroy_context(context);
	for (int i = 0; i < nkexts; i++) {
		if (!kexts[i].interface) {
			kxld_page_free_untracked(kexts[i].image, kexts[i].size);
		}
	}

	printf("CHECK kxld_linked: %d\n", linked);
	printf("CHECK kxld_failed: %d\n", failed);
	printf("CHECK kxld_allocations: %lu\n", nallocs);
	printf("CHECK kxld_leaked: %zu\n", nblocks > held ? nblocks : held);
	return failed || nblocks || held || !linked;
}
