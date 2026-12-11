/*
 * ravynOS AArch64 UEFI loader (lane A2) -- Docs/arm64/BOOT-CONTRACT.md.
 *
 * Port of uefi_stub.c (x86_64) to AArch64/QEMU virt: PL011 MMIO console at
 * 0x09000000 replaces the 16550, EFIAPI is empty (AAPCS64), and the payload
 * is an arm64 Mach-O handed the arm64 boot_args (pexpert/arm64/boot.h)
 * plus an Apple device tree built from the live EFI memory map.
 * The [loader] log format and the D3 black box (\ravyn\loader.log on the
 * ESP, flushed before ExitBootServices) are unchanged from uefi_stub.c.
 *
 * Build: ./build-arm64.sh   (zig cc, or clang + lld-link -machine:arm64)
 * Entry symbol EfiMain, same rationale as uefi_stub.c.
 */
typedef unsigned char      UINT8;
typedef unsigned short     UINT16;
typedef unsigned int       UINT32;
typedef unsigned long long UINT64;
typedef unsigned long long UINTN;
typedef UINTN              EFI_STATUS;
typedef void              *EFI_HANDLE;
typedef void              *EFI_EVENT;
typedef UINT16             CHAR16;
typedef UINT64             EFI_PHYSICAL_ADDRESS;
typedef UINT64             EFI_VIRTUAL_ADDRESS;
#define EFIAPI
#define EFI_SUCCESS               0ULL
#define EFIERR(a)                 (0x8000000000000000ULL | (a))
#define EFI_ERROR(Status)         (((Status) & 0x8000000000000000ULL) != 0)
#define EFI_UNSUPPORTED           EFIERR(3)
#define EFI_BUFFER_TOO_SMALL      EFIERR(5)
#define EFI_PAGE_SHIFT            12
#define EFI_PAGE_SIZE             (1ULL << EFI_PAGE_SHIFT)
#define EFI_MEMORY_RUNTIME        0x8000000000000000ULL

typedef enum {
    EfiReservedMemoryType, EfiLoaderCode, EfiLoaderData, EfiBootServicesCode,
    EfiBootServicesData, EfiRuntimeServicesCode, EfiRuntimeServicesData,
    EfiConventionalMemory, EfiUnusableMemory, EfiACPIReclaimMemory,
    EfiACPIMemoryNVS, EfiMemoryMappedIO, EfiMemoryMappedIOPortSpace,
    EfiPalCode, EfiPersistentMemory, EfiMaxMemoryType
} EFI_MEMORY_TYPE;

typedef struct {
    UINT64 Signature; UINT32 Revision; UINT32 HeaderSize; UINT32 CRC32;
    UINT32 Reserved;
} EFI_TABLE_HEADER;

typedef struct {
    UINT32 Data1; UINT16 Data2; UINT16 Data3; UINT8 Data4[8];
} EFI_GUID;

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT;
struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_OUTPUT *This, UINT8 ExtendedVerification);
    EFI_STATUS (EFIAPI *OutputString)(EFI_SIMPLE_TEXT_OUTPUT *This, CHAR16 *String);
    EFI_STATUS (EFIAPI *TestString)(EFI_SIMPLE_TEXT_OUTPUT *This, CHAR16 *String);
    EFI_STATUS (EFIAPI *QueryMode)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN ModeNumber, UINTN *Columns, UINTN *Rows);
    EFI_STATUS (EFIAPI *SetMode)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN ModeNumber);
    EFI_STATUS (EFIAPI *SetAttribute)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN Attribute);
    EFI_STATUS (EFIAPI *ClearScreen)(EFI_SIMPLE_TEXT_OUTPUT *This);
    EFI_STATUS (EFIAPI *SetCursorPosition)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN Column, UINTN Row);
    EFI_STATUS (EFIAPI *EnableCursor)(EFI_SIMPLE_TEXT_OUTPUT *This, UINT8 Visible);
    void *Mode;
};

typedef struct {
    UINT32 Type; UINT32 Pad; EFI_PHYSICAL_ADDRESS PhysicalStart;
    EFI_VIRTUAL_ADDRESS VirtualStart; UINT64 NumberOfPages; UINT64 Attribute;
} EFI_MEMORY_DESCRIPTOR;

typedef struct EFI_BOOT_SERVICES EFI_BOOT_SERVICES;
struct EFI_BOOT_SERVICES {
    EFI_TABLE_HEADER Hdr;
    EFI_STATUS (EFIAPI *RaiseTPL)(UINTN NewTPL);
    void (EFIAPI *RestoreTPL)(UINTN OldTPL);
    EFI_STATUS (EFIAPI *AllocatePages)(int Type, EFI_MEMORY_TYPE MemoryType, UINTN Pages, EFI_PHYSICAL_ADDRESS *Memory);
    EFI_STATUS (EFIAPI *FreePages)(EFI_PHYSICAL_ADDRESS Memory, UINTN Pages);
    EFI_STATUS (EFIAPI *GetMemoryMap)(UINTN *MemoryMapSize, EFI_MEMORY_DESCRIPTOR *MemoryMap, UINTN *MapKey, UINTN *DescriptorSize, UINT32 *DescriptorVersion);
    EFI_STATUS (EFIAPI *AllocatePool)(EFI_MEMORY_TYPE PoolType, UINTN Size, void **Buffer);
    EFI_STATUS (EFIAPI *FreePool)(void *Buffer);
    void *CreateEvent, *SetTimer, *WaitForEvent, *SignalEvent, *CloseEvent, *CheckEvent;
    void *InstallProtocolInterface, *ReinstallProtocolInterface, *UninstallProtocolInterface;
    EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE Handle, EFI_GUID *Protocol, void **Interface);
    void *Reserved, *RegisterProtocolNotify, *LocateHandle, *LocateDevicePath, *InstallConfigurationTable;
    void *LoadImage, *StartImage, *Exit, *UnloadImage;
    EFI_STATUS (EFIAPI *ExitBootServices)(EFI_HANDLE ImageHandle, UINTN MapKey);
    void *GetNextMonotonicCount, *Stall, *SetWatchdogTimer;
    void *ConnectController, *DisconnectController;
    void *OpenProtocol, *CloseProtocol, *OpenProtocolInformation;
    void *ProtocolsPerHandle, *LocateHandleBuffer;
    EFI_STATUS (EFIAPI *LocateProtocol)(EFI_GUID *Protocol, void *Registration, void **Interface);
    void *InstallMultipleProtocolInterfaces, *UninstallMultipleProtocolInterfaces, *CalculateCrc32;
    void (EFIAPI *CopyMem)(void *Destination, void *Source, UINTN Length);
    void (EFIAPI *SetMem)(void *Buffer, UINTN Size, UINT8 Value);
    void *CreateEventEx;
};

