/*
 * D7: libmacho slot_name SPI (SDK: mach/mach.h; host probe D7-probe9.c).
 * Apple OSS cctools libmacho NXGetArchInfoFromCpuType provides the same
 * name/description strings as Apple libmacho's slot_name():
 *   (CPU_TYPE_X86_64, ALL) -> "x86_64" / "Intel x86-64"
 *   (CPU_TYPE_ARM64, 0)    -> "arm64" / "ARM64"
 * Apple: cctools libmacho (APS L 2.0), license kept in the in-tree sources.
 */
#include <mach/mach.h>
#include <mach-o/arch.h>

void
slot_name(cpu_type_t cputype, cpu_subtype_t cpusubtype,
    char **name_out, char **server_out)
{
	const NXArchInfo *info = NXGetArchInfoFromCpuType(cputype, cpusubtype);

	if (name_out != NULL)
		*name_out = info != NULL ? __DECONST(char *, info->name) : NULL;
	if (server_out != NULL)
		*server_out = info != NULL ? __DECONST(char *, info->description) : NULL;
}
