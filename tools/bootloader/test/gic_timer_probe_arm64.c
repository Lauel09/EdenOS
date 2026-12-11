/*
 * GICv3 + generic-timer probe stub kernel (lane A2b).
 * Entered by BOOTAA64.EFI with x0 = boot_args phys (BOOT-CONTRACT §3).
 * Parses the loader-built Apple DT from boot_args->deviceTreeP, maps
 * GICD/GICR from the interrupt-controller reg property, initializes
 * the GICv3 distributor/redistributor/CPU interface (ICC_*_EL1),
 * programs CNTP (EL1 physical timer) deadlines, and reports each
 * acknowledged interrupt (intid + taken vector) on PL011.
 * All waits are bounded by CNTPCT_EL0 deadlines; ends parked in wfi.
 *
 * Build: zig cc -target aarch64-macos -nostdlib -Wl,-e,_start \
 *          -o KERNEL gic_timer_probe_arm64.c
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int s32;

#define PL011_BASE 0x09000000ULL
#define PL011_DR_OFF 0x00ULL
#define PL011_FR_OFF 0x18ULL

/*
 * Plain single-register ldr/str only for every MMIO access: HVF
 * aborts (assert(isv)) on MMIO forms with ISV=0 — pair, writeback,
 * SIMD, scaled/merged — which the compiler emitted for volatile
 * dereferences in the ICENABLER/IGROUPR loops (str w10,[x9],#4).
 * See Docs/arm64/A2c.md; disassembly proof in out/arm64-A2c/.
 */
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
/* Bounded PL011 spinlock (lane A2d SMP): secondary CPUs print too.
 * Bounded so an exception taken while locked cannot deadlock the
 * sync handler (it falls back to unlocked prints). */
static volatile u32 g_uart_lock;
static void uart_lock(void)
{
    u64 addr = (u64)&g_uart_lock;
    __asm__ volatile (
        "mov w9, #1\n"
        "mov w10, #60000\n"
        "2: ldaxr w11, [%0]\n"
        " cbnz w11, 3f\n"
        " stlxr w12, w9, [%0]\n"
        " cbz w12, 4f\n"
        "3: sub w10, w10, #1\n"
        " cbnz w10, 2b\n"
        "4:\n"
        :: "r"(addr) : "x9", "x10", "x11", "x12", "memory");
}
static void uart_unlock(void)
{
    u32 z = 0;
    __asm__ volatile ("stlr %w1, [%0]" :: "r"((u64)&g_uart_lock), "r"(z) : "memory");
}
static void puts_(const char *s) { uart_lock(); while (*s) putc_(*s++); uart_unlock(); }
/* Lane A2e round 11: lock-free print for secondary CPUs (their first
 * locked puts_ faults today — suspect ldaxr/stlxr path with MMU off;
 * boot CPU prints use puts_ field diagnostics via pc-> fields). */