typedef struct {
    EFI_TABLE_HEADER Hdr;
    CHAR16 *FirmwareVendor; UINT32 FirmwareRevision; UINT32 Pad0;
    EFI_HANDLE ConsoleInHandle; void *ConIn;
    EFI_HANDLE ConsoleOutHandle; EFI_SIMPLE_TEXT_OUTPUT *ConOut;
    EFI_HANDLE StandardErrorHandle; EFI_SIMPLE_TEXT_OUTPUT *StdErr;
    void *RuntimeServices; EFI_BOOT_SERVICES *BootServices;
    UINTN NumberOfTableEntries; void *ConfigurationTable;
} EFI_SYSTEM_TABLE;

#pragma pack(push, 1)
typedef struct { UINT8 Type; UINT8 SubType; UINT16 Length; } EFI_DEVICE_PATH_HEADER;
#pragma pack(pop)
/* Natural alignment (UEFI layout, sizeof 96); packing it yields 88 and
 * shifts every field after Revision. Same fix as uefi_stub.c. */
typedef struct {
    UINT32 Revision; EFI_HANDLE ParentHandle; void *SystemTable;
    EFI_HANDLE DeviceHandle; EFI_DEVICE_PATH_HEADER *FilePath; void *Reserved;
    UINT32 LoadOptionsSize; void *LoadOptions; EFI_PHYSICAL_ADDRESS ImageBase;
    UINT64 ImageSize; UINT32 ImageCodeType; UINT32 ImageDataType; void *Unload;
} EFI_LOADED_IMAGE_PROTOCOL;
_Static_assert(sizeof(EFI_LOADED_IMAGE_PROTOCOL) == 96,
               "EFI_LOADED_IMAGE_PROTOCOL must match the UEFI layout");

#define EFI_LOADED_IMAGE_PROTOCOL_GUID \
    { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }
#define SIMPLE_FILE_SYSTEM_PROTOCOL_GUID \
    { 0x964E5B22, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }

typedef struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM;
typedef struct EFI_FILE_PROTOCOL EFI_FILE;
struct EFI_FILE_PROTOCOL {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *Open)(EFI_FILE *This, EFI_FILE **OutFile, const CHAR16 *FileName, UINT64 OpenMode, UINT64 Attributes);
    EFI_STATUS (EFIAPI *Close)(EFI_FILE *This);
    EFI_STATUS (EFIAPI *Delete)(EFI_FILE *This);
    EFI_STATUS (EFIAPI *Read)(EFI_FILE *This, UINTN *BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *Write)(EFI_FILE *This, UINTN *BufferSize, const void *Buffer);
    EFI_STATUS (EFIAPI *GetPosition)(EFI_FILE *This, UINT64 *Position);
    EFI_STATUS (EFIAPI *SetPosition)(EFI_FILE *This, UINT64 Position);
};
struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *OpenVolume)(EFI_SIMPLE_FILE_SYSTEM *This, EFI_FILE **Root);
};
#define EFI_FILE_MODE_READ   0x0000000000000001ULL
#define EFI_FILE_MODE_WRITE  0x0000000000000002ULL
#define EFI_FILE_MODE_CREATE 0x8000000000000000ULL
#define EFI_FILE_DIRECTORY   0x0000000000000010ULL

/* ---- PL011 console (QEMU virt UART0, Docs/arm64/BOOT-CONTRACT.md §2) ---- */
/*
 * Plain single-register ldr/str only: HVF traps MMIO accesses with
 * ISV=0 (pair/writeback/SIMD forms) that a volatile dereference may
 * be compiled into — lane A2c, Docs/arm64/A2c.md.
 */
#define PL011_BASE 0x09000000ULL
#define PL011_DR_OFF   0x00ULL
#define PL011_FR_OFF   0x18ULL
#define PL011_CR_OFF   0x30ULL
#define PL011_LCRH_OFF 0x2CULL
#define FR_TXFF    (1u << 5)

