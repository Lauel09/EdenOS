/*
 * PCIe ECAM enumeration probe stub kernel (lane A7).
 * Entered by BOOTAA64.EFI with x0 = boot_args phys (BOOT-CONTRACT §3).
 * Finds the pci DT node (loader-published "reg" ECAM pair, BOOT-CONTRACT
 * u64-pair cell convention); when the loader publishes none, tries the
 * QEMU virt ECAM candidates below and reports the raw IDs each returns
 * (Docs/arm64/A7.md §1), scans
 * ECAM config space (bus/dev/fn, BARs sized then restored), prints every
 * function on PL011, flags AHCI class 0x010601, then brings the AHCI
 * port up (ABAR map, COMRESET, IDENTIFY, LBA0 read via DMA) and parks
 * in wfi.  A7b markers: RAVYNOS-AHCI-IDENTIFY64 / -SECTOR064 / -PROBE-OK64.
 * All MMIO through plain single-register ldr/str asm (HVF ISV rule,
 * Docs/arm64/A2c.md). The firmware identity map does not cover ECAM, so
 * map_device_range() installs Device blocks in TTBR0 before the scan.
 * Read-mostly: BAR sizing writes all-ones then restores the original
 * value immediately.
 *
 * Build: zig cc -target aarch64-macos -nostdlib -ffreestanding -Wl,-e,_start -O1 \
 *          -o KERNEL pci_ecam_probe_arm64.c
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

#define PL011_BASE 0x09000000ULL
#define PL011_DR_OFF 0x00ULL
#define PL011_FR_OFF 0x18ULL
/* QEMU virt ECAM candidates (hw/arm/virt.c virt_set_memmap/
 * virt_set_high_memmap; sizes confirmed in the QEMU 11.1.3 binary).
 * With highmem=on and <=255 GiB RAM the floating high region starts at
 * 1 GiB + LEGACY_RAMLIMIT_BYTES(255 GiB) = 256 GiB, then the 64 MiB high
 * GICR and 1 MiB CXL regions, each rounded to its own size, are placed
 * before the 256 MiB ECAM: ROUND_UP(0x4004100000, 0x10000000) =
 * 0x4010000000 (256 buses). 0x3f000000 is the low base_memmap entry,
 * used only when the high region does not fit the host PA space. */
#define ECAM_CAND_HIGH 0x4010000000ULL
#define ECAM_CAND_LOW  0x3f000000ULL
#define ECAM_HIGH_SIZE 0x10000000ULL
#define ECAM_LOW_SIZE  0x01000000ULL