static void sputs_(const char *s) { while (*s) putc_(*s++); }
static void shex_(u64 v) /* lock-free puthex for secondaries */
{
    char buf[19];
    int i = 17;
    buf[0] = '0'; buf[1] = 'x'; buf[18] = 0;
    for (; i >= 2; i--) {
        unsigned d = (unsigned)(v & 0xfULL);
        buf[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v >>= 4;
    }
    sputs_(buf);
}
static void sdec_(u64 v) /* lock-free putdec for handler context */
{
    char buf[24];
    int i = 22;
    buf[23] = 0;
    if (v == 0) { sputs_("0"); return; }
    while (v) { buf[i--] = (char)('0' + (v % 10)); v /= 10; }
    sputs_(buf + i + 1);
}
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

/* --- sysregister helpers --- */
#define MRS64(var, regname) do { u64 _v; __asm__ volatile("mrs %0, " regname : "=r"(_v)); var = _v; } while (0)
#define MSR64(regname, val) __asm__ volatile("msr " regname ", %0" :: "r"((u64)(val)) : "memory")

static inline u32 rd32(u64 base, u64 off) { return mmio_rd32(base + off); }
static inline void wr32(u64 base, u64 off, u32 v) { mmio_wr32(base + off, v); }
static inline u64 rd64(u64 base, u64 off) { return mmio_rd64(base + off); }

/* GIC offsets (GICv3 spec): distributor */
#define GICD_CTLR       0x0000
#define GICD_TYPER      0x0004
#define GICD_IGROUPR    0x0080
#define GICD_ISENABLER  0x0100
#define GICD_ICENABLER  0x0180
#define GICD_IPRIORITYR 0x0400
/* redistributor: RD frame at +0, SGI frame at +0x10000 (lane A2e:
 * SGI/PPI regs are SGI-frame-relative — IGROUPR0=0x10080 etc.) */
#define GICR_CTLR       0x0000
#define GICR_TYPER      0x0008
#define GICR_WAKER      0x0014
#define GICR_IGROUPR0   0x10080
#define GICR_ISENABLER0 0x10100
#define GICR_ICENABLER0 0x10180
#define GICR_ISPENDR0   0x10200
#define GICR_IPRIORITYR 0x10400

static u64 g_gicd, g_gicr;
static u32 g_timer_ppi = 30, g_uart_irq = 33;
static volatile u64 g_irq_cnt, g_fiq_cnt;
static volatile u64 g_ack_cnt, g_last_iar; /* lane A2e handler diagnostics */
static volatile u32 g_last_intid, g_last_vec_fiq;
static u64 g_cntfrq;
/* Lane A2d SMP state */
static volatile u64 g_sgi_cnt;
static u64 g_cpu_mpidrs[8];
static u32 g_ncpu_dt;
static u8 g_psci_smc;          /* DT psci method: 0=hvc, 1=smc */
static u32 g_gicr_frames_n = 1;
static u64 g_boot_mpidr;
static u32 g_reply_variant;

static void park(void)
{
    __asm__ volatile ("msr daifset, #0xf" ::: "memory");
    for (;;) { __asm__ volatile ("wfi"); }
}

/* Called from asm vector handlers with x0 = is_fiq. Acks via ICC.
 * Lane A2e round 12: ALL prints here are lock-free (sputs_/shex_/
 * sdec_). Handler context on a secondary CPU (MMU off at PSCI entry)
 * faults in uart_lock's ldaxr — cycle127 evidence: secondaries reach
 * stage 8 lock-free but the first timer IRQ storms in probe_ack's
 * locked puts_, nesting sync handlers until the stack walks away.
 * Handler prints must also never spin on a lock the interrupted
 * context may hold. */
void probe_ack(u64 is_fiq)
{
    u64 iar;
    g_ack_cnt++; /* first: proves handler entry even if IAR path hangs */
    sputs_("GICPROBE irq enter fiq="); sdec_(is_fiq);
    sputs_(" ack="); sdec_(g_ack_cnt); putc_('\n');
    MRS64(iar, "ICC_IAR1_EL1");
    g_last_iar = iar;
    sputs_("GICPROBE irq iar=0x"); shex_(iar); putc_('\n');
    u32 intid = (u32)(iar & 0xffffffULL);
    g_last_intid = intid;
    g_last_vec_fiq = (u32)is_fiq;
    if (is_fiq) g_fiq_cnt++; else g_irq_cnt++;
    if (intid <= 15) g_sgi_cnt++;
    if (intid == g_timer_ppi) {
        /* Quench: mask timer until main reprograms the deadline. */
        MSR64("CNTP_CTL_EL0", 0);
    }
    if (intid == 27) MSR64("CNTV_CTL_EL0", 0); /* quiesce virt timer too */
    if (intid != 1023) { /* not spurious */
        MSR64("ICC_EOIR1_EL1", (u64)intid);
        __asm__ volatile ("isb" ::: "memory");
        MSR64("ICC_DIR_EL1", (u64)intid);
        __asm__ volatile ("isb" ::: "memory");
    }
    sputs_("GICPROBE irq exit intid="); sdec_(intid); putc_('\n');
}

static volatile u64 g_sync_cnt;
/* Lane A2e round 11: first-fault capture (boot CPU prints these after
 * a secondary fails to come online; set before any print attempt). */
/* Lane A2e round 13: PER-CPU capture indexed by MPIDR Aff0. Round 12's
 * single global capture + lock-free sync lines from 3 CPUs interleaved
 * into unreadable shards, and its "GICPROBE FAIL sync storm" line made
 * A2b-gic-probe.sh fast-exit (grep FAIL) before boot printed ticks.
 * During the SMP phase probe_sync now only captures (no prints, no
 * park until a per-CPU storm >512); boot prints per-CPU first-fault
 * data on its own locked lines. */
static volatile u64 g_first_esr, g_first_far, g_first_elr;
static volatile u64 g_cpu_sync_cnt[8];
static volatile u64 g_cpu_first_esr[8], g_cpu_first_far[8], g_cpu_first_elr[8];
static volatile u64 g_smp_phase;
void probe_sync(u64 esr, u64 far, u64 elr)
{
    u64 mpidr, idx;
    MRS64(mpidr, "MPIDR_EL1");
    idx = (mpidr & 0xffULL) & 7ULL;
    if (g_cpu_sync_cnt[idx] == 0) {
        g_cpu_first_esr[idx] = esr; g_cpu_first_far[idx] = far; g_cpu_first_elr[idx] = elr;
    }
    g_cpu_sync_cnt[idx]++;
    if (g_sync_cnt == 0) { g_first_esr = esr; g_first_far = far; g_first_elr = elr; }
    g_sync_cnt++;
    if (g_smp_phase) {
        if (g_cpu_sync_cnt[idx] > 512) {
            sputs_("GICPROBE syncstorm-park cpu="); sdec_(idx);
            sputs_(" cnt="); sdec_(g_cpu_sync_cnt[idx]); putc_('\n');
            park();
        }
        return;
    }
    /* Lane A2e round 10: print elr for the first few syncs (identifies
     * the first faulting instruction in a storm, e.g. a secondary CPU);
     * suppress the line afterwards so a storm cannot flood the serial
     * and mask the boot CPU's own progress lines. */
    if (g_sync_cnt <= 8) {
        sputs_("GICPROBE sync esr=0x"); shex_(esr);
        sputs_(" far=0x"); shex_(far);
        sputs_(" elr=0x"); shex_(elr);
        sputs_(" cnt="); sdec_(g_sync_cnt); putc_('\n');
    }
}

/* --- Apple DT walk (pexpert device_tree.h node/property layout) --- */
static const u8 *dt_walk(const u8 *p, const u8 *end, int depth,
                         u64 *gicd, u64 *gicd_sz, u64 *gicr, u64 *gicr_sz,
                         u32 *timer_irqs, u32 *uart_irq)
{
    u32 nprops = *(const u32 *)p, nchild = *(const u32 *)(p + 4);
    const u8 *q = p + 8;
    char name[32];
    name[0] = 0;
    for (u32 i = 0; i < nprops; i++) {
        const char *pn = (const char *)q;
        u32 len = *(const u32 *)(q + 32);
        const u8 *val = q + 36;
        if (pn[0] && !name[0]) {
            /* first "name" property of this node */
            int isname = (pn[0]=='n'&&pn[1]=='a'&&pn[2]=='m'&&pn[3]=='e'&&pn[4]==0);
            if (isname) { u32 k; for (k = 0; k < 31 && val[k]; k++) name[k] = (char)val[k]; name[k] = 0; }
        }
        if (name[0] && depth >= 0) {
            int is_ic = (name[0]=='i');
            (void)is_ic;
        }
        if (pn[0]=='r'&&pn[1]=='e'&&pn[2]=='g'&&pn[3]==0 && len >= 16) {
            /* decide by node name below via second pass marker */
        }
        (void)val; (void)len;
        q = val + ((len + 3) & ~3u);
    }
    /* second pass: apply reg/interrupts by node name */
    {
        const u8 *r = p + 8;
        for (u32 i = 0; i < nprops; i++) {
            const char *pn = (const char *)r;
            u32 len = *(const u32 *)(r + 32);
            const u8 *val = r + 36;
            int is_reg = (pn[0]=='r'&&pn[1]=='e'&&pn[2]=='g'&&pn[3]==0);
            /* lane A2e round 13: EXACT "interrupts" match. The loader
             * now also publishes "interrupt-parent" (=1) on uart0/timer
             * (A1d DT fix, cycle138); a 4-char prefix match let
             * interrupt-parent overwrite interrupts (cycle153: parsed
             * ppi=1 -> PPI30 never enabled -> IAR=1023, TVAL lost). */
            int is_int = (pn[0]=='i'&&pn[1]=='n'&&pn[2]=='t'&&pn[3]=='e'&&pn[4]=='r'&&pn[5]=='r'&&pn[6]=='u'&&pn[7]=='p'&&pn[8]=='t'&&pn[9]=='s'&&pn[10]==0);
            int is_meth = (pn[0]=='m'&&pn[1]=='e'&&pn[2]=='t'&&pn[3]=='h');
            if (is_reg && name[0]=='i' && name[1]=='n' && len >= 32) {
                /* u32-pair reads: DT values are only 4-aligned; avoid
                 * any aligned u64 access assumption (lane A2d). */
                *gicd = (u64)*(const u32 *)(val) | ((u64)*(const u32 *)(val + 4) << 32);
                *gicd_sz = (u64)*(const u32 *)(val + 8) | ((u64)*(const u32 *)(val + 12) << 32);
                *gicr = (u64)*(const u32 *)(val + 16) | ((u64)*(const u32 *)(val + 20) << 32);
                *gicr_sz = (u64)*(const u32 *)(val + 24) | ((u64)*(const u32 *)(val + 28) << 32);
            } else if (is_reg && name[0]=='c' && name[1]=='p' && name[2]=='u' && name[3]==0 && len >= 8) {
                if (g_ncpu_dt < 8)
                    g_cpu_mpidrs[g_ncpu_dt++] = (u64)*(const u32 *)(val) | ((u64)*(const u32 *)(val + 4) << 32);
            } else if (is_meth && name[0]=='p' && name[1]=='s' && len >= 1) {
                if (val[0] == 's') g_psci_smc = 1;
            } else if (is_int && name[0]=='t' && name[1]=='i' && len >= 4) {
                const u32 *v = (const u32 *)val;
                timer_irqs[0] = v[0];
            } else if (is_int && name[0]=='u' && name[1]=='a' && len >= 4) {
                *uart_irq = *(const u32 *)val;
            }
            r = val + ((len + 3) & ~3u);
        }
    }
    /* Lane A2d diagnostic: proves in-guest which nodes the walk reaches
     * (guest printed gicr_sz default while host sim parses 0x20000). */
    puts_("DTNODE depth="); putdec(depth);
    puts_(" name="); puts_(name[0] ? name : "(root)"); putc_('\n');
    if (depth < 4) {
        for (u32 c = 0; c < nchild && q < end; c++)
            q = dt_walk(q, end, depth + 1, gicd, gicd_sz, gicr, gicr_sz, timer_irqs, uart_irq);
    }
    return q;
}

/* asm entry: x0 = boot_args phys -> probe_main(x0) */
__asm__ (
    ".text\n"
    ".globl _start\n"
    "_start:\n"
    /* No SPSel write: SP_EL1 cannot be named at EL1 (mrs/msr UNDEF,
     * cycle20/27), so flipping SPSel without owning the target bank
     * crashes on the first push. Both vector quadrants (SP0/SPx) are
     * implemented, so run on the bank firmware selected. */
    " b _probe_main\n"
);

/* Vector table (2 KiB aligned, 16 entries of 128 bytes each:
 * 0x000 sync SP0, 0x080 irq SP0, 0x100 fiq SP0, 0x180 serr SP0,
 * 0x200 sync SPx, 0x280 irq SPx, 0x2c0 fiq SPx, 0x300 serr SPx,
 * 0x400.. lower EL AArch64, 0x600.. lower EL AArch32).
 * Lane A2e round 9: rounds <=8 used .fill 60 after the IRQ/FIQ branch
 * (64-byte entries), shifting every later slot down by 64 bytes, so an
 * IRQ from EL1h (SPx) landed on the 0x280 `b hang` slot: silent hang,
 * no beacon, exactly the round 5-8 freeze. Every entry is 128 bytes. */
__asm__ (
    ".text\n"
    ".align 11\n"
    ".globl _vector_table\n"
    "_vector_table:\n"
    " b sync_handler\n .fill 124,1,0\n"        /* 0x000 sync SP0 */
    " b irq_handler\n .fill 124,1,0\n"         /* 0x080 irq SP0 */
    " b fiq_handler\n .fill 124,1,0\n"         /* 0x100 fiq SP0 */
    " b serror_handler\n .fill 124,1,0\n"      /* 0x180 serr SP0 */
    " b sync_handler\n .fill 124,1,0\n"        /* 0x200 sync SPx */
    " b irq_handler\n .fill 124,1,0\n"         /* 0x280 irq SPx */
    " b fiq_handler\n .fill 124,1,0\n"         /* 0x2c0 fiq SPx */
    " b serror_handler\n .fill 124,1,0\n"      /* 0x300 serr SPx */
    " b sync_handler\n .fill 124,1,0\n"        /* 0x400 sync lower64 */
    " b irq_handler\n .fill 124,1,0\n"         /* 0x480 irq lower64 */
    " b fiq_handler\n .fill 124,1,0\n"         /* 0x4c0 fiq lower64 */
    " b serror_handler\n .fill 124,1,0\n"      /* 0x500 serr lower64 */
    " b sync_handler\n .fill 124,1,0\n"        /* 0x600 sync lower32 */
    " b irq_handler\n .fill 124,1,0\n"         /* 0x680 irq lower32 */
    " b fiq_handler\n .fill 124,1,0\n"         /* 0x700 fiq lower32 */
    " b serror_handler\n .fill 124,1,0\n"      /* 0x780 serr lower32 */
    ".align 2\n"
    "sync_handler:\n"
    /* lane A2e round 7: UART beacon before anything else (after saving
     * x9/x10 on the stack) so vector entry is proven even if the rest
     * of the handler hangs. 'S' = sync, 'I' = irq, 'F' = fiq. */
    " stp x9, x10, [sp, #-16]!\n"
    " movz w9, #0x0900, lsl #16\n"
    " mov w10, #0x53\n"
    " strb w10, [x9]\n"
    " ldp x9, x10, [sp], #16\n"
    /* full caller-saved save: C helpers clobber x2-x18/x30 (cycle18 freeze) */
    " sub sp, sp, #176\n"
    " stp x0, x1, [sp, #0]\n stp x2, x3, [sp, #16]\n stp x4, x5, [sp, #32]\n"
    " stp x6, x7, [sp, #48]\n stp x8, x9, [sp, #64]\n stp x10, x11, [sp, #80]\n"
    " stp x12, x13, [sp, #96]\n stp x14, x15, [sp, #112]\n"
    " str x16, [sp, #128]\n str x17, [sp, #136]\n str x18, [sp, #144]\n"
    " str x29, [sp, #152]\n str x30, [sp, #160]\n"
    " mrs x2, ELR_EL1\n add x2, x2, #4\n msr ELR_EL1, x2\n"
    " mrs x0, ESR_EL1\n mrs x1, FAR_EL1\n bl _probe_sync\n"
    " movz w9, #0x0900, lsl #16\n mov w10, #0x78\n strb w10, [x9]\n"
    " ldr x16, [sp, #128]\n ldr x17, [sp, #136]\n ldr x18, [sp, #144]\n"
    " ldr x29, [sp, #152]\n ldr x30, [sp, #160]\n"
    " ldp x0, x1, [sp, #0]\n ldp x2, x3, [sp, #16]\n ldp x4, x5, [sp, #32]\n"
    " ldp x6, x7, [sp, #48]\n ldp x8, x9, [sp, #64]\n ldp x10, x11, [sp, #80]\n"
    " ldp x12, x13, [sp, #96]\n ldp x14, x15, [sp, #112]\n"
    " add sp, sp, #176\n eret\n"
    ".align 2\n"
    "serror_handler:\n"
    " movz w9, #0x0900, lsl #16\n"
    " mov w10, #0x45\n"        /* 'E' */
    " strb w10, [x9]\n"
    "1: wfi\n b 1b\n"
    ".align 2\n"
    "hang:\n"
    " movz w9, #0x0900, lsl #16\n"
    " mov w10, #0x48\n"        /* 'H' */
    " strb w10, [x9]\n"
    "1: wfi\n b 1b\n"
    ".align 2\n"
    "irq_handler:\n"
    " stp x9, x10, [sp, #-16]!\n"
    " movz w9, #0x0900, lsl #16\n"
    " mov w10, #0x49\n"
    " strb w10, [x9]\n"
    " ldp x9, x10, [sp], #16\n"
    " sub sp, sp, #176\n"
    " stp x0, x1, [sp, #0]\n stp x2, x3, [sp, #16]\n stp x4, x5, [sp, #32]\n"
    " stp x6, x7, [sp, #48]\n stp x8, x9, [sp, #64]\n stp x10, x11, [sp, #80]\n"
    " stp x12, x13, [sp, #96]\n stp x14, x15, [sp, #112]\n"
    " str x16, [sp, #128]\n str x17, [sp, #136]\n str x18, [sp, #144]\n"
    " str x29, [sp, #152]\n str x30, [sp, #160]\n"
    " mov x0, #0\n bl _probe_ack\n"
    " movz w9, #0x0900, lsl #16\n mov w10, #0x78\n strb w10, [x9]\n"
    " ldr x16, [sp, #128]\n ldr x17, [sp, #136]\n ldr x18, [sp, #144]\n"
    " ldr x29, [sp, #152]\n ldr x30, [sp, #160]\n"
    " ldp x0, x1, [sp, #0]\n ldp x2, x3, [sp, #16]\n ldp x4, x5, [sp, #32]\n"
    " ldp x6, x7, [sp, #48]\n ldp x8, x9, [sp, #64]\n ldp x10, x11, [sp, #80]\n"
    " ldp x12, x13, [sp, #96]\n ldp x14, x15, [sp, #112]\n"
    " add sp, sp, #176\n eret\n"
    ".align 2\n"
    "fiq_handler:\n"
    " stp x9, x10, [sp, #-16]!\n"
    " movz w9, #0x0900, lsl #16\n"
    " mov w10, #0x46\n"
    " strb w10, [x9]\n"
    " ldp x9, x10, [sp], #16\n"
    " sub sp, sp, #176\n"
    " stp x0, x1, [sp, #0]\n stp x2, x3, [sp, #16]\n stp x4, x5, [sp, #32]\n"
    " stp x6, x7, [sp, #48]\n stp x8, x9, [sp, #64]\n stp x10, x11, [sp, #80]\n"
    " stp x12, x13, [sp, #96]\n stp x14, x15, [sp, #112]\n"
    " str x16, [sp, #128]\n str x17, [sp, #136]\n str x18, [sp, #144]\n"
    " str x29, [sp, #152]\n str x30, [sp, #160]\n"
    " mov x0, #1\n bl _probe_ack\n"
    " movz w9, #0x0900, lsl #16\n mov w10, #0x78\n strb w10, [x9]\n"
    " ldr x16, [sp, #128]\n ldr x17, [sp, #136]\n ldr x18, [sp, #144]\n"
    " ldr x29, [sp, #152]\n ldr x30, [sp, #160]\n"
    " ldp x0, x1, [sp, #0]\n ldp x2, x3, [sp, #16]\n ldp x4, x5, [sp, #32]\n"
    " ldp x6, x7, [sp, #48]\n ldp x8, x9, [sp, #64]\n ldp x10, x11, [sp, #80]\n"
    " ldp x12, x13, [sp, #96]\n ldp x14, x15, [sp, #112]\n"
    " add sp, sp, #176\n eret\n"
);
extern const char vector_table;

extern const char secondary_entry;

/* --- lane A2d SMP: PSCI CPU_ON secondaries + SGI ping-pong --- */
struct percpu_probe {
    volatile u64 online;
    volatile u64 ticks;
    volatile u64 pings_seen;
    volatile u64 reply_sent;
    volatile u64 mpidr;
    volatile u64 el; /* round 11: CurrentEL stored lock-free at entry */
    volatile u64 stage; /* round 13: last beacon stage reached (4..9) */
    u8 pad[8]; /* header is 64 bytes; stack behind it (entry asm) */
    u8 stack[16384];
};
static struct percpu_probe g_percpu[7] __attribute__((aligned(16)));
_Static_assert(sizeof(struct percpu_probe) == 64 + 16384, "percpu layout");
_Static_assert(__builtin_offsetof(struct percpu_probe, stack) == 64, "stack off");

/* ICC_SGI1R_EL1 encodings under test (GICv3 spec fields: TargetList
 * [15:0] (bit N targets Aff0=N), Aff1 [23:16], INTID [27:24],
 * Aff2 [39:32], IRM [40], Aff3 [55:48]).
 * v0 = spec with Aff3 from MPIDR, v1 = spec Aff3=0 (QEMU GIC affinity
 * may be machine-assigned while guest MPIDR Aff3 reads host 0x80
 * under HVF -cpu host; GICR_TYPER here shows frame affinities 0..N),
 * v2 = legacy A2c/proto encoding. The pingpong result in serial shows
 * which variant QEMU/HVF actually routes. Lane A2e round 8: round 7
 * had TargetList at [19:16] and Aff3 at [47:40] (wrong fields), so no
 * variant could ever match a redistributor (all ack_cnt=0). */
static u64 sgi_encode(u64 target_mpidr, u32 variant)
{
    if (variant == 2)
        return ((target_mpidr & 0xffffffULL) << 24) | ((target_mpidr & 0xffULL) << 16);
    u64 v = (1ULL << (target_mpidr & 0xfULL)) |          /* TargetList [15:0] */
            (((target_mpidr >> 8) & 0xffULL) << 16) |    /* Aff1 [23:16] */
            (((target_mpidr >> 16) & 0xffULL) << 32);    /* Aff2 [39:32] */
    if (variant == 0) v |= ((target_mpidr >> 24) & 0xffULL) << 48; /* Aff3 */
    return v;
}

static u64 psci_do(u64 fn, u64 a1, u64 a2, u64 a3)
{
    /* Pinned registers: "r" constraints may alias an input with x0 that
     * an earlier mov already overwrote (lane A2e). */
    register u64 r0 __asm__("x0") = fn;
    register u64 r1 __asm__("x1") = a1;
    register u64 r2 __asm__("x2") = a2;
    register u64 r3 __asm__("x3") = a3;
    if (g_psci_smc)
        __asm__ volatile ("smc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3) : "memory");
    else
        __asm__ volatile ("hvc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3) : "memory");
    return r0;
}

/* Secondary entry (PSCI CPU_ON target; x0 = context = percpu struct ptr).
 * Runs at PA under identity/no-MMU entry state; adrp stays correct. */
__asm__ (
    ".text\n"
    ".globl _secondary_entry\n"
    ".align 2\n"
    "_secondary_entry:\n"
    " mov x19, x0\n"
    /* lane A2e round 14 (cycle154): PSCI entry has CPACR_EL1.FPEN=0;
     * the compiler vectorized shex_ to NEON (dup/ushl at ELR
     * 0x50002ed4) -> EC=0x07 FP trap on every handler/secondary print,
     * ELR+4 skip then corrupts the rest. Enable FP/SIMD first. */
    " mrs x10, CPACR_EL1\n"
    " orr x10, x10, #(3 << 20)\n"
    " msr CPACR_EL1, x10\n"
    " isb\n"
    /* round 10 stage beacons (register-only, no stack): '2' entry,
     * '3' stack set. secondary_main adds '4'..'8'. */
    " movz w9, #0x0900, lsl #16\n mov w10, #0x32\n strb w10, [x9]\n"
    /* SPSel first: add sp writes the ACTIVE stack; handlers need SPx. */
    " mrs x10, SPSel\n"
    " cbnz x10, 1f\n"
    " msr SPSel, #1\n"
    "1: mov x9, #16448\n"
    " add sp, x0, x9\n"
    " movz w9, #0x0900, lsl #16\n mov w10, #0x33\n strb w10, [x9]\n"
    " mov x0, x19\n"
    " b _secondary_main\n"
);

/* Link VM base (0x100000000) != runtime phys base (0x50000000): adrp-relative
 * accesses are position-independent, but absolute values (VBAR, PSCI
 * entry/context) are GOT-loaded link addresses and need runtime phys.
 * Bias = boot_args physBase - virtBase (BOOT-CONTRACT SS3/SS4), set by
 * probe_main before vector install (lane A2e; cycle18 freeze at first
 * delivered PPI30: VBAR pointed at unmapped VM address). Mach-O PIC
 * rejects ADR/ADRP relocations to symbols in inline asm, hence boot_args. */
static u64 g_load_bias;

void secondary_main(struct percpu_probe *pc)
{
    u64 mpidr, now;
    pc->stage = 4;
    putc_('4'); /* round 10: C entry reached (stack + prologue OK) */
    MRS64(mpidr, "MPIDR_EL1");
    pc->mpidr = mpidr;
    {
        u64 vt = (u64)(const u8 *)&vector_table + g_load_bias;
        MSR64("VBAR_EL1", vt);
        __asm__ volatile ("isb" ::: "memory");
    }
    pc->stage = 5;
    putc_('5'); /* VBAR installed */
    { u64 el; MRS64(el, "CurrentEL"); pc->el = (el >> 2) & 3; }
    MSR64("CNTP_CTL_EL0", 0);
    MSR64("CNTV_CTL_EL0", 0);
    MSR64("CNTP_CVAL_EL0", ~0ULL);
    MSR64("CNTV_CVAL_EL0", ~0ULL);
    __asm__ volatile ("isb" ::: "memory");
    pc->stage = 6;
    putc_('6'); /* timers quenched */
    for (u32 f = 0; f < g_gicr_frames_n; f++) {
        u64 fr = g_gicr + (u64)f * 0x20000ULL;
        u32 wk = rd32(fr, GICR_WAKER);
        wr32(fr, GICR_WAKER, wk & ~(1u << 1));
        u64 dl; MRS64(now, "CNTPCT_EL0"); dl = now + g_cntfrq / 10;
        for (;;) {
            if (!(rd32(fr, GICR_WAKER) & (1u << 2))) break;
            MRS64(now, "CNTPCT_EL0");
            if (now >= dl) break;
        }
        wr32(fr, GICR_IGROUPR0, 0xffffu | (1u << g_timer_ppi));
        wr32(fr, GICR_ISENABLER0, (1u << g_timer_ppi) | 0xffffu);
    }
    pc->stage = 7;
    putc_('7'); /* GICR frames programmed */
    MSR64("ICC_SRE_EL1", 1);
    __asm__ volatile ("isb" ::: "memory");
    MSR64("ICC_CTLR_EL1", 0);
    MSR64("ICC_PMR_EL1", 0xff);
    MSR64("ICC_BPR1_EL1", 0);
    MSR64("ICC_IGRPEN0_EL1", 0);
    MSR64("ICC_IGRPEN1_EL1", 1);
    __asm__ volatile ("isb" ::: "memory");
    pc->stage = 8;
    putc_('8'); /* ICC init done */
    pc->stage = 9; /* online loop */
    pc->online = 1;
    __asm__ volatile ("dsb sy" ::: "memory");
    sputs_("GICPROBE cpu online mpidr=0x"); shex_(mpidr); putc_('\n');
    __asm__ volatile ("msr daifclr, #0x3" ::: "memory");
    u64 seen_irq = g_irq_cnt, seen_sgi = g_sgi_cnt;
    u32 armed = 0;
    for (;;) {
        if (!armed) {
            MSR64("CNTP_CTL_EL0", 0);
            MRS64(now, "CNTPCT_EL0");
            MSR64("CNTP_CVAL_EL0", now + g_cntfrq / 10);
            MSR64("CNTP_CTL_EL0", 1);
            armed = 1;
        }
        if (g_sgi_cnt != seen_sgi) {
            seen_sgi = g_sgi_cnt;
            pc->pings_seen++;
            if (!pc->reply_sent) {
                MSR64("ICC_SGI1R_EL1", sgi_encode(g_boot_mpidr, g_reply_variant));
                __asm__ volatile ("isb" ::: "memory");
                pc->reply_sent = 1;
                __asm__ volatile ("dsb sy" ::: "memory");
            }
        }
        if (g_irq_cnt != seen_irq) {
            seen_irq = g_irq_cnt;
            pc->ticks++;
            armed = 0;
        }
        __asm__ volatile ("wfi" ::: "memory");
    }
}

static u64 now_ticks(void) { u64 v; MRS64(v, "CNTPCT_EL0"); return v; }

static int smp_phase(u64 boot_mpidr)
{
    g_boot_mpidr = boot_mpidr;
    puts_("GICPROBE psci method="); puts_(g_psci_smc ? "smc" : "hvc"); putc_('\n');
    u64 ver = psci_do(0x84000000ULL, 0, 0, 0); /* PSCI_VERSION */
    puts_("GICPROBE psci version=0x"); puthex(ver); putc_('\n');
    if (ver == 0x84000000ULL) {
        puts_("GICPROBE psci conduit skipped/trapped (no EL2 PSCI?)\n");
        return 0;
    }
    /* PSCI_FEATURES is 0x8400000A (PSCI 1.0+); rounds <=9 used
     * 0x84000001 (CPU_SUSPEND) and got -2. */
    u64 feat = psci_do(0x8400000AULL, 0xC4000003ULL, 0, 0); /* PSCI_FEATURES(CPU_ON) */
    puts_("GICPROBE psci features_cpuon=0x"); puthex(feat); putc_('\n');

    /* Lane A2e round 10 (cycle120 evidence): QEMU's PSCI matches
     * target_cpu against the MACHINE's per-CPU MPIDRs, which are plain
     * Aff0 0..N; DT reg values (boot MPIDR & ~0xff)|i return -2 under
     * HVF -cpu host because guest MPIDR Aff3 reads the host's 0x80.
     * Try plain Aff0 first, then DT values, then masked-boot shapes. */
    u64 cand[16]; u32 nc = 0;
    u32 plain_max = g_ncpu_dt ? g_ncpu_dt : 4;
    for (u64 i = 1; i < plain_max && i < 8; i++) {
        u32 dup = 0;
        for (u32 k = 0; k < nc; k++) if (cand[k] == i) dup = 1;
        if (!dup && nc < 16) cand[nc++] = i;
    }
    for (u32 i = 1; i < g_ncpu_dt; i++) {
        u64 a = g_cpu_mpidrs[i]; u32 dup = 0;
        for (u32 k = 0; k < nc; k++) if (cand[k] == a) dup = 1;
        if (!dup && nc < 16) cand[nc++] = a;
    }
    for (u64 i = 1; i < 8; i++) {
        u64 a = (boot_mpidr & ~0xffULL) | i; u32 dup = 0;
        for (u32 k = 0; k < nc; k++) if (cand[k] == a) dup = 1;
        if (!dup && nc < 16) cand[nc++] = a;
    }
    u64 bias = g_load_bias;
    u64 entry = (u64)(const u8 *)&secondary_entry + bias;
    puts_("GICPROBE smp entry=0x"); puthex(entry);
    puts_(" candidates="); putdec(nc); putc_('\n');
    /* Lane A2e round 11: reset first-fault capture for the SMP phase
     * (the SVC self-test used cnt=1 earlier) and serialize bring-up:
     * wait for each started secondary to reach online before trying
     * the next candidate, so one faulting CPU cannot garble the
     * diagnostics of the others (cycle124: 3 storming secondaries). */
    /* round 13: per-CPU sync capture reset; handler prints off during
     * SMP phase (boot prints captures on its own locked lines). */
    g_smp_phase = 1;
    g_sync_cnt = 0; g_first_esr = g_first_far = g_first_elr = 0;
    for (u32 ci = 0; ci < 8; ci++) {
        g_cpu_sync_cnt[ci] = 0;
        g_cpu_first_esr[ci] = g_cpu_first_far[ci] = g_cpu_first_elr[ci] = 0;
    }
    u64 started_aff[7]; u32 nstarted = 0;
    u32 expected = g_ncpu_dt ? g_ncpu_dt - 1 : 0;
    for (u32 k = 0; k < nc && nstarted < 7; k++) {
        /* context = &g_percpu[n]: adrp-runtime address in this build
         * (disasm-verified: adrp+add+madd, no GOT) so NO bias — unlike
         * entry (GOT-link, +bias). _secondary_entry derives sp from it. */
        u64 ret = psci_do(0xC4000003ULL, (u32)cand[k], entry,
                          (u64)&g_percpu[nstarted]); /* PSCI_CPU_ON */
        puts_("GICPROBE psci cpu_on aff=0x"); puthex(cand[k]);
        puts_(" ret=0x"); puthex(ret);
        { s32 sr = (s32)(u32)ret;
          puts_(" s32="); if (sr < 0) putc_('-');
          putdec(sr < 0 ? (u64)(-(long long)sr) : (u64)sr); putc_('\n'); }
        if ((s32)(u32)ret == 0) {
            u32 idx = nstarted;
            started_aff[nstarted++] = cand[k];
            u64 dl = now_ticks() + 2 * g_cntfrq;
            while (!g_percpu[idx].online && now_ticks() < dl) { }
            puts_("GICPROBE smp cpu aff=0x"); puthex(cand[k]);
            puts_(" online="); putdec(g_percpu[idx].online ? 1 : 0);
            puts_(" el="); putdec(g_percpu[idx].el);
            puts_(" stage="); putdec(g_percpu[idx].stage);
            puts_(" mpidr=0x"); puthex(g_percpu[idx].mpidr);
            puts_(" sync_cnt="); putdec(g_sync_cnt);
            { u64 ci2 = (cand[k] & 0xffULL) & 7ULL;
              puts_(" cpu_sync="); putdec(g_cpu_sync_cnt[ci2]);
              puts_(" first_esr=0x"); puthex(g_cpu_first_esr[ci2]);
              puts_(" first_far=0x"); puthex(g_cpu_first_far[ci2]);
              puts_(" first_elr=0x"); puthex(g_cpu_first_elr[ci2]); }
            putc_('\n');
            if (!g_percpu[idx].online) {
                puts_("GICPROBE smp FAIL secondary fault first_esr=0x"); puthex(g_first_esr);
                puts_(" first_far=0x"); puthex(g_first_far);
                puts_(" first_elr=0x"); puthex(g_first_elr);
                puts_(" sync_cnt="); putdec(g_sync_cnt); putc_('\n');
                return 0; /* declared failure; boot prints DONE64, gate sees no SMP marker */
            }
            if (expected && nstarted >= expected) break;
        }
    }
    if (!nstarted) { puts_("GICPROBE smp none started\n"); return 0; }
    puts_("GICPROBE smp started="); putdec(nstarted); putc_('\n');

    /* round 13: ONE merged wait (was two sequential 2s waits; with the
     * round-12 handler FAIL line gone the gate no longer fast-exits,
     * but keep the serial flowing): poll online+ticks together. */
    u64 deadline = now_ticks() + 2 * g_cntfrq;
    u32 allonline = 0, allticks = 0;
    while (now_ticks() < deadline) {
        allonline = 1; allticks = 1;
        for (u32 i = 0; i < nstarted; i++) {
            if (!g_percpu[i].online) allonline = 0;
            if (g_percpu[i].ticks < 1) allticks = 0;
        }
        if (allonline && allticks) break;
    }
    for (u32 i = 0; i < nstarted; i++) {
        u64 ci2 = (started_aff[i] & 0xffULL) & 7ULL;
        puts_("GICPROBE smp cpu aff=0x"); puthex(started_aff[i]);
        puts_(" online="); putdec(g_percpu[i].online ? 1 : 0);
        puts_(" stage="); putdec(g_percpu[i].stage);
        puts_(" mpidr=0x"); puthex(g_percpu[i].mpidr);
        puts_(" ticks="); putdec(g_percpu[i].ticks);
        puts_(" cpu_sync="); putdec(g_cpu_sync_cnt[ci2]);
        puts_(" first_esr=0x"); puthex(g_cpu_first_esr[ci2]);
        puts_(" first_far=0x"); puthex(g_cpu_first_far[ci2]);
        puts_(" first_elr=0x"); puthex(g_cpu_first_elr[ci2]); putc_('\n');
    }
    if (!allonline || !allticks) {
        puts_("GICPROBE smp FAIL secondary online/ticks\n");
        return 0;
    }
    /* SGI ping-pong cpu0 -> first secondary -> cpu0. cpu0 CNTP is
     * quenched by now, so g_sgi_cnt changes are secondary receipts. */
    int ping_ok = 0; u32 win_var = 99;
    u64 prev_pings = g_percpu[0].pings_seen;
    for (u32 v = 0; v < 3 && !ping_ok; v++) {
        g_reply_variant = v;
        __asm__ volatile ("dsb sy" ::: "memory");
        u64 sgi = sgi_encode(started_aff[0], v);
        puts_("GICPROBE smp ping variant="); putdec(v);
        puts_(" sgi=0x"); puthex(sgi); putc_('\n');
        MSR64("ICC_SGI1R_EL1", sgi);
        __asm__ volatile ("isb" ::: "memory");
        u64 dl = now_ticks() + g_cntfrq / 2;
        while (now_ticks() < dl && g_percpu[0].pings_seen == prev_pings) { }
        if (g_percpu[0].pings_seen != prev_pings) { ping_ok = 1; win_var = v; }
        puts_("GICPROBE smp ping variant="); putdec(v);
        puts_(" ok="); putdec(ping_ok ? 1 : 0); putc_('\n');
        prev_pings = g_percpu[0].pings_seen;
        if (ping_ok) break;
    }
    int reply_ok = 0;
    if (ping_ok) {
        u64 dl = now_ticks() + g_cntfrq;
        while (now_ticks() < dl && !g_percpu[0].reply_sent) { }
        reply_ok = g_percpu[0].reply_sent != 0;
    }
    puts_("GICPROBE smp pingpong ok="); putdec((ping_ok && reply_ok) ? 1 : 0);
    puts_(" variant="); putdec(win_var);
    puts_(" pings="); putdec(g_percpu[0].pings_seen);
    puts_(" reply_sent="); putdec(g_percpu[0].reply_sent ? 1 : 0);
    puts_(" sgi_cnt="); putdec(g_sgi_cnt); putc_('\n');
    if (ping_ok && reply_ok) puts_("RAVYNOS-SMP-OK64\n");
    return (ping_ok && reply_ok) ? 1 : 0;
}

static int wait_count(volatile u64 *cnt, u64 target, u64 deadline)
{
    u64 now, last = 0; u64 same = 0;
    while (*cnt < target) {
        MRS64(now, "CNTPCT_EL0");
        if (now >= deadline) return 0;
        /* lane A2e round 7: a frozen counter would defeat the deadline
         * check and hang silently; bail out loudly instead. */
        if (now == last) {
            if (++same > 100000ULL) {
                puts_("GICPROBE wait-stuck cnt="); putdec(*cnt);
                puts_(" now=0x"); puthex(now);
                puts_(" deadline=0x"); puthex(deadline); putc_('\n');
                return 0;
            }
        } else { same = 0; last = now; }
    }
    return 1;
}

void probe_main(u64 boot_args_phys)
{
    u64 cur_el, mpidr, cntNow;
    MRS64(cur_el, "CurrentEL");
    MRS64(mpidr, "MPIDR_EL1");
    MRS64(g_cntfrq, "CNTFRQ_EL0");
    puts_("GICPROBE start64 EL=");
    putdec((cur_el >> 2) & 3);
    puts_(" mpidr=0x"); puthex(mpidr);
    puts_(" cntfrq="); putdec(g_cntfrq); putc_('\n');
    { /* lane A2e: stack-selection facts for the cycle18-20 IRQ freeze.
       * SP_EL1 is not readable at EL1 (cycle27 SMP4: mrs SP_EL1 UNDEF,
       * EC=0), so print only SPSel, the EL0 bank and the active SP. */
        u64 spsel, sp0;
        MRS64(spsel, "SPSel"); MRS64(sp0, "SP_EL0");
        puts_("GICPROBE spsel="); putdec(spsel & 1);
        puts_(" sp_el0=0x"); puthex(sp0);
        __asm__ volatile ("mov %0, sp" : "=r"(sp0));
        puts_(" sp_active=0x"); puthex(sp0); putc_('\n');
    }
    if (!boot_args_phys) { puts_("GICPROBE FAIL boot_args=0\n"); park(); }
    /* boot_args: virtBase @8, physBase @16 (BOOT-CONTRACT SS4) */
    g_load_bias = rd64(boot_args_phys, 16) - rd64(boot_args_phys, 8);
    /* install vectors before any MMIO writes so aborts are visible */
    {
        u64 vt = (u64)(const u8 *)&vector_table + g_load_bias;
        if (((cur_el >> 2) & 3) == 2) MSR64("VBAR_EL2", vt); else MSR64("VBAR_EL1", vt);
        __asm__ volatile ("isb" ::: "memory");
        puts_("GICPROBE vectors installed vt=0x"); puthex(vt);
        puts_(" bias=0x"); puthex(g_load_bias); putc_('\n');
    }
    /* Lane A2e round 9: SVC self-test proves the sync vector slot for
     * the bank firmware selected (EL1h SPx or SP0) without needing IRQ
     * delivery. sync_handler prints esr/far and advances ELR by 4. */
    {
        u64 before = g_sync_cnt;
        puts_("GICPROBE svc-selftest pre\n");
        __asm__ volatile ("svc #0x42" ::: "memory");
        puts_("GICPROBE svc-selftest sync_cnt="); putdec(g_sync_cnt);
        puts_(" before="); putdec(before);
        puts_(" ok="); putdec(g_sync_cnt == before + 1 ? 1 : 0); putc_('\n');
        if (g_sync_cnt == before + 1) puts_("RAVYNOS-VECTOR-SYNC-OK64\n");
    }
    /* Quiesce any EDK2-leftover CNTP/CNTV deadlines before GIC setup,
     * so no stale PPI27/30 is pending during distributor init. */
    MSR64("CNTP_CTL_EL0", 0);
    MSR64("CNTV_CTL_EL0", 0);
    MSR64("CNTP_CVAL_EL0", ~0ULL);
    MSR64("CNTV_CVAL_EL0", ~0ULL);
    __asm__ volatile ("isb" ::: "memory");
    puts_("GICPROBE timers quenched\n");

    /* boot_args: deviceTreeP @96 */
    u64 dt_phys = rd64(boot_args_phys, 96);
    u32 dt_len = rd32(boot_args_phys, 104);
    puts_("GICPROBE boot_args dt_phys=0x"); puthex(dt_phys);
    puts_(" dt_len="); putdec(dt_len);
    puts_(" root0=0x"); puthex(rd32(dt_phys, 0));
    puts_(" root1=0x"); puthex(rd32(dt_phys, 4)); putc_('\n');
    u64 gicd = 0x08000000ULL, gicd_sz = 0x10000, gicr = 0x080A0000ULL, gicr_sz = 0x10000;
    u32 timer_irqs[4] = {30, 27, 26, 29};
    u32 uart_irq = 33;
    dt_walk((const u8 *)(u64)dt_phys, (const u8 *)(u64)(dt_phys + dt_len),
            0, &gicd, &gicd_sz, &gicr, &gicr_sz, timer_irqs, &uart_irq);
    g_gicd = gicd; g_gicr = gicr; g_timer_ppi = timer_irqs[0]; g_uart_irq = uart_irq;
    /* round 13 guard: only architected timer PPIs are plausible; any
     * other parsed value (e.g. a future prop-ordering surprise) falls
     * back to the CNTP PPI the loader publishes first. */
    if (g_timer_ppi != 26 && g_timer_ppi != 27 && g_timer_ppi != 29 && g_timer_ppi != 30)
        g_timer_ppi = 30;
    if (g_uart_irq < 32) g_uart_irq = 33;
    puts_("GICPROBE dt gicd=0x"); puthex(gicd);
    puts_(" gicd_sz=0x"); puthex(gicd_sz);
    puts_(" gicr=0x"); puthex(gicr);
    puts_(" gicr_sz=0x"); puthex(gicr_sz);
    puts_(" timer_ppi="); putdec(g_timer_ppi);
    puts_(" uart_irq="); putdec(g_uart_irq); putc_('\n');

    u32 typer = rd32(g_gicd, GICD_TYPER);
    u32 lines = ((typer & 0x1f) + 1) * 32;
    puts_("GICPROBE gicd_typer=0x"); puthex(typer);
    puts_(" lines="); putdec(lines); putc_('\n');
    u64 gicr_typer0 = rd64(g_gicr, GICR_TYPER);
    puts_("GICPROBE gicr_typer0=0x"); puthex(gicr_typer0); putc_('\n');
    /* stride fact: next frame at +0x20000 — only read it when the DT
     * region actually covers a second frame (out-of-region MMIO reads
     * are a suspected HVF abort trigger, cycle1). */
    if (gicr_sz > 0x20000) {
        u64 gicr_typer_next = rd64(g_gicr + 0x20000, GICR_TYPER);
        puts_("GICPROBE gicr_typer_plus20000=0x"); puthex(gicr_typer_next); putc_('\n');
    }

    /* --- distributor init --- */
    wr32(g_gicd, GICD_CTLR, 0);
    puts_("GICPROBE gicd_ctlr0 done\n");
    for (u32 i = 32; i < lines; i += 32)
        wr32(g_gicd, GICD_ICENABLER + 4 * (i / 32), 0xffffffffu);
    puts_("GICPROBE icenabler done\n");
    for (u32 i = 0; i < lines; i += 32)
        wr32(g_gicd, GICD_IGROUPR + 4 * (i / 32), 0xffffffffu); /* all Group1 */
    puts_("GICPROBE igroupr done\n");
    puts_("GICPROBE icenabler/igroupr done\n");
    wr32(g_gicd, GICD_CTLR, (1u << 4) | (1u << 2) | (1u << 1)); /* ARE | EnableGrp1S | EnableGrp1NS (DS=1 merged group on QEMU) */
    puts_("GICPROBE gicd_ctlr12 done\n");

    puts_("GICPROBE distributor done\n");
    /* --- redistributor (boot CPU frame) wake + enable PPI30, SGI0 --- */
    u32 waker = rd32(g_gicr, GICR_WAKER);
    puts_("GICPROBE waker_pre="); puthex(waker); putc_('\n');
    wr32(g_gicr, GICR_WAKER, waker & ~(1u << 1));
    u64 wake_deadline; MRS64(cntNow, "CNTPCT_EL0"); wake_deadline = cntNow + g_cntfrq / 10;
    u64 tries = 0;
    for (;;) {
        if (!(rd32(g_gicr, GICR_WAKER) & (1u << 2))) break;
        MRS64(cntNow, "CNTPCT_EL0");
        if (cntNow >= wake_deadline) break;
        tries++;
    }
    puts_("GICPROBE waker="); puthex(rd32(g_gicr, GICR_WAKER));
    puts_(" wake_polls="); putdec(tries); putc_('\n');
    puts_("GICPROBE gicr_typer_postwake=0x"); puthex(rd64(g_gicr, GICR_TYPER)); putc_('\n');
    /* IGROUPR bit=1 selects Group1 (0=Group0): SGIs 0-15 + timer PPI. */
    wr32(g_gicr, GICR_IGROUPR0, 0xffffu | (1u << g_timer_ppi));
    wr32(g_gicr, GICR_ISENABLER0, (1u << g_timer_ppi) | 0xffffu);
    puts_("GICPROBE gicr igroupr/isenabler done\n");
    /* Lane A2d: program EVERY published frame + readback diagnostics.
     * Cycles5-7: frame0 TYPER/WAKER/readbacks all zero, timer pending
     * locally (ISTATUS=1) but ISPENDR0=0/IAR=1023 — either frame0 is
     * not this CPU's redistributor under HVF or writes drop while
     * asleep. Programming all frames makes the timer work regardless;
     * per-frame prints localize which frame actually sticks. */
    g_gicr_frames_n = (gicr_sz >= 0x20000) ? (u32)(gicr_sz / 0x20000) : 1;
    if (g_gicr_frames_n > 8) g_gicr_frames_n = 8;
    puts_("GICPROBE frames_n="); putdec(g_gicr_frames_n); putc_('\n');
    for (u32 f = 0; f < g_gicr_frames_n; f++) {
        u64 fr = g_gicr + (u64)f * 0x20000ULL;
        u64 ty_pre = rd64(fr, GICR_TYPER);
        u32 wk_pre = rd32(fr, GICR_WAKER);
        wr32(fr, GICR_WAKER, wk_pre & ~(1u << 1));
        u64 dl; MRS64(cntNow, "CNTPCT_EL0"); dl = cntNow + g_cntfrq / 10;
        for (;;) {
            if (!(rd32(fr, GICR_WAKER) & (1u << 2))) break;
            MRS64(cntNow, "CNTPCT_EL0");
            if (cntNow >= dl) break;
        }
        wr32(fr, GICR_IGROUPR0, 0xffffu | (1u << g_timer_ppi));
        wr32(fr, GICR_ISENABLER0, (1u << g_timer_ppi) | 0xffffu);
        __asm__ volatile ("dsb sy" ::: "memory");
        puts_("GICPROBE frame"); putdec(f);
        puts_(" typer_pre=0x"); puthex(ty_pre);
        puts_(" waker_pre=0x"); puthex(wk_pre);
        puts_(" typer=0x"); puthex(rd64(fr, GICR_TYPER));
        puts_(" waker=0x"); puthex(rd32(fr, GICR_WAKER));
        puts_(" isenabler0=0x"); puthex(rd32(fr, GICR_ISENABLER0));
        puts_(" igroupr0=0x"); puthex(rd32(fr, GICR_IGROUPR0));
        puts_(" ispendr0=0x"); puthex(rd32(fr, GICR_ISPENDR0)); putc_('\n');
    }

    /* --- CPU interface (ICC) --- step prints localize any HVF abort */
    puts_("GICPROBE icc sre...\n");
    if (((cur_el >> 2) & 3) == 2) {
        MSR64("ICC_SRE_EL2", 1);
    } else {
        MSR64("ICC_SRE_EL1", 1);
    }
    __asm__ volatile ("isb" ::: "memory");
    puts_("GICPROBE icc ctlr...\n");
    MSR64("ICC_CTLR_EL1", 0);       /* EOImode=0: separate EOI + deactivate */
    puts_("GICPROBE icc pmr...\n");
    MSR64("ICC_PMR_EL1", 0xff);
    puts_("GICPROBE icc bpr1...\n");
    MSR64("ICC_BPR1_EL1", 0);
    puts_("GICPROBE icc igrpen...\n");
    MSR64("ICC_IGRPEN0_EL1", 0);
    MSR64("ICC_IGRPEN1_EL1", 1);
    __asm__ volatile ("isb" ::: "memory");
    puts_("GICPROBE icc done\n");
    /* Drain anything left pending from firmware (timers quenched). */
    {
        u32 drained = 0;
        for (int k = 0; k < 64; k++) {
            u64 iar; MRS64(iar, "ICC_IAR1_EL1");
            u32 id = (u32)(iar & 0xffffffULL);
            if (id == 1023) break;
            MSR64("ICC_EOIR1_EL1", (u64)id);
            __asm__ volatile ("isb" ::: "memory");
            MSR64("ICC_DIR_EL1", (u64)id);
            __asm__ volatile ("isb" ::: "memory");
            drained++;
        }
        puts_("GICPROBE drained="); putdec(drained); putc_('\n');
    }


    {
        u64 v;
        MRS64(v, "ICC_SRE_EL1"); puts_("GICPROBE rdback sre="); puthex(v); putc_('\n');
        MRS64(v, "ICC_CTLR_EL1"); puts_("GICPROBE rdback ctlr="); puthex(v); putc_('\n');
        MRS64(v, "ICC_PMR_EL1"); puts_("GICPROBE rdback pmr="); puthex(v); putc_('\n');
        MRS64(v, "ICC_IGRPEN1_EL1"); puts_("GICPROBE rdback igrpen1="); puthex(v); putc_('\n');
        puts_("GICPROBE rdback gicd_ctlr="); puthex(rd32(g_gicd, GICD_CTLR)); putc_('\n');
        puts_("GICPROBE rdback gicr_isenabler0="); puthex(rd32(g_gicr, GICR_ISENABLER0)); putc_('\n');
        puts_("GICPROBE rdback gicr_igroupr0="); puthex(rd32(g_gicr, GICR_IGROUPR0)); putc_('\n');
        puts_("GICPROBE rdback gicr_ipriorityr30="); puthex((rd32(g_gicr, GICR_IPRIORITYR + 28) >> 16) & 0xff); putc_('\n');
    }
    /* --- timer tick 1: CNTP_CVAL = now + cntfrq/10 ---
     * Lane A2e round 6: keep DAIF.I MASKED during the poll. Round-5
     * (cycle36) froze with no poll#3 and no handler print right when
     * the timer expired; masking IRQs separates "GIC sees PPI30"
     * (IAR read with I masked is legal) from "vector delivery".
     * The main-poll ack path below handles the PPI without the vector. */
    MSR64("CNTP_CTL_EL0", 0);
    MRS64(cntNow, "CNTPCT_EL0");
    MSR64("CNTP_CVAL_EL0", cntNow + g_cntfrq / 10);
    MSR64("CNTP_CTL_EL0", 1);
    __asm__ volatile ("isb" ::: "memory");
    u64 deadline = cntNow + 2 * g_cntfrq;
    for (int iter = 0; iter < 24 && !g_irq_cnt && !g_fiq_cnt; iter++) {
        u64 ctl, pct;
        MRS64(ctl, "CNTP_CTL_EL0");
        u32 ispend = rd32(g_gicr, GICR_ISPENDR0);
        /* istatus printed BEFORE the IAR read: if IAR itself is the
         * hang, the last line still shows the timer state. */
        puts_("GICPROBE poll istatus=");
        putdec((ctl >> 2) & 1);
        puts_(" ispendr0=0x"); puthex(ispend);
        { u32 isp_mask = 0; /* lane A2d: which frames see PPI pending */
          for (u32 f = 0; f < g_gicr_frames_n; f++)
              if (rd32(g_gicr + (u64)f * 0x20000ULL, GICR_ISPENDR0) & (1u << g_timer_ppi)) isp_mask |= (1u << f);
          puts_(" ispend_frames=0x"); puthex(isp_mask); }
        u64 iar = 1023;
        if ((ctl >> 2) & 1) MRS64(iar, "ICC_IAR1_EL1");
        puts_(" iar="); putdec(iar & 0xffffffULL); putc_('\n');
        if ((iar & 0xffffffULL) == g_timer_ppi && (iar & 0xffffffULL) != 1023) {
            /* acked in main poll: EOI here, count as delivered */
            g_last_intid = g_timer_ppi; g_last_vec_fiq = 0; g_irq_cnt++;
            MSR64("CNTP_CTL_EL0", 0);
            MSR64("ICC_EOIR1_EL1", (u64)g_timer_ppi);
            __asm__ volatile ("isb" ::: "memory");
            MSR64("ICC_DIR_EL1", (u64)g_timer_ppi);
            __asm__ volatile ("isb" ::: "memory");
            puts_("GICPROBE main-poll ack (vector did not fire)\n");
            break;
        }
        MRS64(pct, "CNTPCT_EL0");
        u64 until = pct + g_cntfrq / 20;
        u64 spin = 0, nspin = 0;
        do {
            MRS64(spin, "CNTPCT_EL0");
            if (++nspin > 5000000ULL) { /* lane A2e: localize cycle18-20 freeze */
                puts_("GICPROBE spin-stuck iter="); putdec((u64)iter);
                puts_(" pct=0x"); puthex(pct);
                puts_(" until=0x"); puthex(until);
                puts_(" spin=0x"); puthex(spin);
                puts_(" irq_cnt="); putdec(g_irq_cnt);
                puts_(" ack_cnt="); putdec(g_ack_cnt);
                puts_(" last_iar=0x"); puthex(g_last_iar);
                puts_(" last_intid="); putdec(g_last_intid); putc_('\n');
                park();
            }
        } while (spin < until);
    }
    int ok1 = (g_irq_cnt > 0) || (g_fiq_cnt > 0);
    MRS64(cntNow, "CNTPCT_EL0");
    puts_("GICPROBE tick1 vec=");
    puts_(g_last_vec_fiq ? "FIQ" : "IRQ");
    puts_(" intid="); putdec(g_last_intid);
    puts_(" ok="); putdec(ok1 ? 1 : 0);
    puts_(" irq_cnt="); putdec(g_irq_cnt);
    puts_(" fiq_cnt="); putdec(g_fiq_cnt); putc_('\n');
    if (!ok1) {
        /* Lane A2e diagnosis: CNTP ISTATUS is set but PPI30 may never
         * appear at the emulated GIC under HVF (physical timer IRQ is a
         * host line). CNTV (PPI27) is hypervisor-mediated: try it. */
        puts_("GICPROBE cntp failed, trying cntv PPI27\n");
        wr32(g_gicr, GICR_IGROUPR0,
             rd32(g_gicr, GICR_IGROUPR0) | (1u << 27));
        wr32(g_gicr, GICR_ISENABLER0,
             rd32(g_gicr, GICR_ISENABLER0) | (1u << 27));
        MSR64("CNTV_CTL_EL0", 0);
        MRS64(cntNow, "CNTPCT_EL0");
        MSR64("CNTV_CVAL_EL0", cntNow + g_cntfrq / 10);
        MSR64("CNTV_CTL_EL0", 1);
        for (int iterv = 0; iterv < 24 && !g_irq_cnt && !g_fiq_cnt; iterv++) {
            u64 ctl2, pct2, iar2 = 1023;
            MRS64(ctl2, "CNTV_CTL_EL0");
            u32 isp2 = rd32(g_gicr, GICR_ISPENDR0);
            if ((ctl2 >> 2) & 1) MRS64(iar2, "ICC_IAR1_EL1");
            puts_("GICPROBE pollv istatus="); putdec((ctl2 >> 2) & 1);
            puts_(" ispendr0=0x"); puthex(isp2);
            puts_(" iar="); putdec(iar2 & 0xffffffULL); putc_('\n');
            if ((iar2 & 0xffffffULL) == 27) {
                g_last_intid = 27; g_last_vec_fiq = 0; g_irq_cnt++;
                MSR64("CNTV_CTL_EL0", 0);
                MSR64("ICC_EOIR1_EL1", 27);
                __asm__ volatile ("isb" ::: "memory");
                MSR64("ICC_DIR_EL1", 27);
                __asm__ volatile ("isb" ::: "memory");
            }
            MRS64(pct2, "CNTPCT_EL0");
            u64 until2 = pct2 + g_cntfrq / 20, spin2;
            do { MRS64(spin2, "CNTPCT_EL0"); } while (spin2 < until2);
        }
        ok1 = (g_irq_cnt > 0) || (g_fiq_cnt > 0);
        puts_("GICPROBE tick1v ok="); putdec(ok1 ? 1 : 0);
        puts_(" intid="); putdec(g_last_intid); putc_('\n');
    }
    if (!ok1) { puts_("GICPROBE FAIL no timer interrupt\n"); park(); }
    puts_("RAVYNOS-GIC-TIMER-OK64\n");

    /* --- timer tick 2 via TVAL (kernel decrementer shape), IRQs still
     * MASKED: proves CNTP_TVAL arms the deadline and the GIC sees PPI30
     * without depending on vector delivery. Lane A2e round 8: round 7
     * hung silently right after the SGI sweep when the unmasked TVAL
     * timer expired, so vector delivery gets its own step below. --- */
    {
        u64 t0, t1, ctl, iar = 1023;
        MRS64(t0, "CNTPCT_EL0");
        g_irq_cnt = 0; g_fiq_cnt = 0;
        puts_("GICPROBE tval pre\n");
        MSR64("CNTP_CTL_EL0", 0);
        puts_("GICPROBE tval ctl0 done\n");
        MSR64("CNTP_TVAL_EL0", g_cntfrq / 5);
        puts_("GICPROBE tval tval done\n");
        MSR64("CNTP_CTL_EL0", 1);
        puts_("GICPROBE tval ctl1 done\n");
        for (;;) {
            MRS64(ctl, "CNTP_CTL_EL0");
            if ((ctl >> 2) & 1) break;
            MRS64(t1, "CNTPCT_EL0");
            if (t1 >= t0 + 2 * g_cntfrq) break;
        }
        MRS64(ctl, "CNTP_CTL_EL0");
        if ((ctl >> 2) & 1) MRS64(iar, "ICC_IAR1_EL1");
        puts_("GICPROBE tval istatus="); putdec((ctl >> 2) & 1);
        puts_(" ispendr0=0x"); puthex(rd32(g_gicr, GICR_ISPENDR0));
        puts_(" iar="); putdec(iar & 0xffffffULL); putc_('\n');
        int ok3 = ((iar & 0xffffffULL) == g_timer_ppi);
        if (ok3) {
            MSR64("CNTP_CTL_EL0", 0);
            MSR64("ICC_EOIR1_EL1", (u64)g_timer_ppi);
            __asm__ volatile ("isb" ::: "memory");
            MSR64("ICC_DIR_EL1", (u64)g_timer_ppi);
            __asm__ volatile ("isb" ::: "memory");
        }
        MRS64(t1, "CNTPCT_EL0");
        puts_("GICPROBE tick2_tval ok="); putdec(ok3 ? 1 : 0);
        puts_(" delta_ticks="); putdec(t1 - t0);
        puts_(" intid="); putdec(iar & 0xffffffULL); putc_('\n');
        if (ok3) puts_("RAVYNOS-GIC-TVAL-OK64\n");
    }

    /* --- SGI0 to self via ICC_SGI1R_EL1: routing vs vector delivery --- */
    /* Lane A2e round 9: masked sweep first (DAIF.I set, poll HPPIR/IAR):
     * proves whether the GIC routes each encoding to this PE without
     * depending on exception delivery. IRQ was never unmasked yet, so
     * set DAIF.I explicitly (daifset imm bit1 = I). */
    u32 masked_win = 99;
    {
        __asm__ volatile ("msr daifset, #0x2" ::: "memory");
        __asm__ volatile ("isb" ::: "memory");
        for (u32 v = 0; v < 3; v++) {
            u64 sgi = sgi_encode(mpidr, v);
            u64 hp = 0x3ff, iar = 1023;
            puts_("GICPROBE sgi-masked msr=0x"); puthex(sgi);
            puts_(" variant="); putdec(v); putc_('\n');
            MSR64("ICC_SGI1R_EL1", sgi);
            __asm__ volatile ("isb" ::: "memory");
            u64 dl = now_ticks() + g_cntfrq / 2;
            while (now_ticks() < dl) {
                MRS64(hp, "ICC_HPPIR1_EL1");
                if ((hp & 0xffffffULL) == 0) { MRS64(iar, "ICC_IAR1_EL1"); break; }
            }
            int okm = ((iar & 0xffffffULL) == 0);
            if (okm) {
                MSR64("ICC_EOIR1_EL1", 0);
                __asm__ volatile ("isb" ::: "memory");
                MSR64("ICC_DIR_EL1", 0);
                __asm__ volatile ("isb" ::: "memory");
                if (masked_win == 99) masked_win = v;
            }
            puts_("GICPROBE sgi-masked variant="); putdec(v);
            puts_(" ok="); putdec(okm ? 1 : 0);
            puts_(" iar=0x"); puthex(iar);
            puts_(" hppir=0x"); puthex(hp);
            puts_(" ispendr0=0x"); puthex(rd32(g_gicr, GICR_ISPENDR0)); putc_('\n');
        }
        puts_("GICPROBE sgi-masked winner="); putdec(masked_win); putc_('\n');
    }
    /* Lane A2e round 6: unmask I/F now. The timer PPI (if any) was acked
     * in the main poll with IRQs masked; this SGI isolates whether the
     * exception vector path itself delivers IRQs. */
    {
        u64 daif, hp;
        MRS64(daif, "DAIF"); MRS64(hp, "ICC_HPPIR1_EL1");
        puts_("GICPROBE pre-unmask daif=0x"); puthex(daif);
        puts_(" hppir=0x"); puthex(hp);
        puts_(" isenabler0=0x"); puthex(rd32(g_gicr, GICR_ISENABLER0));
        puts_(" igroupr0=0x"); puthex(rd32(g_gicr, GICR_IGROUPR0));
        puts_(" ipriorityr0=0x"); puthex(rd32(g_gicr, GICR_IPRIORITYR));
        puts_(" pmr=0x"); MRS64(hp, "ICC_PMR_EL1"); puthex(hp); putc_('\n');
    }
    __asm__ volatile ("msr daifclr, #0x3" ::: "memory");
    __asm__ volatile ("isb" ::: "memory");
    puts_("GICPROBE unmask now\n");
    int ok2 = 0; u32 sgi_win = 99;
    /* Lane A2e round 9: masked winner first (it is already proven to
     * route); remaining variants follow in spec order. */
    u32 order[3]; u32 norder = 0;
    if (masked_win != 99) order[norder++] = masked_win;
    for (u32 v = 0; v < 3; v++) if (v != masked_win) order[norder++] = v;
    g_ack_cnt = 0; g_last_iar = 0;
    for (u32 oi = 0; oi < norder && !ok2; oi++) { u32 v = order[oi];
        u64 sgi = sgi_encode(mpidr, v) | 0 /* INTID 0 */;
        g_irq_cnt = 0; g_fiq_cnt = 0; g_last_intid = 1023;
        puts_("GICPROBE sgi msr=0x"); puthex(sgi);
        puts_(" variant="); putdec(v); putc_('\n');
        MSR64("ICC_SGI1R_EL1", sgi);
        __asm__ volatile ("isb" ::: "memory");
        u64 now2; MRS64(now2, "CNTPCT_EL0");
        ok2 = wait_count(&g_irq_cnt, 1, now2 + g_cntfrq) || wait_count(&g_fiq_cnt, 1, now2 + g_cntfrq);
        puts_("GICPROBE sgi0 vec=");
        puts_(g_last_vec_fiq ? "FIQ" : "IRQ");
        puts_(" intid="); putdec(g_last_intid);
        puts_(" ok="); putdec(ok2 ? 1 : 0);
        puts_(" variant="); putdec(v);
        puts_(" ack_cnt="); putdec(g_ack_cnt);
        puts_(" last_iar=0x"); puthex(g_last_iar);
        { u64 hp; MRS64(hp, "ICC_HPPIR1_EL1"); puts_(" hppir=0x"); puthex(hp); }
        putc_('\n');
        if (ok2) sgi_win = v;
    }
    puts_("GICPROBE sgi winner="); putdec(sgi_win); putc_('\n');
    if (ok2) puts_("RAVYNOS-GIC-SGI-OK64\n");
    smp_phase(mpidr);
    puts_("GICPROBE-DONE64\n");
    park();
}