static inline UINT32 pl011_rd32(UINT64 off)
{
    UINT32 v;
    UINT64 addr = PL011_BASE + off;
    __asm__ volatile ("ldr %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline void pl011_wr32(UINT64 off, UINT32 v)
{
    UINT64 addr = PL011_BASE + off;
    __asm__ volatile ("str %w1, [%0]" :: "r"(addr), "r"(v) : "memory");
}

/* Plain single-register MMIO accessors for the GICR frame scan (lane
 * A2d; same HVF ISV rule as above). */
static inline UINT64 mmio_rd64(UINT64 addr)
{
    UINT64 v;
    __asm__ volatile ("ldr %0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline UINT32 mmio_rd32(UINT64 addr)
{
    UINT32 v;
    __asm__ volatile ("ldr %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline void mmio_wr32(UINT64 addr, UINT32 v)
{
    __asm__ volatile ("str %w1, [%0]" :: "r"(addr), "r"(v) : "memory");
}

static EFI_SIMPLE_TEXT_OUTPUT *gConsole = 0;
static int gBootServicesGone = 0;
static int gMirrorConOut = 1;
static EFI_SIMPLE_FILE_SYSTEM *gFs = 0;

static void pl011_init(void)
{
    /* Leave EDK2/QEMU baud setup alone (contract §8); just enable TX/RX. */
    pl011_wr32(PL011_LCRH_OFF, 0x70); /* 8n1, FIFOs off (poll on TXFF) */
    pl011_wr32(PL011_CR_OFF, 0x301);  /* UARTEN | TXE | RXE */
}
static void pl011_putc(char c)
{
    UINT64 spin = 1000000;
    while ((pl011_rd32(PL011_FR_OFF) & FR_TXFF) && --spin)
        ;
    if (spin) {
        pl011_wr32(PL011_DR_OFF, (UINT32)(UINT8)c);
    }
}
static void serial_putc(char c)
{
    if (c == '\n') {
        pl011_putc('\r');
    }
    pl011_putc(c);
}
static void console_puts(const char *s)
{
    CHAR16 line[160];
    UINTN i = 0;
    if (!gConsole || !gMirrorConOut || gBootServicesGone) {
        return;
    }
    while (*s && i < 158) {
        if (*s == '\n') {
            line[i++] = '\r';
        }
        line[i++] = (CHAR16)(UINT8)*s++;
    }
    line[i++] = '\r';
    line[i++] = '\n';
    line[i] = 0;
    gConsole->OutputString(gConsole, line);
}
/* say() omitted: loader_log() is the only output path (serial + mirror). */

/* ---- [loader] log + D3 black box (same format as uefi_stub.c) ---- */
typedef enum { LOG_DEBUG = 0, LOG_INFO, LOG_NOTE, LOG_WARN, LOG_ERROR, LOG_FATAL } loader_log_level;
#define LOADER_LOG_MAX 200
#define BLACKBOX_LOG_CAP (64 * 1024)
static char gBlackboxLog[BLACKBOX_LOG_CAP];
static UINTN gBlackboxLen;
static int gBlackboxFull;
static int gBlackboxFlushed;

typedef struct { char *p; char *end; } lbuf;
static void lbuf_putc(lbuf *b, char c) { if (b->p < b->end) { *b->p++ = c; } }
static void lbuf_puts(lbuf *b, const char *s) { while (*s) { lbuf_putc(b, *s++); } }
static void lbuf_num(lbuf *b, UINT64 v, unsigned base, int neg, int width, int zero)
{
    static const char digits[] = "0123456789abcdef";
    char tmp[24];
    int n = 0, pad;
    do { tmp[n++] = digits[v % base]; v /= base; } while (v);
    pad = width - n - (neg ? 1 : 0);
    if (neg && zero) { lbuf_putc(b, '-'); }
    while (pad-- > 0) { lbuf_putc(b, zero ? '0' : ' '); }
    if (neg && !zero) { lbuf_putc(b, '-'); }
    while (n) { lbuf_putc(b, tmp[--n]); }
}
static void loader_vformat(lbuf *b, const char *fmt, __builtin_va_list ap)
{
    for (; *fmt; fmt++) {
        int zero = 0, width = 0, lng = 0;
        char c;
        if (*fmt != '%') { lbuf_putc(b, *fmt); continue; }
        fmt++;
        if (*fmt == '0') { zero = 1; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt++ - '0'); }
        while (*fmt == 'l' || *fmt == 'z') { lng = 1; fmt++; }
        c = *fmt;
        if (!c) { break; }
        switch (c) {
        case 's': { const char *a = __builtin_va_arg(ap, const char *); lbuf_puts(b, a ? a : "(null)"); break; }
        case 'c': lbuf_putc(b, (char)__builtin_va_arg(ap, int)); break;
        case 'd': {
            long long v = lng ? __builtin_va_arg(ap, long long) : (long long)__builtin_va_arg(ap, int);
            int neg = v < 0;
            lbuf_num(b, neg ? (UINT64)0 - (UINT64)v : (UINT64)v, 10, neg, width, zero);
            break;
        }
        case 'u': case 'x': {
            UINT64 v = lng ? (UINT64)__builtin_va_arg(ap, unsigned long long)
                           : (UINT64)__builtin_va_arg(ap, unsigned int);
            lbuf_num(b, v, c == 'u' ? 10 : 16, 0, width, zero);
            break;
        }
        case 'p': {
            UINT64 v = (UINT64)(UINTN)__builtin_va_arg(ap, void *);
            lbuf_puts(b, "0x");
            lbuf_num(b, v, 16, 0, width ? width : 16, 1);
            break;
        }
        case '%': lbuf_putc(b, '%'); break;
        default: lbuf_putc(b, '%'); lbuf_putc(b, c); break;
        }
    }
}
static const char *const gLevelNames[] = { "DEBUG", "INFO", "NOTE", "WARN", "ERROR", "FATAL" };
static void blackbox_append(const char *s, UINTN n)
{
    UINTN i;
    if (gBlackboxLen + n + 1 >= sizeof(gBlackboxLog)) {
        if (!gBlackboxFull) {
            static const char warn[] = "[loader] WARN: blackbox buffer full, log truncated\n";
            UINTN w = sizeof(warn) - 1;
            if (gBlackboxLen + w + 1 < sizeof(gBlackboxLog)) {
                for (i = 0; i < w; i++) { gBlackboxLog[gBlackboxLen + i] = warn[i]; }
                gBlackboxLen += w;
                gBlackboxLog[gBlackboxLen] = 0;
            }
            gBlackboxFull = 1;
        }
        return;
    }
    for (i = 0; i < n; i++) { gBlackboxLog[gBlackboxLen + i] = s[i]; }
    gBlackboxLen += n;
    gBlackboxLog[gBlackboxLen++] = '\n';
    gBlackboxLog[gBlackboxLen] = 0;
}
static void loader_log(loader_log_level level, const char *fmt, ...)
{
    char line[LOADER_LOG_MAX + 1];
    lbuf b;
    __builtin_va_list ap;
    b.p = line; b.end = line + LOADER_LOG_MAX;
    lbuf_puts(&b, "[loader] ");
    lbuf_puts(&b, gLevelNames[(unsigned)level <= LOG_FATAL ? level : LOG_ERROR]);
    lbuf_puts(&b, ": ");
    __builtin_va_start(ap, fmt);
    loader_vformat(&b, fmt, ap);
    __builtin_va_end(ap);
    *b.p = 0;
    blackbox_append(line, (UINTN)(b.p - line));
    { const char *p = line; while (*p) { serial_putc(*p++); } serial_putc('\n'); }
    console_puts(line);
}
static void loader_note(const char *fmt, ...)
{
    char line[LOADER_LOG_MAX + 1];
    lbuf b;
    __builtin_va_list ap;
    b.p = line; b.end = line + LOADER_LOG_MAX;
    lbuf_puts(&b, "[loader] NOTE: ");
    __builtin_va_start(ap, fmt);
    loader_vformat(&b, fmt, ap);
    __builtin_va_end(ap);
    *b.p = 0;
    blackbox_append(line, (UINTN)(b.p - line));
}
static void blackbox_flush_to_esp(void)
{
    EFI_FILE *root = 0, *f = 0;
    UINTN written;
    if (gBlackboxFlushed || !gFs) { return; }
    loader_log(LOG_INFO, "blackbox: appending %llu bytes to \\ravyn\\loader.log", (UINT64)gBlackboxLen);
    gBlackboxFlushed = 1;
    if (EFI_ERROR(gFs->OpenVolume(gFs, &root))) {
        loader_log(LOG_ERROR, "blackbox: OpenVolume failed");
        return;
    }
    if (EFI_ERROR(root->Open(root, &f, u"\\ravyn\\loader.log",
                             EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0))) {
        EFI_FILE *dir = 0;
        if (!EFI_ERROR(root->Open(root, &dir, u"\\ravyn",
                                  EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                                  EFI_FILE_DIRECTORY))) {
            dir->Close(dir);
            root->Open(root, &f, u"\\ravyn\\loader.log",
                       EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
        }
    }
    if (!f) {
        loader_log(LOG_ERROR, "blackbox: open \\ravyn\\loader.log failed");
        root->Close(root);
        return;
    }
    if (EFI_ERROR(f->SetPosition(f, ~0ULL))) {
        loader_log(LOG_ERROR, "blackbox: SetPosition(end) failed");
        f->Close(f); root->Close(root);
        return;
    }
    written = gBlackboxLen;
    if (EFI_ERROR(f->Write(f, &written, gBlackboxLog)) || written != gBlackboxLen) {
        loader_log(LOG_ERROR, "blackbox: write failed");
    } else {
        loader_log(LOG_INFO, "blackbox: %llu bytes appended to the ESP", (UINT64)written);
    }
    f->Close(f);
    root->Close(root);
}

/* xnu_handoff_arm64.S: masks DAIF, installs sp, branches to entry with
 * x0 = boot_args phys. Never returns. */
extern void ravyn_handoff_arm64(UINT64 boot_args_phys, UINT64 entry_phys, UINT64 stack_top);

/* ---- Mach-O arm64 payload ---- */
#pragma pack(push, 1)
typedef struct {
    UINT32 magic, cputype, cpusubtype, filetype, ncmds, sizeofcmds, flags, reserved;
} mach_header_64_t;
typedef struct {
    UINT32 cmd, cmdsize; char segname[16];
    UINT64 vmaddr, vmsize, fileoff, filesize;
    UINT32 maxprot, initprot, nsects, flags;
} segment_command_64_t;
typedef struct { UINT32 cmd, cmdsize; UINT64 entryoff, stacksize; } entry_point_command_t;
#pragma pack(pop)
#define MH_MAGIC_64    0xFEEDFACFu
#define MH_FILESET     12u
#define MH_EXECUTE     2u
#define LC_SEGMENT_64  0x19u
#define LC_MAIN        0x80000028u
#define LC_UNIXTHREAD  0x5u
#define CPU_TYPE_ARM64 0x0100000Cu
/* ARM_THREAD_STATE64 (mach/arm/thread_status.h:56 flavor 6; state layout
 * mach/arm/_structs.h:104-111: x[29], fp, lr, sp, pc @ state+256). */
#define ARM_THREAD_STATE64_FLAVOR 6u
#define UNIXTHREAD_PC_CMD_OFF (8 + 8 + 256) /* cmdsize hdr + flavor/count + pc field */

/* arm64 boot_args: pexpert/arm64/boot.h:57-71 (offsets in BOOT-CONTRACT.md §4) */
#define ARM64_BOOT_LINE_LENGTH 608
typedef struct { UINT64 v_baseAddr, v_display, v_rowBytes, v_width, v_height, v_depth; } Boot_Video_arm64_t;
typedef struct boot_args_arm64 {
    UINT16 Revision; UINT16 Version;
    UINT64 virtBase; UINT64 physBase; UINT64 memSize; UINT64 topOfKernelData;
    Boot_Video_arm64_t Video;
    UINT32 machineType; UINT64 deviceTreeP; UINT32 deviceTreeLength;
    char CommandLine[ARM64_BOOT_LINE_LENGTH];
    UINT64 bootFlags; UINT64 memSizeActual;
} boot_args_arm64_t;
_Static_assert(sizeof(boot_args_arm64_t) == 736, "arm64 boot_args size");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, virtBase) == 8, "virtBase");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, physBase) == 16, "physBase");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, memSize) == 24, "memSize");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, topOfKernelData) == 32, "topOfKernelData");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, Video) == 40, "Video");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, machineType) == 88, "machineType");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, deviceTreeP) == 96, "deviceTreeP");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, deviceTreeLength) == 104, "deviceTreeLength");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, CommandLine) == 108, "CommandLine");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, bootFlags) == 720, "bootFlags");
_Static_assert(__builtin_offsetof(boot_args_arm64_t, memSizeActual) == 728, "memSizeActual");

