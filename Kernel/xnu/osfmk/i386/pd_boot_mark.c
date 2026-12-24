/*
 * Early boot progress bars on the framebuffer.
 * From PureDarwin, src/Kernel/xnu/osfmk/i386/pd_boot_mark.c, revision 03eebbd9.
 */
#include <stdint.h>
#include <pexpert/boot.h>
#include <i386/pmap.h>
#include <i386/postcode.h>
#include <i386/proc_reg.h>

uint64_t pd_boot_mark_base;
uint32_t pd_boot_mark_rowbytes;
uint32_t pd_boot_mark_width;
uint32_t pd_boot_mark_height;
int pd_boot_mark_physmap;
int pd_boot_mark_nohold;
uint64_t pd_boot_mark_boot_cr3;
uint64_t pd_boot_mark_physmap_cr3;

static void
pd_boot_mark_hold(void)
{
	volatile uint32_t spin = PD_BAND_SPIN;

	if (pd_boot_mark_nohold) {
		return;
	}

	while (spin-- != 0) {
		__asm__ volatile ("rep; nop");
	}
}


extern pml4_entry_t BootPML4[];
extern pdpt_entry_t BootPDPT[];
extern pdpt_entry_t BootFBPDPT[];
extern pd_entry_t BootFBPD[];

static void
pd_boot_mark_map_high(uint64_t fb)
{
	uint64_t page = fb & ~((1ULL << 21) - 1);
	uint32_t slot = (uint32_t)((fb >> 21) & 0x1ff);
	pdpt_entry_t *pdpt = BootPDPT;

	if (fb < (4ULL << 30)) {
		return;
	}
	if (fb >= (512ULL << 30)) {
		BootPML4[(fb >> 39) & 0x1ff] = (pml4_entry_t)ID_MAP_VTOP(BootFBPDPT)
		    | INTEL_PTE_VALID | INTEL_PTE_WRITE;
		pdpt = BootFBPDPT;
	}
	for (uint32_t i = 0; i < 8 && slot + i < 512; i++) {
		BootFBPD[slot + i] = (page + ((uint64_t)i << 21))
		    | INTEL_PTE_VALID | INTEL_PTE_WRITE | INTEL_PTE_PS
		    | INTEL_PTE_NCACHE | INTEL_PTE_WTHRU;
	}
	pdpt[(fb >> 30) & 0x1ff] = (pdpt_entry_t)ID_MAP_VTOP(BootFBPD)
	    | INTEL_PTE_VALID | INTEL_PTE_WRITE;
	set_cr3_raw(get_cr3_raw());
}

void
pd_boot_mark_init(boot_args *args)
{
	if (args == NULL || args->Video.v_baseAddr == 0) {
		return;
	}
	if (args->Video.v_display == GRAPHICS_MODE) {
		return;
	}

	if (args->Video.v_depth != 32 || args->Video.v_rowBytes == 0) {
		return;
	}
	if (args->Video.v_baseAddr < PD_BAND_MIN_BASE) {
		return;
	}

	if (args->Video.v_baseAddr >= (256ULL << 40)) {
		return;
	}
	if (args->Video.v_width == 0 || args->Video.v_width > PD_BAND_MAX_DIM ||
	    args->Video.v_height == 0 || args->Video.v_height > PD_BAND_MAX_DIM) {
		return;
	}
	if (args->Video.v_rowBytes > PD_BAND_MAX_ROWBYTES ||
	    args->Video.v_rowBytes < args->Video.v_width * 4) {
		return;
	}
	pd_boot_mark_map_high(args->Video.v_baseAddr & ~3ULL);
	pd_boot_mark_boot_cr3 = get_cr3_raw();
	pd_boot_mark_base     = args->Video.v_baseAddr & ~3ULL;
	pd_boot_mark_rowbytes = args->Video.v_rowBytes;
	pd_boot_mark_width    = args->Video.v_width;
	pd_boot_mark_height   = args->Video.v_height;
}

uintptr_t
pd_boot_mark_fb_va(void)
{
	extern uint64_t physmap_base, physmap_max;

	if (pd_boot_mark_base == 0) {
		return 0;
	}

	uint64_t cr3 = get_cr3_raw();

	if (pd_boot_mark_physmap && cr3 == pd_boot_mark_physmap_cr3) {
		if (pd_boot_mark_base < (physmap_max - physmap_base)) {
			return (uintptr_t)PHYSMAP_PTOV(pd_boot_mark_base);
		}
		if (pd_boot_mark_base >= (4ULL << 30) && ((pd_boot_mark_base >> 30) & 0x1ff) >= 4) {
			return (uintptr_t)(KERNEL_BASE + (pd_boot_mark_base & ((512ULL << 30) - 1)));
		}
		return 0;
	}
	if (cr3 == pd_boot_mark_boot_cr3) {

		return (uintptr_t)pd_boot_mark_base;
	}

	return 0;
}

void
pd_boot_mark(uint8_t code)
{
	pd_boot_mark_band((uint32_t)PD_BAND_FOR_CODE(code));
}

void
pd_boot_mark_band(uint32_t band)
{
	uint32_t y0, x, y, colour;
	uintptr_t base;

	if (band == PD_BAND_NONE || pd_boot_mark_base == 0) {
		return;
	}
	y0 = band * 16;
	if (y0 + 16 > pd_boot_mark_height) {
		return;
	}
	colour = (uint32_t)PD_BAND_COLOUR(band);

	base = pd_boot_mark_fb_va();
	if (base == 0) {
		return;
	}

	for (y = y0; y < y0 + 16; y++) {
		volatile uint32_t *row =
		    (volatile uint32_t *)(base + (uintptr_t)y * pd_boot_mark_rowbytes);
		for (x = 0; x < pd_boot_mark_width; x++) {
			row[x] = colour;
		}
	}
	pd_boot_mark_hold();
}

void
pd_boot_mark_tick(uint32_t band)
{
	static uint32_t ticks[64];
	uint32_t n, x0, x1, x, y;
	uintptr_t base;

	if (band >= 64 || pd_boot_mark_base == 0 || band * 16 + 16 > pd_boot_mark_height) {
		return;
	}
	base = pd_boot_mark_fb_va();
	if (base == 0) {
		return;
	}
	n = ticks[band]++ % 32;
	x0 = n * pd_boot_mark_width / 32;
	x1 = (n + 1) * pd_boot_mark_width / 32 - 2;
	for (y = band * 16 + 2; y < band * 16 + 14; y++) {
		volatile uint32_t *row = (volatile uint32_t *)(base + (uintptr_t)y * pd_boot_mark_rowbytes);
		for (x = x0; x < x1; x++) {
			row[x] = (n & 1) ? 0xffffffffu : 0xff20c0ffu;
		}
	}
}

void
pd_boot_mark_stop(void)
{
	pd_boot_mark_base = 0;
}

void
pd_boot_mark_trap(uint32_t vector)
{
	pd_boot_mark_nohold = 1;
	pd_boot_mark(BOOT_TRAP_HLT);
	for (uint32_t i = 0; i <= vector && i < 32; i++) {
		pd_boot_mark_tick(PD_BAND_TRAP_VECTOR);
	}
}
