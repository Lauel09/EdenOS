#include <mach-o/dyld.h>
#include <mach-o/dyld_priv.h>
#include <stdio.h>

static void
mark(const char *name)
{
	printf("DYLDAPI-%s\n", name);
	fflush(stdout);
}

int
main(void)
{
	const struct mach_header *mh = _dyld_get_image_header(0);
	dyld_build_version_t macos_10_9 = { .platform = PLATFORM_MACOS, .version = 0x000a0900 };

	mark("begin");
	printf("mh=%p images=%u name=%s\n", (void *)mh, _dyld_image_count(), _dyld_get_image_name(0));
	fflush(stdout);
	mark("slide");
	printf("slide=%ld\n", (long)_dyld_get_image_slide(mh));
	fflush(stdout);
	mark("platform");
	printf("platform=%d\n", dyld_get_active_platform());
	fflush(stdout);
	mark("sdk-at-least");
	printf("sdk=%d\n", dyld_sdk_at_least(mh, macos_10_9));
	fflush(stdout);
	mark("program-sdk-at-least");
	printf("prog=%d\n", dyld_program_sdk_at_least(macos_10_9));
	fflush(stdout);
	mark("process-is-restricted");
	printf("restricted=%d\n", dyld_process_is_restricted());
	fflush(stdout);
	mark("memory-immutable");
	printf("immutable=%d\n", _dyld_is_memory_immutable("hello world", 11));
	fflush(stdout);
	mark("objc-selector");
	printf("sel=%s\n", _dyld_get_objc_selector("alloc"));
	fflush(stdout);
	mark("done");
	return 0;
}