#define BD_WINDOW_SIZE 0x20000ULL  /* DT 64K + boot_args 4K + slack, page aligned */
#define BD_DT_CAP      0x10000ULL
#define BD_BA_OFF      0x10000ULL
#define BOOTKSTACK_SIZE 0x10000ULL
#define KERNEL_MIN_PHYS 0x50000000ULL
#define MAX_KERNEL_PAYLOAD (128u << 20)

static char gBootArgsFile[ARM64_BOOT_LINE_LENGTH];
static UINTN gBootArgsFileLen;

static UINT64 rd_cntfrq(void) { UINT64 v; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v; }
static UINT64 rd_mpidr(void) { UINT64 v; __asm__ volatile("mrs %0, mpidr_el1" : "=r"(v)); return v; }
static UINT64 round_up(UINT64 v, UINT64 a) { return (v + a - 1) & ~(a - 1); }

static EFI_STATUS read_file(EFI_BOOT_SERVICES *bs, EFI_SIMPLE_FILE_SYSTEM *fs,
                            const CHAR16 *path, void **out_buf, UINTN *out_size, UINTN *out_cap)
{
    EFI_FILE *root = 0, *f = 0;
    UINT8 *buf = 0;
    UINTN cap = 0, total = 0, sz;
    EFI_STATUS stt;
    *out_buf = 0; *out_size = 0; if (out_cap) { *out_cap = 0; }
    if (EFI_ERROR(fs->OpenVolume(fs, &root))) { return EFI_UNSUPPORTED; }
    stt = root->Open(root, &f, path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(stt)) { root->Close(root); return stt; }
    for (;;) {
        if (total == cap) {
            UINTN newcap = cap ? cap * 2 : (64u << 10);
            EFI_PHYSICAL_ADDRESS addr = 0;
            if (newcap > MAX_KERNEL_PAYLOAD) {
                loader_log(LOG_ERROR, "payload larger than %u MiB, refusing", MAX_KERNEL_PAYLOAD >> 20);
                if (buf) { bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf, cap >> EFI_PAGE_SHIFT); }
                f->Close(f); root->Close(root);
                return EFI_UNSUPPORTED;
            }
            if (EFI_ERROR(bs->AllocatePages(0 /*AnyPages*/, EfiLoaderData, newcap >> EFI_PAGE_SHIFT, &addr))) {
                if (buf) { bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf, cap >> EFI_PAGE_SHIFT); }
                f->Close(f); root->Close(root);
                return EFI_UNSUPPORTED;
            }
            if (buf) {
                bs->CopyMem((void *)(UINTN)addr, buf, total);
                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf, cap >> EFI_PAGE_SHIFT);
            }
            buf = (UINT8 *)(UINTN)addr;
            cap = newcap;
        }
        sz = cap - total;
        stt = f->Read(f, &sz, buf + total);
        if (EFI_ERROR(stt)) {
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf, cap >> EFI_PAGE_SHIFT);
            f->Close(f); root->Close(root);
            return stt;
        }
        if (sz == 0) { break; }
        total += sz;
    }
    f->Close(f);
    root->Close(root);
    if (total == 0) {
        if (buf) { bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf, cap >> EFI_PAGE_SHIFT); }
        return EFI_UNSUPPORTED;
    }
    *out_buf = buf;
    *out_size = total;
    if (out_cap) { *out_cap = cap; }
    return EFI_SUCCESS;
}

