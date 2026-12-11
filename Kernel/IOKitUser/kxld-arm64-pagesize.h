/* arm64-only force-include for kxld_util.c (Kernel/IOKitUser/Makefile.kxld).
 * mach/arm/vm_param.h defines PAGE_SIZE as vm_page_size (variable) on arm64,
 * which cannot initialize the static s_cross_link_page_size in kxld_util.c.
 * Include the header first (its guard then blocks redefinition), then pin
 * PAGE_SIZE to the arm64 page size: 16K (__ARM_16K_PG__=1,
 * Kernel/xnu/osfmk/arm/proc_reg.h; host sysconf probe = 16384). */
#include <mach/vm_param.h>
#ifdef PAGE_SIZE
#undef PAGE_SIZE
#endif
#define PAGE_SIZE 16384