static inline u32 mmio_rd32(u64 addr)
{
    u32 v;
    __asm__ volatile ("ldr %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline void mmio_wr32(u64 addr, u32 v)
{
    __asm__ volatile ("str %w1, [%0]" :: "r"(addr), "r"(v) : "memory");
}
static inline u64 mmio_rd64(u64 addr)
{
    u64 v;
    __asm__ volatile ("ldr %0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}

static void putc_(char c)
{
    while (mmio_rd32(PL011_BASE + PL011_FR_OFF) & (1u << 5)) { }
    mmio_wr32(PL011_BASE + PL011_DR_OFF, (u32)(unsigned char)c);
}
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void puthex(u64 v)
{
    char buf[19];
    int i = 17;
    buf[0] = '0'; buf[1] = 'x'; buf[18] = 0;
    for (; i >= 2; i--) {
        unsigned d = (unsigned)(v & 0xfULL);
        buf[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v >>= 4;
    }
    puts_(buf);
}
static void putdec(u64 v)
{
    char buf[24];
    int i = 22;
    buf[23] = 0;
    if (v == 0) { puts_("0"); return; }
    while (v) { buf[i--] = (char)('0' + (v % 10)); v /= 10; }
    puts_(buf + i + 1);
}
static void park(void)
{
    __asm__ volatile ("msr daifset, #0xf" ::: "memory");
    for (;;) { __asm__ volatile ("wfi"); }
}
static u32 rd32(u64 base, u64 off) { return mmio_rd32(base + off); }
static void wr32(u64 base, u64 off, u32 v) { mmio_wr32(base + off, v); }
static u64 rd64(u64 base, u64 off) { return mmio_rd64(base + off); }
static u64 get64(const u8 *p) /* DT values are 4-aligned u64 pairs */
{
    return (u64)*(const u32 *)p | ((u64)*(const u32 *)(p + 4) << 32);
}

/* --- Apple DT walk: capture pci node windows + interrupt-map (A7 ask) --- */
static u64 g_ecam_base, g_ecam_size, g_mmio32_base, g_mmio32_size;
static u64 g_mmio64_base, g_mmio64_size, g_pio_base, g_pio_size;
static int g_dt_pci_found;
#define PCIMAP_MAX 32
static u64 g_pcimap[PCIMAP_MAX][5]; /* bus, dev, fn, pin, intid */
static u32 g_pcimap_n;

static int prop_is(const char *pn, const char *want)
{
    u32 i = 0;
    while (want[i] && pn[i] == want[i]) i++;
    return want[i] == 0 && pn[i] == 0;
}

static const u8 *dt_walk(const u8 *p, const u8 *end, int depth)
{
    u32 nprops = *(const u32 *)p, nchild = *(const u32 *)(p + 4);
    const u8 *q = p + 8;
    char name[32];
    u32 i, k;
    name[0] = 0;
    for (i = 0; i < nprops && q + 36 <= end; i++) {
        const char *pn = (const char *)q;
        u32 len = *(const u32 *)(q + 32);
        const u8 *val = q + 36;
        if (!name[0] && prop_is(pn, "name")) {
            for (k = 0; k < 31 && k < len && val[k]; k++) name[k] = (char)val[k];
            name[k < 31 ? k : 31] = 0;
        }
        q = val + ((len + 3) & ~3u);
    }
    puts_("DTNODE depth="); putdec(depth);
    puts_(" name="); puts_(name[0] ? name : "(root)"); putc_('\n');
    if (prop_is(name, "pci")) {
        const u8 *r = p + 8;
        g_dt_pci_found = 1;
        for (i = 0; i < nprops && r + 36 <= end; i++) {
            const char *pn = (const char *)r;
            u32 len = *(const u32 *)(r + 32);
            const u8 *val = r + 36;
            if (prop_is(pn, "reg") && len >= 16) {
                g_ecam_base = get64(val); g_ecam_size = get64(val + 8);
            } else if (prop_is(pn, "mmio32-reg") && len >= 16) {
                g_mmio32_base = get64(val); g_mmio32_size = get64(val + 8);
            } else if (prop_is(pn, "mmio64-reg") && len >= 16) {
                g_mmio64_base = get64(val); g_mmio64_size = get64(val + 8);
            } else if (prop_is(pn, "pio-reg") && len >= 16) {
                g_pio_base = get64(val); g_pio_size = get64(val + 8);
            } else if (prop_is(pn, "interrupt-map") && len >= 40) {
                u32 n = len / 40, j;
                if (n > PCIMAP_MAX) n = PCIMAP_MAX;
                for (j = 0; j < n; j++)
                    for (k = 0; k < 5; k++)
                        g_pcimap[g_pcimap_n][k] = get64(val + j * 40 + k * 8);
                g_pcimap_n = n;
            }
            r = val + ((len + 3) & ~3u);
        }
    }
    if (depth < 4) {
        for (i = 0; i < nchild && q < end; i++)
            q = dt_walk(q, end, depth + 1);
    }
    return q;
}

/* --- ECAM stage-1 mapping ---
 * The probe runs on the firmware's identity map, which does not cover the
 * PCIe ECAM window (A7 round 1: translation fault on the first config
 * read).  Walk TTBR0_EL1, create missing levels from a static arena and
 * install 2 MiB Device blocks for [base, base+size).  The MAIR index is
 * one whose attribute byte is Device (high nibble 0). */
static u64 g_pt_arena[16 * 512] __attribute__((aligned(4096)));
static u32 g_pt_used;

#define MRS64(v, reg) __asm__ volatile ("mrs %0, " reg : "=r"(v))
#define MSR64(reg, v) __asm__ volatile ("msr " reg ", %0" :: "r"(v) : "memory")

/* Freestanding: zig cc emits calls to bzero/memset for zeroing loops even
 * with -nostdlib; the probe is flat-loaded with no dyld, so a stub would
 * branch to its link-time address (A7 round 3: instruction abort at
 * 0x100004890 from the bzero stub).  Volatile stores keep these from
 * being turned back into calls. */
void bzero(void *p, unsigned long n)
{
    volatile unsigned char *q = (volatile unsigned char *)p;
    while (n--) *q++ = 0;
}
void *memset(void *p, int c, unsigned long n)
{
    volatile unsigned char *q = (volatile unsigned char *)p;
    while (n--) *q++ = (unsigned char)c;
    return p;
}

static int map_device_range(u64 base, u64 size)
{
    u64 tcr, ttbr, mair, sctlr, va, end;
    u64 *tbl;
    u32 t0sz, lev, i, attr_idx = 0xffffffffu;
    u32 n_new = 0, n_fill = 0, n_have = 0;

    MRS64(tcr, "tcr_el1");
    MRS64(ttbr, "ttbr0_el1");
    MRS64(mair, "mair_el1");
    MRS64(sctlr, "sctlr_el1");
    puts_("PCIPROBE mmu t0sz="); putdec((u32)(tcr & 0x3fu));
    puts_(" ttbr0="); puthex(ttbr & 0x0000fffffffff000ULL); putc_('\n');
    if (!(sctlr & 1u)) return 1;             /* MMU off: identity access */
    if (((tcr >> 14) & 3u) != 0) { puts_("MAP FAIL not 4K granule\n"); return 0; }
    t0sz = (u32)(tcr & 0x3fu);               /* VA bits = 64 - t0sz */
    lev = t0sz <= 24 ? 0 : (t0sz <= 33 ? 1 : 2);
    if ((base + size) >> (64 - t0sz)) { puts_("MAP FAIL va beyond t0sz\n"); return 0; }
    for (i = 0; i < 8; i++)
        if (((mair >> (8 * i)) & 0xf0u) == 0) { attr_idx = i; break; }
    if (attr_idx == 0xffffffffu) { puts_("MAP FAIL no device MAIR\n"); return 0; }

    tbl = (u64 *)(ttbr & 0x0000fffffffff000ULL);
    va = base & ~0x1fffffULL;
    end = (base + size + 0x1fffffULL) & ~0x1fffffULL;
    for (; va < end; va += 0x200000ULL) {
        u64 *t = tbl;
        u32 l;
        for (l = lev; l < 2; l++) {
            u32 idx = (u32)((va >> (12 + 9 * (3 - l))) & 0x1ffu);
            u64 e = t[idx];
            if (!(e & 1u)) {
                u64 *nt;
                if (g_pt_used >= 4) { puts_("MAP FAIL arena\n"); return 0; }
                nt = &g_pt_arena[g_pt_used++ * 512];
                for (i = 0; i < 512; i++) nt[i] = 0;
                t[idx] = ((u64)(unsigned long)nt) | 3u;
                e = t[idx];
                n_new++;
            }
            if ((e & 3u) == 1u) { t = 0; n_have++; break; }  /* block already maps it */
            t = (u64 *)(e & 0x0000fffffffff000ULL);
        }
        if (t) {
            /* Fill the L2 entry: a block when invalid, or every invalid
             * 4 KiB page when a table already exists (never replace a
             * table pointer: it may map unrelated neighbours). */
            u32 idx2 = (u32)((va >> 21) & 0x1ffu);
            u64 e = t[idx2];
            if (!(e & 1u)) {
                t[idx2] = va | 1u | ((u64)attr_idx << 2)
                    | (1ULL << 10) | (1ULL << 53) | (1ULL << 54);
                n_fill++;
            } else if ((e & 3u) == 3u) {
                u64 *l3 = (u64 *)(e & 0x0000fffffffff000ULL);
                u32 j;
                for (j = 0; j < 512; j++) {
                    u64 pa = va + ((u64)j << 12);
                    if (!(l3[j] & 1u)) {
                        l3[j] = pa | 1u | ((u64)attr_idx << 2)
                            | (1ULL << 10) | (1ULL << 53) | (1ULL << 54);
                        n_fill++;
                    }
                }
            } else {
                n_have++;
            }
        }
    }
    __asm__ volatile ("dsb sy; tlbi vmalle1; dsb sy; isb" ::: "memory");
    puts_("PCIPROBE mmu lev="); putdec(lev);
    puts_(" mair_idx="); putdec(attr_idx);
    puts_(" new_tables="); putdec(n_new);
    puts_(" blocks_filled="); putdec(n_fill);
    puts_(" already="); putdec(n_have); putc_('\n');
    return 1;
}

/* asm entry: x0 = boot_args phys -> probe_main(x0) */
__asm__ (
    ".text\n"
    ".globl _start\n"
    "_start:\n"
    " mov x19, x0\n"
    " mov x0, x19\n"
    " b _probe_main\n"
);

/* --- ECAM scan --- */
static u64 g_ecam, g_ecam_size;
static u32 cfg_rd32(u32 bus, u32 dev, u32 fn, u32 reg)
{
    return mmio_rd32(g_ecam + ((u64)bus << 20) + ((u64)dev << 15) +
                     ((u64)fn << 12) + reg);
}
static void cfg_wr32(u32 bus, u32 dev, u32 fn, u32 reg, u32 v)
{
    mmio_wr32(g_ecam + ((u64)bus << 20) + ((u64)dev << 15) +
              ((u64)fn << 12) + reg, v);
}

static u64 bar_size(u32 bus, u32 dev, u32 fn, u32 reg, u32 *rawlo)
{
    u32 orig = cfg_rd32(bus, dev, fn, reg);
    u32 mask;
    *rawlo = orig;
    if (orig == 0) return 0;
    cfg_wr32(bus, dev, fn, reg, 0xffffffffu);
    mask = cfg_rd32(bus, dev, fn, reg);
    cfg_wr32(bus, dev, fn, reg, orig);
    if (orig & 1u) { /* I/O space */
        u32 m = mask & ~3u;
        return m ? (u64)(~m + 1u) : 0;
    }
    if ((orig & 6u) == 4u) { /* 64-bit: size via hi BAR too */
        u32 oh = cfg_rd32(bus, dev, fn, reg + 4);
        u32 mh;
        cfg_wr32(bus, dev, fn, reg, 0xffffffffu);
        cfg_wr32(bus, dev, fn, reg + 4, 0xffffffffu);
        mh = cfg_rd32(bus, dev, fn, reg + 4);
        cfg_wr32(bus, dev, fn, reg, orig);
        cfg_wr32(bus, dev, fn, reg + 4, oh);
        {
            u64 m = ((u64)mh << 32) | (mask & ~0xfu);
            return m ? (~m + 1) : 0;
        }
    }
    {
        u32 m = mask & ~0xfu;
        return m ? (u64)(~m + 1u) : 0;
    }
}

/* --- AHCI functional test (A7b): bring up port 0, IDENTIFY, read LBA0 ---
 * Proves ECAM config writes, BAR5 MMIO (plain ldr/str) and PCIe DMA under
 * HVF before the real kernel exists. Mirrors RavynAHCIPort's sequence
 * (Docs/arm64/A7.md §3): GHC.AE, COMRESET, rebase CLB/FB to a static DMA
 * arena (identity-mapped, so virt==phys), slot-0 FIS/PRDT, poll CI.
 * QEMU virt DMA is coherent; dsb sy still brackets the CI doorbell. */
static u8 g_dma[0x22000] __attribute__((aligned(4096)));
static u64 g_ahci_bus, g_ahci_dev, g_ahci_fn, g_ahci_abar;
static int g_ahci_ident_ok, g_ahci_sector0_ok;

static void spin_(u32 n) { volatile u32 i; for (i = 0; i < n; i++) { } }
static u32 abar_rd(u32 off) { return mmio_rd32(g_ahci_abar + off); }
static void abar_wr(u32 off, u32 v) { mmio_wr32(g_ahci_abar + off, v); }
static u32 port_rd(u32 p, u32 reg) { return abar_rd(0x100 + p * 0x80 + reg); }
static void port_wr(u32 p, u32 reg, u32 v) { abar_wr(0x100 + p * 0x80 + reg, v); }

static int ahci_cmd(u32 port, u8 cmd, u64 lba, u32 sectors, u32 bytes)
{
    u64 phys = (u64)(unsigned long)g_dma; /* identity-mapped probe */
    u8 *clb = g_dma;                      /* slot headers        */
    u8 *ct = g_dma + 0x800;               /* command table slot0 */
    u8 *prd = ct + 128;                   /* PRDT after CFIS+ACMD+rsvd */
    u8 *dma = g_dma + 0x1000;
    u32 i, spins;
    for (i = 0; i < 32; i++) clb[i] = 0;
    for (i = 0; i < 256; i++) ct[i] = 0;
    for (i = 0; i < bytes; i++) dma[i] = 0;
    /* Packed AHCICmdHeader (AHCI.h): cfl_flags@0 u16, prdtl@2 u16,
     * prdbc@4, ctba@8, ctbau@12.  Round 1 (cycle122) wrote prdtl@4 /
     * ctba@16 (unpacked guess): HBA read CTBA=0, command never ran. */
    *(u16 *)(clb + 0) = 5;                /* CFL=5 dwords, read */
    *(u16 *)(clb + 2) = 1;                /* PRDTL */
    *(u32 *)(clb + 8) = (u32)(phys + 0x800);
    *(u32 *)(clb + 12) = (u32)((phys + 0x800) >> 32);
    /* Packed PRD: dba@0, dbau@4, rsvd@8, dbc@12. */
    *(u32 *)(prd + 0) = (u32)(phys + 0x1000);
    *(u32 *)(prd + 4) = (u32)((phys + 0x1000) >> 32);
    *(u32 *)(prd + 12) = (bytes - 1) | (1u << 31);
    /* FIS_H2D_C is bit 7 (AHCI.h), not pmport=1: ct[1]=0x80. */
    ct[0] = 0x27; ct[1] = 0x80; ct[2] = cmd; ct[7] = 0x40;
    ct[4] = (u8)lba; ct[5] = (u8)(lba >> 8); ct[6] = (u8)(lba >> 16);
    ct[8] = (u8)(lba >> 24); ct[9] = (u8)(lba >> 32); ct[10] = (u8)(lba >> 40);
    ct[12] = (u8)sectors; ct[13] = (u8)(sectors >> 8);
    puts_("AHCIPROBE pre-ci cmd="); puthex(port_rd(port, 0x18));
    puts_(" tfd="); puthex(port_rd(port, 0x20));
    puts_(" ci="); puthex(port_rd(port, 0x38)); putc_('\n');
    port_wr(port, 0x10, 0xffffffffu);     /* PxIS clear */
    port_wr(port, 0x30, 0xffffffffu);     /* PxSERR clear */
    __asm__ volatile ("dsb sy" ::: "memory");
    port_wr(port, 0x38, 1u);              /* PxCI slot 0 */
    for (spins = 0; spins < 20000000u; spins++) {
        u32 is = port_rd(port, 0x10);
        if (is & (1u << 30)) { puts_("AHCIPROBE TFES is="); puthex(is); putc_('\n'); return 0; }
        if ((port_rd(port, 0x38) & 1u) == 0) {
            __asm__ volatile ("dsb sy" ::: "memory");
            return 1;
        }
    }
    puts_("AHCIPROBE timeout CI="); puthex(port_rd(port, 0x38)); putc_('\n');
    return 0;
}

static void ahci_probe(void)
{
    u32 bus = (u32)g_ahci_bus, dev = (u32)g_ahci_dev, fn = (u32)g_ahci_fn;
    u32 raw, cmd, cap, pi, ghc, p, ssts, sctl, sig, tfd, i;
    u64 phys = (u64)(unsigned long)g_dma;
    u16 *w;
    raw = cfg_rd32(bus, dev, fn, 0x24);   /* BAR5 = ABAR */
    puts_("AHCIPROBE bar5raw="); puthex(raw); putc_('\n');
    if ((raw & ~0xfu) == 0) {
        u64 base = g_mmio32_base ? g_mmio32_base : 0x10000000ULL;
        cfg_wr32(bus, dev, fn, 0x24, (u32)base);
        raw = cfg_rd32(bus, dev, fn, 0x24);
        puts_("AHCIPROBE bar5 assigned="); puthex(raw); putc_('\n');
    }
    if (raw & 1u) { puts_("AHCIPROBE FAIL bar5 is I/O space\n"); return; }
    cmd = cfg_rd32(bus, dev, fn, 0x04);
    cfg_wr32(bus, dev, fn, 0x04, cmd | 0x6u);  /* MEM + bus-master */
    g_ahci_abar = raw & ~0xfu;
    if (!map_device_range(g_ahci_abar, 0x10000)) { puts_("AHCIPROBE FAIL abar map\n"); return; }
    ghc = abar_rd(0x04);
    if (!(ghc & (1u << 31))) abar_wr(0x04, ghc | (1u << 31));
    cap = abar_rd(0x00); pi = abar_rd(0x0c);
    puts_("AHCIPROBE abar="); puthex(g_ahci_abar);
    puts_(" cap="); puthex(cap); puts_(" pi="); puthex(pi); putc_('\n');
    p = 32;
    for (i = 0; i < 32; i++) {
        if (!(pi & (1u << i))) continue;
        ssts = port_rd(i, 0x28);
        if ((ssts & 0xfu) == 3) { p = i; break; }
        if (p == 32) p = i; /* remember first implemented as fallback */
    }
    if (p == 32) { puts_("AHCIPROBE FAIL no implemented port\n"); return; }
    /* Kernel order (RavynAHCIPort rebasePort + resetPort): stop engine,
     * set CLB/FB, clear IS/SERR, start FRE|ST, THEN COMRESET.  Round 1
     * did COMRESET first with the engine never started: TFD stuck at
     * 0x7f (BSY set) and IDENTIFY never completed. */
    for (i = 0; i < 0x22000u; i++) g_dma[i] = 0;
    cmd = port_rd(p, 0x18);
    port_wr(p, 0x18, cmd & ~(1u << 0));   /* ST off */
    for (i = 0; i < 20000000u; i++) if ((port_rd(p, 0x18) & (1u << 15)) == 0) break;
    cmd = port_rd(p, 0x18);
    port_wr(p, 0x18, cmd & ~(1u << 4));   /* FRE off */
    for (i = 0; i < 20000000u; i++) if ((port_rd(p, 0x18) & (1u << 14)) == 0) break;
    port_wr(p, 0x00, (u32)phys); port_wr(p, 0x04, (u32)(phys >> 32));
    port_wr(p, 0x08, (u32)(phys + 0x400)); port_wr(p, 0x0c, (u32)((phys + 0x400) >> 32));
    port_wr(p, 0x10, 0xffffffffu); port_wr(p, 0x30, 0xffffffffu); port_wr(p, 0x14, 0u);
    cmd = port_rd(p, 0x18);
    port_wr(p, 0x18, cmd | (1u << 4));    /* FRE */
    port_wr(p, 0x18, cmd | (1u << 4) | 1u); /* ST */
    sctl = port_rd(p, 0x2c);
    port_wr(p, 0x2c, (sctl & ~0xfu) | 1u);
    spin_(5000000);
    port_wr(p, 0x2c, (sctl & ~0xfu) | 0u);
    for (i = 0; i < 20000000u; i++) {
        ssts = port_rd(p, 0x28);
        if ((ssts & 0xfu) == 3 && ((ssts >> 8) & 0xfu) == 1) break;
    }
    sig = port_rd(p, 0x24);
    for (i = 0; i < 20000000u; i++) { tfd = port_rd(p, 0x20); if (!(tfd & 0x80u)) break; }
    puts_("AHCIPROBE port="); putdec(p);
    puts_(" ssts="); puthex(ssts); puts_(" sig="); puthex(sig);
    puts_(" tfd="); puthex(tfd); putc_('\n');
    if (!ahci_cmd(p, 0xec, 0, 1, 512)) { puts_("AHCIPROBE FAIL identify\n"); return; }
    w = (u16 *)(g_dma + 0x1000);
    puts_("AHCIPROBE ident w0="); puthex(w[0]);
    puts_(" w83="); puthex(w[83]);
    puts_(" sec28="); putdec((u64)w[60] | ((u64)w[61] << 16));
    puts_(" sec48="); putdec((u64)w[100] | ((u64)w[101] << 16) |
                              (((u64)w[102] | ((u64)w[103] << 16)) << 32));
    putc_('\n');
    puts_("AHCIPROBE model=");
    for (i = 27; i < 47; i++) { putc_((char)(w[i] >> 8)); putc_((char)(w[i] & 0xff)); }
    putc_('\n');
    g_ahci_ident_ok = (w[0] != 0 && w[0] != 0xffffu);
    if (!ahci_cmd(p, 0x25, 0, 1, 512)) { puts_("AHCIPROBE FAIL read lba0\n"); return; }
    {
        u8 *s0 = g_dma + 0x1000;
        puts_("AHCIPROBE sector0 sig=");
        puthex((u32)s0[510] | ((u32)s0[511] << 8));
        puts_(" part0type="); puthex(s0[446 + 4]);
        puts_(" part0lba="); putdec((u64)s0[446 + 8] | ((u64)s0[446 + 9] << 8) |
                                    ((u64)s0[446 + 10] << 16) | ((u64)s0[446 + 11] << 24));
        putc_('\n');
        g_ahci_sector0_ok = (s0[510] == 0x55 && s0[511] == 0xaa);
    }
}

void probe_main(u64 boot_args_phys)
{
    u32 buses, bus, dev, fn, found = 0, ahci = 0, host_ok = 0;
    puts_("PCIPROBE start\n");
    if (!boot_args_phys) { puts_("PCIPROBE FAIL boot_args=0\n"); park(); }
    {
        u64 dt_phys = rd64(boot_args_phys, 96);
        u32 dt_len = rd32(boot_args_phys, 104);
        puts_("PCIPROBE boot_args dt_phys="); puthex(dt_phys);
        puts_(" dt_len="); putdec(dt_len); putc_('\n');
        if (dt_phys && dt_len)
            dt_walk((const u8 *)(u64)dt_phys, (const u8 *)(u64)(dt_phys + dt_len), 0);
    }
    /* Mapping-path check against fixed PL011 PrimeCell IDs: if these are
     * wrong, an all-zero ECAM read says nothing about the ECAM base. */
    if (map_device_range(PL011_BASE, 0x1000)) {
        puts_("PCIPROBE mmiocheck uart_id=");
        puthex(mmio_rd32(PL011_BASE + 0xfe0));
        puthex(mmio_rd32(PL011_BASE + 0xfe4));
        puthex(mmio_rd32(PL011_BASE + 0xfe8));
        puthex(mmio_rd32(PL011_BASE + 0xfec));
        putc_('\n');
    }
    {
        u64 cand[2], dt_sz = g_ecam_size;
        u32 ncand = 0, ci;
        g_ecam = 0; g_ecam_size = 0;
        if (g_dt_pci_found && g_ecam_base) {
            cand[ncand++] = g_ecam_base;
        } else {
            cand[ncand++] = ECAM_CAND_HIGH;
            cand[ncand++] = ECAM_CAND_LOW;
        }
        for (ci = 0; ci < ncand; ci++) {
            u32 id0, id1, id2;
            if (!map_device_range(cand[ci], 0x200000)) continue;
            id0 = mmio_rd32(cand[ci]);
            id1 = mmio_rd32(cand[ci] + 0x8000);
            id2 = mmio_rd32(cand[ci] + 0x10000);
            puts_("PCIPROBE cand="); puthex(cand[ci]);
            puts_(" id0="); puthex(id0);
            puts_(" id1="); puthex(id1);
            puts_(" id2="); puthex(id2);
            puts_(" class0="); puthex(mmio_rd32(cand[ci] + 0x08));
            putc_('\n');
            if (!g_ecam && id0 != 0 && (id0 & 0xffffu) != 0xffffu) {
                g_ecam = cand[ci];
                if (g_dt_pci_found && dt_sz) g_ecam_size = dt_sz;
                else g_ecam_size = (cand[ci] == ECAM_CAND_LOW) ? ECAM_LOW_SIZE : ECAM_HIGH_SIZE;
            }
        }
        if (!g_ecam) {
            puts_("PCIPROBE functions=0 ahci=0 host_ok=0\n");
            puts_("RAVYNOS-PCIE-PROBE-FAIL64\n");
            puts_("PCIPROBE-DONE64\n");
            park();
        }
    }
    buses = (u32)(g_ecam_size >> 20);
    if (buses == 0 || buses > 256) buses = 256;
    puts_("PCIPROBE ecam="); puthex(g_ecam);
    puts_(" buses="); putdec(buses);
    puts_(" dt_pci="); putdec(g_dt_pci_found ? 1 : 0);
    puts_(" mmio32="); puthex(g_mmio32_base); puts_("+"); puthex(g_mmio32_size);
    puts_(" mmio64="); puthex(g_mmio64_base); puts_("+"); puthex(g_mmio64_size);
    puts_(" pio="); puthex(g_pio_base); puts_("+"); puthex(g_pio_size);
    putc_('\n');
    if (!map_device_range(g_ecam, (u64)buses << 20)) {
        puts_("PCIPROBE FAIL ecam mapping\n"); park();
    }
    puts_("PCIPROBE mmu ecam mapped\n");
    puts_("PCIPROBE id0="); puthex(cfg_rd32(0, 0, 0, 0));
    puts_(" id1="); puthex(cfg_rd32(0, 1, 0, 0));
    puts_(" id_bus1="); puthex(cfg_rd32(1, 0, 0, 0));
    putc_('\n');
    {
        u32 i;
        for (i = 0; i < g_pcimap_n; i++) {
            puts_("PCIMAP bus="); putdec(g_pcimap[i][0]);
            puts_(" dev="); putdec(g_pcimap[i][1]);
            puts_(" fn="); putdec(g_pcimap[i][2]);
            puts_(" pin="); putdec(g_pcimap[i][3]);
            puts_(" intid="); putdec(g_pcimap[i][4]); putc_('\n');
        }
    }
    for (bus = 0; bus < buses; bus++) {
        for (dev = 0; dev < 32; dev++) {
            u32 id0 = cfg_rd32(bus, dev, 0, 0x00);
            u32 hdr8, maxfn, f;
            if ((id0 & 0xffffu) == 0xffffu) continue;
            hdr8 = cfg_rd32(bus, dev, 0, 0x0c);
            maxfn = (hdr8 & (1u << 23)) ? 8 : 1; /* multifunction bit7 of header byte */
            for (f = 0; f < maxfn; f++) {
                u32 id = f ? cfg_rd32(bus, dev, f, 0x00) : id0;
                u32 r08, r0c, r2c, r3c, hdrtype, nbars, b;
                if ((id & 0xffffu) == 0xffffu) continue;
                if (id == 0) continue; /* unassigned window reads 0 */
                r08 = cfg_rd32(bus, dev, f, 0x08);
                r0c = cfg_rd32(bus, dev, f, 0x0c);
                r2c = cfg_rd32(bus, dev, f, 0x2c);
                r3c = cfg_rd32(bus, dev, f, 0x3c);
                hdrtype = (r0c >> 16) & 0xffu;
                found++;
                if (bus == 0 && dev == 0 && f == 0) host_ok = 1;
                if (((r08 >> 8) & 0xffffffu) == 0x010601u) {
                    ahci = 1;
                    g_ahci_bus = bus; g_ahci_dev = dev; g_ahci_fn = f;
                }
                puts_("PCIFUNC bus="); putdec(bus);
                puts_(" dev="); putdec(dev);
                puts_(" fn="); putdec(f);
                puts_(" vendor="); puthex(id & 0xffffu);
                puts_(" device="); puthex(id >> 16);
                puts_(" rev="); puthex(r08 & 0xffu);
                puts_(" class="); puthex((r08 >> 8) & 0xffffffu);
                puts_(" subsys="); puthex(r2c & 0xffffu); puthex(r2c >> 16);
                puts_(" hdr="); putdec(hdrtype);
                puts_(" intpin="); putdec((r3c >> 8) & 0xffu);
                puts_(" intline="); putdec(r3c & 0xffu);
                puts_(" cmd="); puthex(cfg_rd32(bus, dev, f, 0x04) & 0xffffu);
                putc_('\n');
                nbars = (hdrtype & 0x7fu) == 1 ? 2 : 6;
                for (b = 0; b < nbars; b++) {
                    u32 raw;
                    u64 sz = bar_size(bus, dev, f, 0x10 + b * 4, &raw);
                    if ((raw & 6u) == 4u && b + 1 < nbars) b++; /* 64-bit pair consumed */
                    puts_("PCIBAR bus="); putdec(bus);
                    puts_(" dev="); putdec(dev);
                    puts_(" fn="); putdec(f);
                    puts_(" bar="); putdec(b);
                    puts_(" raw="); puthex(raw);
                    puts_(" size="); puthex(sz); putc_('\n');
                }
                if ((hdrtype & 0x7fu) == 1) {
                    puts_("PCIBRIDGE bus="); putdec(bus);
                    puts_(" dev="); putdec(dev);
                    puts_(" fn="); putdec(f);
                    puts_(" primary="); putdec(cfg_rd32(bus, dev, f, 0x18) & 0xffu);
                    puts_(" secondary="); putdec((cfg_rd32(bus, dev, f, 0x18) >> 8) & 0xffu);
                    puts_(" subordinate="); putdec((cfg_rd32(bus, dev, f, 0x18) >> 16) & 0xffu);
                    putc_('\n');
                }
            }
        }
    }
    puts_("PCIPROBE functions="); putdec(found);
    puts_(" ahci="); putdec(ahci);
    puts_(" host_ok="); putdec(host_ok); putc_('\n');
    if (ahci) puts_("PCIPROBE AHCI-FOUND64\n");
    if (ahci) ahci_probe();
    if (g_ahci_ident_ok) puts_("RAVYNOS-AHCI-IDENTIFY64\n");
    if (g_ahci_sector0_ok) puts_("RAVYNOS-AHCI-SECTOR064\n");
    if (g_ahci_ident_ok && g_ahci_sector0_ok) puts_("RAVYNOS-AHCI-PROBE-OK64\n");
    puts_(host_ok ? "RAVYNOS-PCIE-PROBE-OK64\n" : "RAVYNOS-PCIE-PROBE-FAIL64\n");
    puts_("PCIPROBE-DONE64\n");
    park();
}