/* Parse Mach-O; on success entry/physbase/span describe the load. */
static int macho_layout(const UINT8 *data, UINTN size, UINT64 *virt_base_out,
                        UINT64 *span_out, UINT64 *entry_off_out)
{
    const mach_header_64_t *mh = (const mach_header_64_t *)data;
    UINT64 lo = ~0ULL, hi = 0, entryoff = 0, unix_pc = 0;
    int have_text = 0, have_unix = 0;
    UINTN i, off;
    if (size < sizeof(mach_header_64_t) || mh->magic != MH_MAGIC_64 ||
        mh->cputype != CPU_TYPE_ARM64 ||
        (mh->filetype != MH_EXECUTE && mh->filetype != MH_FILESET)) {
        loader_log(LOG_ERROR, "not an arm64 MH_EXECUTE/MH_FILESET Mach-O (magic 0x%x type %u)",
                   (unsigned)mh->magic, (unsigned)mh->filetype);
        return 0;
    }
    off = sizeof(mach_header_64_t);
    for (i = 0; i < mh->ncmds; i++) {
        const UINT32 *cmd = (const UINT32 *)(data + off);
        UINT32 c = cmd[0], cs = cmd[1];
        if (cs < 8 || off + cs > size) {
            loader_log(LOG_ERROR, "Mach-O load command %u out of bounds", (unsigned)i);
            return 0;
        }
        if (c == LC_SEGMENT_64) {
            const segment_command_64_t *seg = (const segment_command_64_t *)(data + off);
            if (seg->vmsize == 0) { off += cs; continue; }
            /* __PAGEZERO (vmaddr 0, filesize 0) is a guard reservation, not
             * loadable content; including it would balloon the span by 4 GiB. */
            if (seg->vmaddr == 0 && seg->filesize == 0) { off += cs; continue; }
            if (seg->filesize > seg->vmsize || seg->fileoff + seg->filesize > size) {
                loader_log(LOG_ERROR, "segment %s extent past end of payload", seg->segname);
                return 0;
            }
            if (seg->vmaddr < lo) { lo = seg->vmaddr; }
            if (seg->vmaddr + seg->vmsize > hi) { hi = seg->vmaddr + seg->vmsize; }
            if (seg->segname[0] == '_' && seg->segname[1] == '_') { have_text = 1; }
        } else if (c == LC_MAIN) {
            entryoff = ((const entry_point_command_t *)(data + off))->entryoff;
        } else if (c == LC_UNIXTHREAD && !have_unix) {
            /* XNU kernels carry LC_UNIXTHREAD only (verified on
             * kernel.release.bcm2837: flavor 6, count 68, pc in
             * __TEXT_EXEC). Fall back to its pc when no LC_MAIN. */
            if (cs >= UNIXTHREAD_PC_CMD_OFF + 8) {
                const UINT32 *fl = (const UINT32 *)(data + off + 8);
                if (fl[0] == ARM_THREAD_STATE64_FLAVOR && fl[1] * 4 >= 264) {
                    unix_pc = *(const UINT64 *)(data + off + UNIXTHREAD_PC_CMD_OFF);
                    have_unix = 1;
                }
            }
        }
        off += cs;
    }
    if (lo == ~0ULL || !have_text) {
        loader_log(LOG_ERROR, "Mach-O has no loadable segments");
        return 0;
    }
    if (!entryoff && have_unix) {
        /* Convert pc (VM addr) to a file offset via its segment. */
        UINTN i2;
        off = sizeof(mach_header_64_t);
        for (i2 = 0; i2 < mh->ncmds; i2++) {
            const UINT32 *cmd = (const UINT32 *)(data + off);
            UINT32 c = cmd[0], cs = cmd[1];
            if (c == LC_SEGMENT_64) {
                const segment_command_64_t *seg = (const segment_command_64_t *)(data + off);
                if (seg->filesize && unix_pc >= seg->vmaddr &&
                    unix_pc < seg->vmaddr + seg->filesize) {
                    entryoff = seg->fileoff + (unix_pc - seg->vmaddr);
                    break;
                }
            }
            off += cs;
        }
        if (!entryoff) {
            loader_log(LOG_ERROR, "Mach-O LC_UNIXTHREAD pc 0x%llx in no file-backed segment",
                       (unsigned long long)unix_pc);
            return 0;
        }
        loader_log(LOG_INFO, "Mach-O entry from LC_UNIXTHREAD pc=0x%llx fileoff=0x%llx",
                   (unsigned long long)unix_pc, (unsigned long long)entryoff);
    }
    if (!entryoff) {
        loader_log(LOG_ERROR, "Mach-O LC_MAIN and LC_UNIXTHREAD entry missing (BOOT-CONTRACT §3)");
        return 0;
    }
    *virt_base_out = lo;
    *span_out = hi - lo;
    *entry_off_out = entryoff;
    return 1;
}

/* Copy segments from payload to dest phys; entry phys resolved from entryoff. */
static UINT64 macho_copy_and_entry(EFI_BOOT_SERVICES *bs, const UINT8 *data, UINTN size,
                                   UINT64 phys_base, UINT64 virt_base, UINT64 entryoff)
{
    const mach_header_64_t *mh = (const mach_header_64_t *)data;
    UINTN off = sizeof(mach_header_64_t);
    UINTN i;
    UINT64 entry = 0;
    for (i = 0; i < mh->ncmds; i++) {
        const UINT32 *cmd = (const UINT32 *)(data + off);
        UINT32 c = cmd[0], cs = cmd[1];
        if (c == LC_SEGMENT_64) {
            const segment_command_64_t *seg = (const segment_command_64_t *)(data + off);
            if (seg->vmaddr == 0 && seg->filesize == 0) { off += cs; continue; } /* __PAGEZERO */
            UINT64 dst = phys_base + (seg->vmaddr - virt_base);
            if (seg->filesize) {
                bs->CopyMem((void *)(UINTN)dst, data + seg->fileoff, (UINTN)seg->filesize);
            }
            if (seg->vmsize > seg->filesize) {
                bs->SetMem((void *)(UINTN)(dst + seg->filesize), (UINTN)(seg->vmsize - seg->filesize), 0);
            }
            if (entryoff >= seg->fileoff && entryoff < seg->fileoff + seg->filesize) {
                entry = dst + (entryoff - seg->fileoff);
            }
        }
        off += cs;
    }
    (void)size;
    return entry;
}

/* Find a conventional region for [phys, phys+need); returns aligned base or 0.
 * Also returns ram_end (top of usable RAM) via ram_end_out. */
static UINT64 find_load_base(EFI_BOOT_SERVICES *bs, UINT64 need, UINT64 *ram_end_out,
                             UINT64 *mem_actual_out)
{
    UINTN mapsize = 0, descsize = 0, key = 0, off;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    UINT64 best = 0, ram_end = 0, mem_actual = 0;
    bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 4 * descsize;
    if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map)) ||
        EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
        if (map) { bs->FreePool(map); }
        return 0;
    }
    for (off = 0; off < mapsize; off += descsize) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
        UINT64 s0 = d->PhysicalStart, e0 = s0 + d->NumberOfPages * EFI_PAGE_SIZE;
        if (d->Attribute & EFI_MEMORY_RUNTIME) { continue; }
        if (d->Type == EfiConventionalMemory || d->Type == EfiLoaderCode ||
            d->Type == EfiLoaderData || d->Type == EfiBootServicesCode ||
            d->Type == EfiBootServicesData) {
            if (e0 > ram_end) { ram_end = e0; }
            mem_actual += d->NumberOfPages * EFI_PAGE_SIZE;
        }
        if (d->Type != EfiConventionalMemory) { continue; }
        s0 = round_up(s0 < KERNEL_MIN_PHYS ? KERNEL_MIN_PHYS : s0, 0x200000ULL);
        if (e0 > s0 && e0 - s0 >= need) { best = s0; break; }
    }
    bs->FreePool(map);
    *ram_end_out = ram_end;
    if (mem_actual_out) { *mem_actual_out = mem_actual; }
    return best;
}

/* ---- Apple DT builder (contract §6) ---- */
static UINT8 *gDtBuf;
static UINT8 *gDtP;
#define WU32(x) do { *(UINT32 *)gDtP = (UINT32)(x); gDtP += 4; } while (0)
static void wname(const char *nm)
{
    UINTN i;
    for (i = 0; i < 32; i++) { gDtP[i] = 0; }
    for (i = 0; nm[i] && i < 31; i++) { gDtP[i] = (UINT8)nm[i]; }
    gDtP += 32;
}
static void wprop_bytes(const char *nm, const void *v, UINTN len)
{
    UINTN i;
    const UINT8 *b = (const UINT8 *)v;
    wname(nm);
    *(UINT32 *)gDtP = (UINT32)len; gDtP += 4;
    for (i = 0; i < len; i++) { gDtP[i] = b[i]; }
    gDtP += (len + 3) & ~(UINTN)3;
}
static void wprop_str(const char *nm, const char *s)
{
    UINTN n = 0;
    while (s[n]) { n++; }
    wprop_bytes(nm, s, n + 1);
}
static void wprop_u64(const char *nm, UINT64 v) { wprop_bytes(nm, &v, 8); }
static void wprop_u32(const char *nm, UINT32 v) { wprop_bytes(nm, &v, 4); }
static void wprop_reg2(const char *nm, UINT64 a0, UINT64 a1) { UINT64 r[2]; r[0] = a0; r[1] = a1; wprop_bytes(nm, r, sizeof(r)); }

/* Lane A2d: count GICR frames by TYPER.Last (bit4) so the DT can
 * publish the real redistributor region/cpu count for -smp N. Plain
 * ldr/str only (HVF ISV rule). Bounded: 8 frames max; reads past the
 * QEMU region return 0 (unimplemented MMIO), never a Last bit, so the
 * scan terminates. Fallback (no Last seen, e.g. TYPER reads 0 under
 * HVF): publish 1 frame / 1 cpu; the SMP probe still discovers CPUs
 * via PSCI CPU_ON attempts. Waking a frame here is idempotent. */
#define GICR_SCAN_BASE   0x080A0000ULL /* QEMU 11 virt memmap (see contract §6) */
#define GICR_FRAME_STRIDE 0x20000ULL
#define GICR_TYPER_OFF   0x08ULL
#define GICR_WAKER_OFF   0x14ULL
static void scan_gicr_frames(UINT64 *redist_size_out, UINT32 *ncpu_out)
{
    UINT32 i;
    *redist_size_out = GICR_FRAME_STRIDE;
    *ncpu_out = 1;
    for (i = 0; i < 8; i++) {
        UINT64 frame = GICR_SCAN_BASE + (UINT64)i * GICR_FRAME_STRIDE;
        UINT64 ty_pre = mmio_rd64(frame + GICR_TYPER_OFF);
        UINT32 wk_pre = mmio_rd32(frame + GICR_WAKER_OFF);
        UINT32 wk = wk_pre, spins = 1000000;
        UINT64 ty;
        mmio_wr32(frame + GICR_WAKER_OFF, wk_pre & ~(1u << 1));
        while ((wk & (1u << 2)) && --spins) { wk = mmio_rd32(frame + GICR_WAKER_OFF); }
        ty = mmio_rd64(frame + GICR_TYPER_OFF);
        loader_log(LOG_INFO, "GICR scan frame %u typer_pre=0x%llx waker_pre=0x%x typer=0x%llx waker=0x%x",
                   (unsigned)i, (unsigned long long)ty_pre, (unsigned)wk_pre,
                   (unsigned long long)ty, (unsigned)wk);
        if (ty & (1ULL << 4)) { /* Last */
            *redist_size_out = (UINT64)(i + 1) * GICR_FRAME_STRIDE;
            *ncpu_out = i + 1;
            return;
        }
    }
    loader_log(LOG_WARN, "GICR scan: no Last frame in 8; publishing 1 frame/1 cpu (fallback)");
}

static UINT64 build_device_tree(EFI_BOOT_SERVICES *bs, UINT8 *buf, UINT64 cntfrq, UINT64 mpidr,
                                const char *chosen_args, UINTN chosen_len,
                                UINT32 ncpu, UINT64 redist_size)
{
    UINT8 seed[64];
    UINTN i;
    for (i = 0; i < sizeof(seed); i++) { seed[i] = (UINT8)(i * 37u + 11u); }
    /* Randomness beyond this is booter work; seed content is opaque to consumers
     * (pe_gen.c zeroes it in place) so a fixed pattern only hurts entropy, not boot. */
    bs->SetMem(buf, (UINTN)BD_DT_CAP, 0);
    gDtBuf = buf; gDtP = buf;
    /* root: name, compatible; children: chosen, cpus, arm-io, psci, pci */
    WU32(2); WU32(5);
    wprop_str("name", "");
    wprop_str("compatible", "qemu-virt");
    /* chosen (firmware-version: read by pe_init.c on /chosen) */
    WU32(4); WU32(1);
    wprop_str("name", "chosen");
    wprop_bytes("boot-args", chosen_args, chosen_len + 1);
    wprop_bytes("random-seed", seed, sizeof(seed));
    wprop_str("firmware-version", "ravynOS BOOTAA64");
    /* memory-map (required: arm_vm_prot_init asserts it exists, arm64/arm_vm_init.c:1069) */
    WU32(1); WU32(0);
    wprop_str("name", "memory-map");
    /* cpus (lane A2d: ncpu from the GICR frame scan; secondary reg
     * affinities provisional sequential, contract §6/§8) */
    if (ncpu < 1) { ncpu = 1; }
    /* A1c proposal 1: cap published cpus at the BCM2837 kernel's
     * CPU_COUNT (4); redist_size still publishes the full scan so
     * pe_gicv3 programs every frame. Raise with the kernel SMP build. */
    if (ncpu > 4) { ncpu = 4; }
    WU32(1); WU32(ncpu);
    wprop_str("name", "cpus");
    { UINT32 ci;
      for (ci = 0; ci < ncpu; ci++) {
        WU32(5); WU32(0);
        wprop_str("name", "cpu");
        wprop_str("state", ci == 0 ? "running" : "idle");
        wprop_u64("reg", ci == 0 ? mpidr : ((mpidr & ~0xffULL) | (UINT64)ci));
        wprop_u64("timebase-frequency", cntfrq);
        wprop_u64("clock-frequency", cntfrq);
      }
    }
    /* arm-io */
    { UINT64 r[2]; r[0] = 0; r[1] = 0; WU32(4); WU32(3);
      wprop_str("name", "arm-io");
      wprop_str("device_type", "qemu-virt-io");
      wprop_bytes("ranges", r, sizeof(r));
      wprop_str("compatible", "arm-io");
    }
    /* uart0 (interrupt-parent=1: GIC phandle, A1d.md loader DT fix) */
    WU32(6); WU32(0);
    wprop_str("name", "uart0");
    wprop_str("compatible", "arm,pl011");
    wprop_reg2("reg", PL011_BASE, 0x1000ULL);
    wprop_u32("interrupts", 33);
    wprop_u32("interrupt-parent", 1);
    wprop_str("boot-console", "");
    /* interrupt-controller (GICv3). #interrupt-cells/#address-cells/
     * AAPL,phandle register it as an interrupt parent in IOKit's
     * AddPHandle (IODeviceTreeSupport.cpp); without them
     * IODeviceTreeAlloc loops forever (A1d.md). */
    { UINT64 r[4]; r[0] = 0x08000000ULL; r[1] = 0x10000ULL; r[2] = 0x080A0000ULL; r[3] = redist_size; /* n RD(64K)+SGI(64K) frames */
      WU32(7); WU32(0);
      wprop_str("name", "interrupt-controller");
      wprop_str("interrupt-controller", "master");
      wprop_str("compatible", "arm,gic-v3");
      wprop_bytes("reg", r, sizeof(r));
      wprop_u32("#interrupt-cells", 1);
      wprop_u32("#address-cells", 0);
      wprop_u32("AAPL,phandle", 1);
    }
    /* timer (interrupt-parent=1: GIC phandle, A1d.md loader DT fix) */
    { UINT32 irqs[4]; irqs[0] = 30; irqs[1] = 27; irqs[2] = 26; irqs[3] = 29;
      WU32(5); WU32(0);
      wprop_str("name", "timer");
      wprop_str("device_type", "timer");
      wprop_str("compatible", "arm,armv8-timer");
      wprop_bytes("interrupts", irqs, sizeof(irqs));
      wprop_u32("interrupt-parent", 1);
    }
    /* psci (lane A2d; QEMU virt conduit HVC — confirmed by the SMP
     * probe PSCI_VERSION/CPU_ON returns, contract §6) */
    WU32(3); WU32(0);
    wprop_str("name", "psci");
    wprop_str("compatible", "arm,psci-0.2");
    wprop_str("method", "hvc");
    /* pci (root child, lane A2f per A7.md §5): QEMU virt GPEX host
     * bridge. ECAM 0x4010000000/0x10000000 is exact for -m 2G,
     * highmem=on (A7.md §1; probe-proved cycle73). mmio64-reg omitted:
     * present only if the host PA space reaches 0x8000000000 (A7 §7
     * INFO_NEEDED); the bridge falls back to no MMIO64 range.
     * interrupt-map is the ravyn 5xu64 encoding the bridge parser
     * expects ({bus,dev,fn,pin,GIC INTID}); INTID = 35 +
     * ((pin-1+dev) % 4) per QEMU virt.c create_pcie_irq_map (A7 §5),
     * e.g. AHCI dev2 fn0 pin1 -> INTID 37. Slots 0-7, fn0, pins 1-4. */
    { UINT64 map[32 * 5]; UINTN n = 0; UINT32 dev, pin;
      for (dev = 0; dev < 8; dev++)
        for (pin = 1; pin <= 4; pin++) {
            map[n++] = 0; map[n++] = dev; map[n++] = 0; map[n++] = pin;
            map[n++] = 35 + ((pin - 1 + dev) & 3u);
        }
      WU32(7); WU32(0);
      wprop_str("name", "pci");
      wprop_str("compatible", "pci-host-ecam-generic");
      wprop_reg2("reg", 0x4010000000ULL, 0x10000000ULL);
      wprop_reg2("mmio32-reg", 0x10000000ULL, 0x2eff0000ULL);
      wprop_reg2("pio-reg", 0x3eff0000ULL, 0x00010000ULL);
      wprop_bytes("interrupt-map", map, sizeof(map));
      wprop_str("interrupt-controller-name", "interrupt-controller");
    }
    return (UINT64)(gDtP - gDtBuf);
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st)
{
    EFI_BOOT_SERVICES *bs = st ? st->BootServices : 0;
    EFI_LOADED_IMAGE_PROTOCOL *loaded = 0;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    void *payload = 0;
    UINTN payload_size = 0;
    UINT64 virt_base = 0, span = 0, entryoff = 0, cntfrq, mpidr;
    UINT64 phys_base = 0, ram_end = 0, entry = 0, dt_len = 0, mem_actual = 0;
    UINT8 *window = 0;
    EFI_PHYSICAL_ADDRESS window_phys = 0;
    boot_args_arm64_t *ba;
    char cmdline[ARM64_BOOT_LINE_LENGTH];
    UINTN cmd_i = 0;
    EFI_STATUS stt;
    static EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    static const CHAR16 *const kernel_paths[] = {
        u"\\EFI\\KERNEL", u"\\BOOT\\KERNEL", u"\\EFI\\KERNEL.ELF"
    };
    UINTN ki;

    pl011_init();
    if (st && st->ConOut) { gConsole = st->ConOut; }
    loader_log(LOG_INFO, "BOOTAA64 entry; PL011 at 0x%016llx", (UINT64)PL011_BASE);
    loader_log(LOG_INFO, "firmware vendor revision 0x%x", st ? (unsigned)st->FirmwareRevision : 0u);

    if (!bs) { loader_log(LOG_FATAL, "no BootServices table"); return EFI_UNSUPPORTED; }
    if (EFI_ERROR(bs->HandleProtocol(image_handle, &loaded_guid, (void **)&loaded)) || !loaded) {
        loader_log(LOG_ERROR, "LoadedImage protocol missing");
        return EFI_UNSUPPORTED;
    }
    if (EFI_ERROR(bs->HandleProtocol(loaded->DeviceHandle, &sfs_guid, (void **)&fs)) || !fs) {
        loader_log(LOG_ERROR, "SimpleFileSystem missing on boot volume");
        return EFI_UNSUPPORTED;
    }
    gFs = fs;

    /* Optional ESP \boot-args tokens. */
    {
        void *argbuf = 0;
        UINTN argsz = 0, argcap = 0;
        if (!EFI_ERROR(read_file(bs, fs, u"\\boot-args", &argbuf, &argsz, &argcap))) {
            UINTN n = argsz < sizeof(gBootArgsFile) - 1 ? argsz : sizeof(gBootArgsFile) - 1;
            UINTN i;
            for (i = 0; i < n; i++) {
                char c = ((const char *)argbuf)[i];
                if (c == '\r' || c == '\n' || c == '\t') { c = ' '; }
                gBootArgsFile[i] = c;
            }
            gBootArgsFileLen = n;
            gBootArgsFile[n] = 0;
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)argbuf, argcap >> EFI_PAGE_SHIFT);
            loader_log(LOG_INFO, "ESP boot-args: %s", gBootArgsFile);
        }
    }

    cntfrq = rd_cntfrq();
    mpidr = rd_mpidr();
    loader_log(LOG_INFO, "cntfrq_el0=%llu mpidr=0x%016llx", cntfrq, mpidr);
    loader_log(LOG_INFO, "RAVYNOS-LOADER-OK64");

    /* Kernel payload (optional for loader-only bringup). */
    for (ki = 0; ki < sizeof(kernel_paths) / sizeof(kernel_paths[0]); ki++) {
        if (!EFI_ERROR(read_file(bs, fs, kernel_paths[ki], &payload, &payload_size, 0))) {
            loader_log(LOG_INFO, "kernel payload %llu bytes from ESP path %u", (UINT64)payload_size, (unsigned)ki);
            break;
        }
        payload = 0; payload_size = 0;
    }
    if (!payload) {
        loader_log(LOG_WARN, "no kernel payload on ESP; loader-only mode, returning to firmware");
        blackbox_flush_to_esp();
        return EFI_SUCCESS;
    }
    if (!macho_layout((const UINT8 *)payload, payload_size, &virt_base, &span, &entryoff)) {
        loader_log(LOG_ERROR, "refusing kernel payload; see above");
        blackbox_flush_to_esp();
        return EFI_UNSUPPORTED;
    }
    loader_log(LOG_INFO, "kernel virtBase=0x%016llx span=%llu bytes entryoff=0x%llx",
               virt_base, span, entryoff);

    phys_base = find_load_base(bs, round_up(span, EFI_PAGE_SIZE) + BD_WINDOW_SIZE + BOOTKSTACK_SIZE + 0x100000ULL, &ram_end, &mem_actual);
    if (!phys_base) {
        loader_log(LOG_ERROR, "no conventional RAM window for kernel+bootdata (need %llu bytes, ram_end 0x%016llx)",
                   round_up(span, EFI_PAGE_SIZE) + BD_WINDOW_SIZE + BOOTKSTACK_SIZE + 0x100000ULL, ram_end);
        blackbox_flush_to_esp();
        return EFI_UNSUPPORTED;
    }
    {
        EFI_PHYSICAL_ADDRESS a = phys_base;
        UINT64 pages = (round_up(span, EFI_PAGE_SIZE) + BD_WINDOW_SIZE + BOOTKSTACK_SIZE) >> EFI_PAGE_SHIFT;
        if (EFI_ERROR(bs->AllocatePages(2 /*AllocateAddress*/, EfiLoaderData, (UINTN)pages, &a)) || a != phys_base) {
            loader_log(LOG_ERROR, "cannot reserve kernel range at 0x%016llx", phys_base);
            blackbox_flush_to_esp();
            return EFI_UNSUPPORTED;
        }
    }
    entry = macho_copy_and_entry(bs, (const UINT8 *)payload, payload_size, phys_base, virt_base, entryoff);
    window_phys = phys_base + round_up(span, EFI_PAGE_SIZE);
    window = (UINT8 *)(UINTN)window_phys;
    bs->SetMem(window, (UINTN)BD_WINDOW_SIZE, 0);

    {
        const char *def = "-v debug=0x8";
        while (def[cmd_i] && cmd_i < sizeof(cmdline) - 1) { cmdline[cmd_i] = def[cmd_i]; cmd_i++; }
        if (gBootArgsFileLen && cmd_i < sizeof(cmdline) - 1) { cmdline[cmd_i++] = ' '; }
        { UINTN j = 0; while (j < gBootArgsFileLen && cmd_i < sizeof(cmdline) - 1) { cmdline[cmd_i++] = gBootArgsFile[j++]; } }
        cmdline[cmd_i] = 0;
    }

    { UINT64 redist_sz; UINT32 ncpu_found;
      scan_gicr_frames(&redist_sz, &ncpu_found);
      dt_len = build_device_tree(bs, window, cntfrq, mpidr, cmdline, cmd_i,
                                 ncpu_found, redist_sz);
    }
    loader_log(LOG_INFO, "DT built %llu bytes at 0x%016llx", dt_len, window_phys);
    loader_log(LOG_NOTE, "DT bytes %llu (detail in contract §6)", dt_len);

    ba = (boot_args_arm64_t *)(void *)(window + BD_BA_OFF);
    bs->SetMem(ba, sizeof(*ba), 0);
    ba->Revision = 1;
    ba->Version = 2;
    ba->virtBase = virt_base;
    ba->physBase = phys_base;
    ba->memSize = (ram_end > phys_base) ? (ram_end - phys_base) : 0;
    ba->topOfKernelData = window_phys + BD_WINDOW_SIZE;
    ba->deviceTreeP = (UINT64)(UINTN)window;
    ba->deviceTreeLength = (UINT32)dt_len;
    /* A1c proposal 2: sum of usable EFI RAM (was ram_end - 0x40000000). */
    ba->memSizeActual = mem_actual ? mem_actual : ba->memSize;
    { UINTN i; for (i = 0; i <= cmd_i; i++) { ba->CommandLine[i] = cmdline[i]; } }
    loader_log(LOG_INFO, "handoff: kernel phys 0x%016llx entry 0x%016llx boot_args 0x%016llx cmdline=%s",
               phys_base, entry, (UINT64)(UINTN)ba, ba->CommandLine);
    loader_log(LOG_INFO, "RAVYNOS-KERNEL-LOAD64 phys=0x%llx entry=0x%llx", phys_base, entry);

    blackbox_flush_to_esp();

    /* ExitBootServices with fresh key; retry once (UEFI spec practice). */
    {
        int attempt;
        UINT64 boot_stack_top = ba->topOfKernelData + BOOTKSTACK_SIZE;
        for (attempt = 0; attempt < 2; attempt++) {
            UINTN mapsize = 0, descsize = 0, key = 0;
            UINT32 descver = 0;
            EFI_MEMORY_DESCRIPTOR *map = 0;
            bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
            mapsize += 4 * descsize;
            if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map)) ||
                EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
                loader_log(LOG_ERROR, "handoff: final GetMemoryMap failed");
                if (map) { bs->FreePool(map); }
                return EFI_UNSUPPORTED;
            }
            loader_log(LOG_INFO, "handoff: ExitBootServices (attempt %d)...", attempt + 1);
            stt = bs->ExitBootServices(image_handle, key);
            if (!EFI_ERROR(stt)) {
                /* BootServices are gone: no BS calls from here on; the
                 * map pool allocation is simply abandoned. */
                UINT64 ba_phys = (UINT64)(UINTN)ba;
                gBootServicesGone = 1;
                gMirrorConOut = 0;
                ravyn_handoff_arm64(ba_phys, entry, boot_stack_top);
                for (;;) { __asm__ volatile("wfi"); }
            }
            if (map) { bs->FreePool(map); }
            loader_log(LOG_WARN, "handoff: ExitBootServices refused (0x%llx), retrying", (UINT64)stt);
        }
        loader_log(LOG_FATAL, "handoff: ExitBootServices failed after retries");
        return EFI_UNSUPPORTED;
    }
}
