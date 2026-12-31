/*
 * EdenOS AArch64 UEFI loader (lane A2) -- Docs/arm64/BOOT-CONTRACT.md.
 *
 * Port of uefi_stub.c (x86_64) to AArch64/QEMU virt: PL011 MMIO console at
 * 0x09000000 replaces the 16550, EFIAPI is empty (AAPCS64), and the payload
 * is an arm64 Mach-O handed the arm64 boot_args (pexpert/arm64/boot.h)
 * plus an Apple device tree built from the live EFI memory map.
 * The [loader] log format and the D3 black box (\eden\loader.log on the
 * ESP, flushed before ExitBootServices) are unchanged from uefi_stub.c.
 *
 * Build: ./build-arm64.sh   (zig cc, or clang + lld-link -machine:arm64)
 * Entry symbol EfiMain, same rationale as uefi_stub.c.
 */
#include "edenboot_common.h"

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
    UINT16 ScanCode;
    CHAR16 UnicodeChar;
} EFI_INPUT_KEY;

typedef struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL EFI_SIMPLE_TEXT_INPUT;
struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_INPUT *This, UINT8 ExtendedVerification);
    EFI_STATUS (EFIAPI *ReadKeyStroke)(EFI_SIMPLE_TEXT_INPUT *This, EFI_INPUT_KEY *Key);
    EFI_EVENT WaitForKey;
};

typedef struct {
    EFI_TABLE_HEADER Hdr;
    CHAR16 *FirmwareVendor; UINT32 FirmwareRevision; UINT32 Pad0;
    EFI_HANDLE ConsoleInHandle; EFI_SIMPLE_TEXT_INPUT *ConIn;
    EFI_HANDLE ConsoleOutHandle; EFI_SIMPLE_TEXT_OUTPUT *ConOut;
    EFI_HANDLE StandardErrorHandle; EFI_SIMPLE_TEXT_OUTPUT *StdErr;
    void *RuntimeServices; EFI_BOOT_SERVICES *BootServices;
    UINTN NumberOfTableEntries; void *ConfigurationTable;
} EFI_SYSTEM_TABLE;

/* UEFI 2.10 §8 Runtime Services table layout (GetTime, GetVariable,
 * SetVariable, ResetSystem). */
typedef struct {
    UINT16 Year; UINT8 Month; UINT8 Day; UINT8 Hour; UINT8 Minute; UINT8 Second;
    UINT8 Pad1; UINT32 Nanosecond; UINT16 TimeZone; UINT8 Daylight; UINT8 Pad2;
} EFI_TIME;
typedef struct { UINT32 Resolution; UINT32 Accuracy; UINT8 SetsToZero; } EFI_TIME_CAPABILITIES;
#define EFI_VARIABLE_NON_VOLATILE       0x00000001u
#define EFI_VARIABLE_BOOTSERVICE_ACCESS 0x00000002u
#define EFI_VARIABLE_RUNTIME_ACCESS     0x00000004u
#define EFI_RESET_COLD                  0
typedef struct {
    EFI_TABLE_HEADER Hdr;
    EFI_STATUS (EFIAPI *GetTime)(EFI_TIME *Time, EFI_TIME_CAPABILITIES *Capabilities);
    void *SetTime;
    void *GetWakeupTime;
    void *SetWakeupTime;
    void *SetVirtualAddressMap;
    void *ConvertPointer;
    EFI_STATUS (EFIAPI *GetVariable)(const CHAR16 *VariableName, EFI_GUID *VendorGuid,
                                     UINT32 *Attributes, UINTN *DataSize, void *Data);
    void *GetNextVariableName;
    EFI_STATUS (EFIAPI *SetVariable)(const CHAR16 *VariableName, EFI_GUID *VendorGuid,
                                     UINT32 Attributes, UINTN DataSize, const void *Data);
    void *GetNextHighMonotonicCount;
    void (EFIAPI *ResetSystem)(int ResetType, EFI_STATUS ResetStatus,
                               UINTN DataSize, void *ResetData);
} EFI_RUNTIME_SERVICES;
_Static_assert(sizeof(EFI_TIME) == 16, "EFI_TIME layout (UEFI 2.x §8.3)");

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
    EFI_STATUS (EFIAPI *GetInfo)(EFI_FILE *This, EFI_GUID *InformationType, UINTN *BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *SetInfo)(EFI_FILE *This, EFI_GUID *InformationType, UINTN BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *Flush)(EFI_FILE *This);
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
#define PL011_BASE_FALLBACK 0x09000000ULL /* documented QEMU-virt fallback (contract §2) */
#define PL011_DR_OFF   0x00ULL
#define PL011_FR_OFF   0x18ULL
#define PL011_CR_OFF   0x30ULL
#define PL011_LCRH_OFF 0x2CULL
#define FR_TXFF    (1u << 5)

/* Lane X3: the loader console UART address is firmware-discovered (ACPI SPCR
 * or firmware FDT) before the first [loader] line; 0x09000000 is only the
 * logged last-resort fallback. gPl011Usable stays 0 when the firmware
 * describes a non-PL011 UART: the ConOut mirror then carries the log. */
static UINT64 gPl011Base = PL011_BASE_FALLBACK;
static int gPl011Usable = 1;
static UINT64 gUart16550Base = 0;
static UINT8 gUart16550Shift = 0;
static int gUart16550Usable = 0;

static inline UINT32 pl011_rd32(UINT64 off)
{
    UINT32 v;
    UINT64 addr = gPl011Base + off;
    __asm__ volatile ("ldr %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline void pl011_wr32(UINT64 off, UINT32 v)
{
    UINT64 addr = gPl011Base + off;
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

/* fw_cfg MMIO (lane X7): selector is a 16-bit write at base+8, data a
 * byte-stream read window at base+0 (QEMU hw/nvram/fw_cfg.c,
 * fw_cfg_init_mem_dma: ctl at base+8, data at base). Plain
 * single-register forms only (same HVF ISV rule as PL011 above). */
static inline UINT8 fw_rd8(UINT64 addr)
{
    UINT8 v;
    __asm__ volatile ("ldrb %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline void fw_wr16(UINT64 addr, UINT16 v)
{
    __asm__ volatile ("strh %w1, [%0]" :: "r"(addr), "r"((UINT32)v) : "memory");
}

static EFI_SIMPLE_TEXT_OUTPUT *gConsole = 0;
static int gBootServicesGone = 0;
static int gMirrorConOut = 1;
static EFI_SIMPLE_FILE_SYSTEM *gFs = 0;

static void pl011_init(void)
{
    if (!gPl011Usable) {
        return;
    }
    /* Leave EDK2/QEMU baud setup alone (contract §8); just enable TX/RX. */
    pl011_wr32(PL011_LCRH_OFF, 0x70); /* 8n1, FIFOs off (poll on TXFF) */
    pl011_wr32(PL011_CR_OFF, 0x301);  /* UARTEN | TXE | RXE */
}
static inline UINT8 uart16550_rd(UINT64 reg)
{
    UINT64 addr = gUart16550Base + (reg << gUart16550Shift);
    if (gUart16550Shift >= 2) {
        return (UINT8)mmio_rd32(addr);
    }
    return fw_rd8(addr);
}
static inline void uart16550_wr(UINT64 reg, UINT8 v)
{
    UINT64 addr = gUart16550Base + (reg << gUart16550Shift);
    if (gUart16550Shift >= 2) {
        mmio_wr32(addr, (UINT32)v);
    } else {
        __asm__ volatile ("strb %w1, [%0]" :: "r"(addr), "r"((UINT32)v) : "memory");
    }
}
static void uart16550_putc(char c)
{
    UINT64 spin = 1000000;
    if (!gUart16550Usable || !gUart16550Base) {
        return;
    }
    while (!(uart16550_rd(5) & 0x20u) && --spin)
        ;
    if (spin) {
        uart16550_wr(0, (UINT8)c);
    }
}
static void pl011_putc(char c)
{
    UINT64 spin = 1000000;
    if (!gPl011Usable) {
        return;
    }
    while ((pl011_rd32(PL011_FR_OFF) & FR_TXFF) && --spin)
        ;
    if (spin) {
        pl011_wr32(PL011_DR_OFF, (UINT32)(UINT8)c);
    }
}
static void serial_putc(char c)
{
    if (gPl011Usable) {
        if (c == '\n') { pl011_putc('\r'); }
        pl011_putc(c);
    } else if (gUart16550Usable) {
        if (c == '\n') { uart16550_putc('\r'); }
        uart16550_putc(c);
    }
}
#define LOADER_LOG_MAX 200
static void console_puts(const char *s)
{
    /* Sized for a full loader_log line: the old 160-wide buffer overflowed
     * its terminator on lines >=158 chars (lane X13 negative control). */
    CHAR16 line[LOADER_LOG_MAX + 3];
    UINTN i = 0;
    if (!gConsole || !gMirrorConOut || gBootServicesGone) {
        return;
    }
    while (*s && i < LOADER_LOG_MAX) {
        if (*s == '\n' && i + 1 < LOADER_LOG_MAX) {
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
    loader_log(LOG_INFO, "blackbox: appending %llu bytes to \\eden\\loader.log", (UINT64)gBlackboxLen);
    gBlackboxFlushed = 1;
    if (EFI_ERROR(gFs->OpenVolume(gFs, &root))) {
        loader_log(LOG_ERROR, "blackbox: OpenVolume failed");
        return;
    }
    if (EFI_ERROR(root->Open(root, &f, u"\\eden\\loader.log",
                             EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0))) {
        EFI_FILE *dir = 0;
        if (!EFI_ERROR(root->Open(root, &dir, u"\\eden",
                                  EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                                  EFI_FILE_DIRECTORY))) {
            dir->Close(dir);
            root->Open(root, &f, u"\\eden\\loader.log",
                       EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
        }
    }
    if (!f) {
        loader_log(LOG_ERROR, "blackbox: open \\eden\\loader.log failed");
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
extern void eden_handoff_arm64(UINT64 boot_args_phys, UINT64 entry_phys, UINT64 stack_top);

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

/* EdenOS loader -> kernel handoff extension (lane X3): immediately after the
 * Apple boot_args in the same boot-data window. Mirrors
 * Kernel/xnu/pexpert/pexpert/arm64/eden_handoff.h (the loader has no kernel
 * headers); the offsets are the contract (BOOT-CONTRACT.md §4). The window is
 * zeroed first, so an older loader leaves magic 0 and the kernel falls back. */
/* The value is shared with the kernel's start.s; change both sides together. */
#define EDEN_HANDOFF_MAGIC   0x48564152u
#define EDEN_HANDOFF_VERSION 1u
#define EDEN_FW_FDT          (1u << 0)
#define EDEN_FW_ACPI         (1u << 1)
#define EDEN_FW_FABRICATED   (1u << 2)
typedef struct {
    UINT32 magic;
    UINT32 version;
    UINT64 early_uart_pa;
    UINT32 fw_source;
    UINT32 reserved;
} eden_handoff_arm64_t;
_Static_assert(sizeof(eden_handoff_arm64_t) == 24, "eden handoff size");
_Static_assert(__builtin_offsetof(eden_handoff_arm64_t, magic) == 0, "handoff magic");
_Static_assert(__builtin_offsetof(eden_handoff_arm64_t, version) == 4, "handoff version");
_Static_assert(__builtin_offsetof(eden_handoff_arm64_t, early_uart_pa) == 8, "handoff uart");
_Static_assert(__builtin_offsetof(eden_handoff_arm64_t, fw_source) == 16, "handoff fw_source");

/* EFI GOP -> boot_args.Video (lane A12 proposal, applied by X3). Walks every
 * GOP handle and keeps the first with a real linear framebuffer (the console
 * splitter advertises a PixelBltOnly virtual mode). Geometry and base are
 * discovered from the protocol; nothing machine-specific is assumed. */
typedef struct {
    UINT32 Version, HorizontalResolution, VerticalResolution, PixelFormat;
    UINT32 RedMask, GreenMask, BlueMask, ReservedMask;
    UINT32 PixelsPerScanLine;
} EFI_GOP_MODE_INFO;
typedef struct {
    UINT32 MaxMode, Mode;
    EFI_GOP_MODE_INFO *Info;
    UINTN SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    UINTN FrameBufferSize;
} EFI_GOP_MODE;
typedef struct EFI_GOP EFI_GOP;
struct EFI_GOP {
    EFI_STATUS (EFIAPI *QueryMode)(EFI_GOP *This, UINT32 ModeNumber,
                                   UINTN *SizeOfInfo, EFI_GOP_MODE_INFO **Info);
    EFI_STATUS (EFIAPI *SetMode)(EFI_GOP *This, UINT32 ModeNumber);
    void *Blt;
    EFI_GOP_MODE *Mode;
};
typedef struct {
    UINT32 SizeOfEdid;
    UINT8 *Edid;
} EFI_EDID_PROTOCOL;
#define EFI_GRAPHICS_PIXEL_BLT_ONLY 3
#define GRAPHICS_MODE_ARM64 1 /* pe_init.c:522 selects graphics iff nonzero */
typedef EFI_STATUS (EFIAPI *LHB_FN)(UINTN, EFI_GUID *, void *, UINTN *, EFI_HANDLE **);

#include "eden_boot_splash.h"

static edenboot_display_info_t gDisplayInfo;
static EFI_GOP *gGopProto = 0;
static eden_splash_t gBootSplash;
static int gBootSplashEnabled = 0;
static int gBootDebugMode = 0;
static edenboot_fw_tables_t gFwTables;

static void discover_gop_arm64(EFI_BOOT_SERVICES *bs)
{
    static EFI_GUID gop_guid = { 0x9042a9de, 0x23dc, 0x4a38,
        { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } };
    static EFI_GUID edid_active_guid = EDENBOOT_EDID_ACTIVE_GUID_INIT;
    static EFI_GUID edid_disc_guid = EDENBOOT_EDID_DISCOVERED_GUID_INIT;
    LHB_FN locate = (LHB_FN)bs->LocateHandleBuffer;
    EFI_HANDLE *hv = 0;
    UINTN nh = 0, i;

    bs->SetMem(&gDisplayInfo, sizeof(gDisplayInfo), 0);
    if (!locate || EFI_ERROR(locate(2 /*ByProtocol*/, &gop_guid, 0, &nh, &hv)) || !hv) {
        return; /* Video stays zeroed: serial-only behavior */
    }
    for (i = 0; i < nh; i++) {
        EFI_GOP *g = 0;
        EFI_EDID_PROTOCOL *edid_proto = 0;
        UINT32 pref_w = 0, pref_h = 0;
        UINT32 best_mode = 0;
        UINT64 best_score = 0;
        int have_best = 0;

        if (EFI_ERROR(bs->HandleProtocol(hv[i], &gop_guid, (void **)&g)) ||
            !g || !g->Mode || !g->Mode->Info) {
            continue;
        }
        if (g->Mode->FrameBufferBase == 0 ||
            g->Mode->Info->PixelFormat == EFI_GRAPHICS_PIXEL_BLT_ONLY) {
            continue;
        }

        /* Query EDID on this GOP handle (active first, then discovered). */
        if (EFI_ERROR(bs->HandleProtocol(hv[i], &edid_active_guid, (void **)&edid_proto)) ||
            !edid_proto || !edid_proto->Edid || edid_proto->SizeOfEdid < 128) {
            edid_proto = 0;
            if (EFI_ERROR(bs->HandleProtocol(hv[i], &edid_disc_guid, (void **)&edid_proto)) ||
                !edid_proto || !edid_proto->Edid || edid_proto->SizeOfEdid < 128) {
                edid_proto = 0;
            }
        }
        if (edid_proto) {
            UINT32 elen = edid_proto->SizeOfEdid;
            if (elen > sizeof(gDisplayInfo.edid)) { elen = (UINT32)sizeof(gDisplayInfo.edid); }
            bs->CopyMem(gDisplayInfo.edid, edid_proto->Edid, elen);
            gDisplayInfo.edid_len = elen;
            if (edenboot_parse_edid_preferred(gDisplayInfo.edid, elen, &pref_w, &pref_h)) {
                gDisplayInfo.edid_pref_w = pref_w;
                gDisplayInfo.edid_pref_h = pref_h;
                loader_log(LOG_INFO, "GOP EDID preferred=%ux%u (%u bytes)",
                           (unsigned)pref_w, (unsigned)pref_h, (unsigned)elen);
            }
        }

        /* Enumerate all GOP modes via QueryMode and pick the best 32-bpp linear mode. */
        if (g->QueryMode && g->Mode->MaxMode > 0 && g->Mode->MaxMode <= 128) {
            UINT32 m;
            for (m = 0; m < g->Mode->MaxMode; m++) {
                EFI_GOP_MODE_INFO *mi = 0;
                UINTN misz = 0;
                if (EFI_ERROR(g->QueryMode(g, m, &misz, &mi)) || !mi) { continue; }
                UINT64 sc = edenboot_score_gop_mode(
                    mi->HorizontalResolution, mi->VerticalResolution,
                    mi->PixelFormat, mi->RedMask, mi->GreenMask, mi->BlueMask,
                    pref_w, pref_h, (m == g->Mode->Mode));
                if (sc > best_score) {
                    best_score = sc;
                    best_mode = m;
                    have_best = 1;
                }
                bs->FreePool(mi);
            }
            if (have_best && best_mode != g->Mode->Mode && g->SetMode) {
                if (!EFI_ERROR(g->SetMode(g, best_mode))) {
                    loader_log(LOG_INFO, "GOP SetMode(%u) -> %ux%u",
                               (unsigned)best_mode,
                               (unsigned)g->Mode->Info->HorizontalResolution,
                               (unsigned)g->Mode->Info->VerticalResolution);
                }
            }
        }

        if (g->Mode->FrameBufferBase != 0 &&
            g->Mode->Info->PixelFormat != EFI_GRAPHICS_PIXEL_BLT_ONLY) {
            UINT32 w = g->Mode->Info->HorizontalResolution;
            UINT32 h = g->Mode->Info->VerticalResolution;
            UINT32 pitch = g->Mode->Info->PixelsPerScanLine;
            if (w == 0 || h == 0 || pitch == 0) {
                continue;
            }
            gDisplayInfo.valid = 1;
            gGopProto = g;
            gDisplayInfo.fb_base = (UINT64)g->Mode->FrameBufferBase;
            gDisplayInfo.fb_size = (UINT64)g->Mode->FrameBufferSize;
            gDisplayInfo.width = w;
            gDisplayInfo.height = h;
            gDisplayInfo.pitch = pitch;
            gDisplayInfo.row_bytes = pitch * 4u;
            edenboot_fill_pixel_format(&gDisplayInfo, g->Mode->Info->PixelFormat,
                                       g->Mode->Info->RedMask, g->Mode->Info->GreenMask,
                                       g->Mode->Info->BlueMask, g->Mode->Info->ReservedMask);
            loader_log(LOG_INFO, "GOP framebuffer base=0x%016llx size=%llu geometry=%ux%u pitch=%u fmt=%s",
                       gDisplayInfo.fb_base, gDisplayInfo.fb_size,
                       (unsigned)w, (unsigned)h, (unsigned)pitch,
                       gDisplayInfo.pixel_format_name);
            break;
        }
    }
    bs->FreePool(hv);
    if (!gDisplayInfo.valid) {
        loader_log(LOG_WARN, "GOP has no linear framebuffer; boot_args.Video left zeroed");
    }
}

static void fill_video_from_gop_arm64(boot_args_arm64_t *ba)
{
    if (!gDisplayInfo.valid || !gDisplayInfo.fb_base) {
        return;
    }
    ba->Video.v_display  = (gBootSplashEnabled && gBootDebugMode) ? 2 : GRAPHICS_MODE_ARM64;
    ba->Video.v_baseAddr = gDisplayInfo.fb_base;
    ba->Video.v_rowBytes = (UINT64)gDisplayInfo.row_bytes;
    ba->Video.v_width    = gDisplayInfo.width;
    ba->Video.v_height   = gDisplayInfo.height;
    ba->Video.v_depth    = 32; /* pe_init decodes rotate/scale from the upper bits */
}

#define BD_WINDOW_SIZE 0x20000ULL  /* DT 64K + boot_args 4K + slack, page aligned */
#define BD_DT_CAP      0x10000ULL
#define BD_BA_OFF      0x10000ULL
#define BOOTKSTACK_SIZE 0x10000ULL
#define KERNEL_RAM_MIN_OFFSET (32ULL << 20) /* lowest 2 MiB-aligned >= ram_base + 32 MiB */
#define MAX_KERNEL_PAYLOAD (128u << 20)
#define MAX_BOOT_CPUS 128u

static char gBootArgsFile[ARM64_BOOT_LINE_LENGTH];
static UINTN gBootArgsFileLen;

static UINT64 rd_cntfrq(void) { UINT64 v; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v; }
static UINT64 rd_mpidr(void) { UINT64 v; __asm__ volatile("mrs %0, mpidr_el1" : "=r"(v)); return v; }
static UINT64 round_up(UINT64 v, UINT64 a) { return (v + a - 1) & ~(a - 1); }

static int is_leap_year(UINT32 y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

/* EFI_TIME -> Unix UTC seconds; 0 for an implausible date. TimeZone is the
 * UEFI offset-from-UTC in minutes (0x07ff = unspecified, which is what
 * QEMU/EDK2's PL031-backed clock returns: treat it as UTC). */
static UINT64 efi_time_to_unix(const EFI_TIME *t)
{
    static const UINT8 mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    UINT64 days = 0;
    UINT32 y, m;
    int tz;
    if (t->Year < 1970 || t->Year > 2200 || t->Month < 1 || t->Month > 12 ||
        t->Day < 1 || t->Day > 31 || t->Hour > 23 || t->Minute > 59 || t->Second > 60) {
        return 0;
    }
    for (y = 1970; y < t->Year; y++) { days += is_leap_year(y) ? 366 : 365; }
    for (m = 1; m < t->Month; m++) { days += mdays[m - 1] + (m == 2 && is_leap_year(t->Year)); }
    days += t->Day - 1;
    {
        UINT64 secs = days * 86400 + (UINT64)t->Hour * 3600 + (UINT64)t->Minute * 60 + t->Second;
        tz = (int)(short)t->TimeZone;
        if (tz != 0x7ff && tz != 0) {
            if (tz > 0) { secs -= (UINT64)tz * 60; } else { secs += (UINT64)(-tz) * 60; }
        }
        return secs;
    }
}

/* UTC seconds from the firmware runtime time service (UEFI 2.x §8.3), or 0
 * when the firmware has none: the kernel keeps its inherited epoch-0 clock
 * then. Works on QEMU/EDK2 and real UEFI; no device address is assumed. */
static UINT64 rtc_utc_seconds(EFI_SYSTEM_TABLE *st)
{
    EFI_RUNTIME_SERVICES *rs;
    EFI_TIME et;
    EFI_TIME_CAPABILITIES ec;
    UINT64 secs;

    if (!st || !st->RuntimeServices) {
        return 0;
    }
    rs = (EFI_RUNTIME_SERVICES *)st->RuntimeServices;
    if (!rs->GetTime || EFI_ERROR(rs->GetTime(&et, &ec))) {
        loader_log(LOG_WARN, "RTC: EFI GetTime unavailable; boot time unknown");
        return 0;
    }
    secs = efi_time_to_unix(&et);
    loader_log(LOG_INFO, "RTC: EFI GetTime %04u-%02u-%02u %02u:%02u:%02u tz=%d epoch=%llu",
               (unsigned)et.Year, (unsigned)et.Month, (unsigned)et.Day,
               (unsigned)et.Hour, (unsigned)et.Minute, (unsigned)et.Second,
               (int)(short)et.TimeZone, secs);
    return secs;
}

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
            if (seg->vmsize > ~0ULL - seg->vmaddr) {
                loader_log(LOG_ERROR, "segment %s vmaddr+vmsize wraps", seg->segname);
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
#if defined(__aarch64__)
static void cache_sync_for_exec(UINT64 start, UINT64 end)
{
    UINT64 ctr, dline, iline, a;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    dline = 4ULL << ((ctr >> 16) & 0xf);
    iline = 4ULL << (ctr & 0xf);
    for (a = start & ~(dline - 1); a < end; a += dline) {
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    }
    __asm__ volatile("dsb ish" ::: "memory");
    for (a = start & ~(iline - 1); a < end; a += iline) {
        __asm__ volatile("ic ivau, %0" :: "r"(a) : "memory");
    }
    __asm__ volatile("dsb ish" ::: "memory");
    __asm__ volatile("isb" ::: "memory");
}
#else
static void cache_sync_for_exec(UINT64 start, UINT64 end)
{
    (void)start;
    (void)end;
}
#endif

static UINT64 macho_copy_and_entry(EFI_BOOT_SERVICES *bs, const UINT8 *data, UINTN size,
                                   UINT64 phys_base, UINT64 virt_base, UINT64 entryoff)
{
    const mach_header_64_t *mh = (const mach_header_64_t *)data;
    UINTN off = sizeof(mach_header_64_t);
    UINTN i;
    UINT64 entry = 0;
    UINT64 img_lo = ~0ULL, img_hi = 0;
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
            if (seg->filesize) {
                if (dst < img_lo) { img_lo = dst; }
                if (dst + seg->vmsize > img_hi) { img_hi = dst + seg->vmsize; }
            }
            if (entryoff >= seg->fileoff && entryoff < seg->fileoff + seg->filesize) {
                entry = dst + (entryoff - seg->fileoff);
            }
        }
        off += cs;
    }
    if (img_lo < img_hi) {
        cache_sync_for_exec(img_lo, img_hi);
    }
    (void)size;
    return entry;
}

/* Find a conventional region for [phys, phys+need); returns aligned base or 0.
 * Also returns ram_base (bottom of usable RAM), ram_end (top of usable RAM)
 * and the sum of usable RAM via the out pointers. */
static UINT64 find_load_base(EFI_BOOT_SERVICES *bs, UINT64 need, UINT64 *ram_end_out,
                             UINT64 *mem_actual_out, UINT64 *ram_base_out)
{
    UINTN mapsize = 0, descsize = 0, key = 0, off;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    UINT64 best = 0, ram_base = 0, ram_end = 0, mem_actual = 0;
    bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 4 * descsize;
    if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map)) ||
        EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
        if (map) { bs->FreePool(map); }
        return 0;
    }
    if (descsize < sizeof(EFI_MEMORY_DESCRIPTOR)) {
        bs->FreePool(map);
        return 0;
    }
    /* Pass 1: discover dynamic ram_base, ram_end, and usable RAM sum. */
    for (off = 0; off < mapsize; off += descsize) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
        UINT64 s0 = d->PhysicalStart, e0 = s0 + d->NumberOfPages * EFI_PAGE_SIZE;
        if (d->Attribute & EFI_MEMORY_RUNTIME) { continue; }
        if (d->Type == EfiConventionalMemory || d->Type == EfiLoaderCode ||
            d->Type == EfiLoaderData || d->Type == EfiBootServicesCode ||
            d->Type == EfiBootServicesData) {
            if (ram_base == 0 || s0 < ram_base) { ram_base = s0; }
            if (e0 > ram_end) { ram_end = e0; }
            mem_actual += d->NumberOfPages * EFI_PAGE_SIZE;
        }
    }
    /* Pass 2: select lowest 2 MiB-aligned EfiConventionalMemory region
     * >= ram_base + 32 MiB with >= need contiguous bytes (works on any
     * ARM64 board: 0x0, 0x40000000, 0x80000000, 0x800000000, etc.). */
    {
        UINT64 min_phys = ram_base + KERNEL_RAM_MIN_OFFSET;
        for (off = 0; off < mapsize; off += descsize) {
            EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
            UINT64 s0 = d->PhysicalStart, e0 = s0 + d->NumberOfPages * EFI_PAGE_SIZE;
            if (d->Attribute & EFI_MEMORY_RUNTIME) { continue; }
            if (d->Type != EfiConventionalMemory) { continue; }
            s0 = round_up(s0 < min_phys ? min_phys : s0, 0x200000ULL);
            if (e0 > s0 && e0 - s0 >= need) {
                if (best == 0 || s0 < best) { best = s0; }
            }
        }
        /* Tight-RAM fallback: relax the +32 MiB floor if no higher window fit. */
        if (best == 0) {
            for (off = 0; off < mapsize; off += descsize) {
                EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
                UINT64 s0 = d->PhysicalStart, e0 = s0 + d->NumberOfPages * EFI_PAGE_SIZE;
                if (d->Attribute & EFI_MEMORY_RUNTIME) { continue; }
                if (d->Type != EfiConventionalMemory) { continue; }
                s0 = round_up(s0, 0x200000ULL);
                if (e0 > s0 && e0 - s0 >= need) {
                    if (best == 0 || s0 < best) { best = s0; }
                }
            }
        }
    }
    bs->FreePool(map);
    *ram_end_out = ram_end;
    if (mem_actual_out) { *mem_actual_out = mem_actual; }
    if (ram_base_out) { *ram_base_out = ram_base; }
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
 * ldr/str only (HVF ISV rule). Bounded: 8 frames max, and never past the
 * firmware-described GICR discovery range (MADT, lane X3) when known;
 * reads past the QEMU region return 0 (unimplemented MMIO), never a Last
 * bit, so the scan terminates. Fallback (no Last seen, e.g. TYPER reads 0
 * under HVF): publish 1 frame / 1 cpu; the SMP probe still discovers CPUs
 * via PSCI CPU_ON attempts. Waking a frame here is idempotent. */
/* Lane X11: last-resort QEMU-virt fallbacks, used only in
 * platform_discover when firmware (FDT/ACPI) described none; each use is
 * logged via platform_log() (source "fallback QEMU virt"). */
#define GICD_BASE_FALLBACK 0x08000000ULL /* QEMU 11 virt memmap (contract §6) */
#define GICR_SCAN_BASE_FALLBACK 0x080A0000ULL /* QEMU 11 virt memmap (contract §6) */
#define ECAM_BASE_FALLBACK 0x4010000000ULL /* virt, highmem=on, 2G (contract §6) */
#define MMIO32_BASE_FALLBACK 0x10000000ULL /* virt PCI window (contract §6) */
#define PIO_BASE_FALLBACK 0x3eff0000ULL /* virt PCI PIO window (contract §6) */
#define GICR_FRAME_STRIDE 0x20000ULL
#define GICR_TYPER_OFF   0x08ULL
#define GICR_WAKER_OFF   0x14ULL
static void scan_gicr_frames(UINT64 base, UINT64 limit, UINT64 *redist_size_out, UINT32 *ncpu_out)
{
    UINT32 i, max_frames = MAX_BOOT_CPUS;
    *redist_size_out = GICR_FRAME_STRIDE;
    *ncpu_out = 1;
    if (!base) {
        loader_log(LOG_WARN, "GICR scan: no firmware GICR base; publishing 1 frame/1 cpu (fallback)");
        return;
    }
    if (limit) {
        UINT64 n = limit / GICR_FRAME_STRIDE;
        if (n == 0) { n = 1; }
        if (n < max_frames) { max_frames = (UINT32)n; }
    }
    for (i = 0; i < max_frames; i++) {
        UINT64 frame = base + (UINT64)i * GICR_FRAME_STRIDE;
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
    loader_log(LOG_WARN, "GICR scan: no Last frame in %u; publishing 1 frame/1 cpu (fallback)",
               (unsigned)max_frames);
}

/* ---- Firmware platform identity (lane A2h) ----
 * The DT root gets a "model" property so hw.model / getModelName have
 * the board identity and getMachineName no longer inherits the Apple
 * DT behaviour (which reads "model" as the machine name; the expert
 * override in EdenDTPlatformExpert returns the "arm64" arch token,
 * mirroring ACPIPlatformExpert's "x86" on x86_64 and the host Mac's
 * hw.machine=arm64 / hw.model=<DT model>). Source, in order: the
 * UEFI DeviceTreeTable configuration entry (UEFI spec GUID
 * B1B621D5-F48F-4046-A145-BA6FD3DE666D) flattened device tree root
 * "model" then "compatible" (first string of the list), else a
 * generic fallback. The root "compatible" stays "qemu-virt": it is
 * the IONameMatch key EdenDTPlatformExpert matches on
 * (IODeviceTreeSupport CompareKey accepts compatible or model), and
 * firmware strings must not silently unmatch the expert. */
#define EFI_DEVICE_TREE_TABLE_GUID \
    { 0xB1B621D5, 0xF48F, 0x4046, { 0xA1, 0x45, 0xBA, 0x6F, 0xD3, 0xDE, 0x66, 0x6D } }
typedef struct { EFI_GUID Guid; void *Table; } config_table_entry_t;

#define FDT_MAGIC 0xD00DFEEDu
#define FDT_BEGIN_NODE 1u
#define FDT_END_NODE   2u
#define FDT_PROP       3u
#define FDT_NOP        4u
#define FDT_END        9u

static char gFwModel[128];       /* firmware FDT root model/compatible, "" if none */
static const char *gFwModelSrc;  /* "fdt-model" / "fdt-compatible" / "fallback" */
static const UINT8 *gFwAltFdt;       /* lane X7: fw_cfg/ESP FDT buffer, 0 if config-table/none */
static const char *gFwAltFdtChan;    /* "fw_cfg" / "ESP" */
static UINT64 gFwAltFdtBytes;        /* accepted alt-FDT byte count */
static UINT32 gFwCfgDirCount;        /* fw_cfg file-dir entries seen, 0 = no usable device */
static UINT8 gFwCfgSig[4];           /* raw fw_cfg signature bytes (diagnostics) */
static UINT32 gFwCfgRawCount;        /* raw file-dir count value (diagnostics) */
static UINT64 gFwCfgProbeBase;       /* lane X10: base of last fw_cfg probe, 0 = never probed */
static const char *gFwCfgBaseSrc;    /* lane X10: where gFwCfgProbeBase came from */
static int gFwCfgNodeAbsent;         /* lane X10: ESP FDT had no usable fw-cfg node (probe skipped) */

static UINT32 fdt_be32(const UINT8 *p)
{
    return ((UINT32)p[0] << 24) | ((UINT32)p[1] << 16) | ((UINT32)p[2] << 8) | (UINT32)p[3];
}
/* Copy a bounded, printable, NUL-terminated string; "" stays "". */
static void fwstr_copy(char *dst, UINTN cap, const char *src)
{
    UINTN i = 0;
    if (cap == 0) { return; }
    if (src) {
        while (src[i] && i < cap - 1) {
            char c = src[i];
            if (c < 0x20 || c > 0x7e) { break; }
            dst[i] = c; i++;
        }
    }
    dst[i] = 0;
}
/* Walk the FDT structure block (all fields big-endian per the FDT
 * spec), capturing the root node's first "model" and "compatible"
 * strings. Every offset is bounds-checked against totalsize. */
static void fdt_root_identity(const UINT8 *fdt)
{
    UINT32 total, off_struct, off_strings;
    UINT64 off;
    int depth = 0, seen_root = 0;
    char compat[128];
    UINTN guard;
    compat[0] = 0; gFwModel[0] = 0; gFwModelSrc = "fallback";
    if (fdt_be32(fdt) != FDT_MAGIC) { return; }
    total = fdt_be32(fdt + 4);
    off_struct = fdt_be32(fdt + 8);
    off_strings = fdt_be32(fdt + 12);
    if (total < 56 || total > (16u << 20) ||
        off_struct >= total || off_strings >= total) { return; }
    off = off_struct;
    for (guard = 0; guard < 100000; guard++) {
        UINT32 tok;
        if (off + 4 > total) { break; }
        tok = fdt_be32(fdt + off);
        off += 4;
        if (tok == FDT_END) { break; }
        if (tok == FDT_NOP) { continue; }
        if (tok == FDT_BEGIN_NODE) {
            UINTN nl = 0;
            while (off + nl < total && fdt[off + nl] != 0) { nl++; }
            off += (nl + 1 + 3) & ~(UINT64)3;
            depth++;
            if (depth == 1) { seen_root = 1; }
            continue;
        }
        if (tok == FDT_END_NODE) {
            if (depth > 0) { depth--; }
            if (seen_root && depth == 0) { break; }
            continue;
        }
        if (tok == FDT_PROP) {
            UINT32 len, nameoff;
            const char *nm;
            if (off + 8 > total) { break; }
            len = fdt_be32(fdt + off);
            nameoff = fdt_be32(fdt + off + 4);
            off += 8;
            if (len > total || off + len > total ||
                (UINT64)off_strings + nameoff >= total) { break; }
            nm = (const char *)(fdt + off_strings + nameoff);
            if (depth == 1 && seen_root && nm[0] == 'm' &&
                nm[1] == 'o' && nm[2] == 'd' && nm[3] == 'e' &&
                nm[4] == 'l' && nm[5] == 0 && gFwModel[0] == 0) {
                fwstr_copy(gFwModel, sizeof(gFwModel), (const char *)(fdt + off));
                if (gFwModel[0]) { gFwModelSrc = "fdt-model"; }
            } else if (depth == 1 && seen_root && compat[0] == 0 &&
                       nm[0] == 'c' && nm[1] == 'o' && nm[2] == 'm' &&
                       nm[3] == 'p' && nm[4] == 'a' && nm[5] == 't' &&
                       nm[6] == 'i' && nm[7] == 'b' && nm[8] == 'l' &&
                       nm[9] == 'e' && nm[10] == 0) {
                fwstr_copy(compat, sizeof(compat), (const char *)(fdt + off));
            }
            off += (len + 3) & ~(UINT64)3;
            continue;
        }
        break; /* unknown token: stop, keep what we have */
    }
    if (gFwModel[0] == 0 && compat[0] != 0) {
        fwstr_copy(gFwModel, sizeof(gFwModel), compat);
        if (gFwModel[0]) { gFwModelSrc = "fdt-compatible"; }
    }
}
static void firmware_root_model(EFI_SYSTEM_TABLE *st)
{
    static EFI_GUID dt_guid = EFI_DEVICE_TREE_TABLE_GUID;
    const config_table_entry_t *ct;
    UINTN i;
    gFwModel[0] = 0; gFwModelSrc = "fallback";
    if (gFwAltFdt) {
        loader_log(LOG_INFO, "firmware FDT via %s at 0x%016llx; reading root identity",
                   gFwAltFdtChan, (UINT64)(UINTN)gFwAltFdt);
        fdt_root_identity(gFwAltFdt);
        return;
    }
    if (!st || !st->ConfigurationTable) { return; }
    ct = (const config_table_entry_t *)st->ConfigurationTable;
    for (i = 0; i < st->NumberOfTableEntries; i++) {
        if (ct[i].Guid.Data1 == dt_guid.Data1 &&
            ct[i].Guid.Data2 == dt_guid.Data2 &&
            ct[i].Guid.Data3 == dt_guid.Data3 &&
            ct[i].Guid.Data4[0] == dt_guid.Data4[0] &&
            ct[i].Guid.Data4[1] == dt_guid.Data4[1] &&
            ct[i].Guid.Data4[2] == dt_guid.Data4[2] &&
            ct[i].Guid.Data4[3] == dt_guid.Data4[3] &&
            ct[i].Guid.Data4[4] == dt_guid.Data4[4] &&
            ct[i].Guid.Data4[5] == dt_guid.Data4[5] &&
            ct[i].Guid.Data4[6] == dt_guid.Data4[6] &&
            ct[i].Guid.Data4[7] == dt_guid.Data4[7]) {
            loader_log(LOG_INFO, "firmware FDT found at 0x%016llx; reading root identity",
                       (UINT64)(UINTN)ct[i].Table);
            fdt_root_identity((const UINT8 *)ct[i].Table);
            return;
        }
    }
    loader_log(LOG_INFO, "no firmware FDT config table; generic model fallback");
}

/* ---- Firmware platform facts (lane X3, BOOT-CONTRACT §2/§6) ----
 * The DT the kernel consumes is (still) the Apple flattened DT contract
 * format, but every value in it comes from what the firmware actually
 * describes: a firmware FDT (UEFI DeviceTreeTable) first, then ACPI (RSDP
 * in the ACPI config table: MADT -> cpus + GICD/GICR, GTDT -> timer,
 * SPCR -> serial, MCFG -> PCI ECAM). QEMU-virt values are the LAST
 * fallback, and each fallback is logged. This replaces the previous
 * unconditional fabrication of QEMU-virt addresses. */
#define EDEN_FW_FDT        (1u << 0)
#define EDEN_FW_ACPI       (1u << 1)
#define EDEN_FW_FABRICATED (1u << 2)

typedef struct {
    UINT32 fw_source;
    const UINT8 *fdt;
    int have_fdt;

    char root_model[128];
    const char *root_model_src;

    int have_uart;
    const char *uart_src;
    UINT64 uart_base, uart_size;
    UINT32 uart_irq;
    int uart_is_pl011;
    int uart_is_16550;
    UINT8 uart_reg_shift;

    int have_gic;
    const char *gic_src;
    UINT64 gicd_base, gicd_size, gicr_base, gicr_size;

    int have_timer;
    const char *timer_src;
    UINT32 timer_irq[4];

    int have_pci;
    const char *pci_src;
    UINT64 ecam_base, ecam_size;
    /* Lane X12: QEMU-virt ECAM/windows fallbacks are probe-validated
     * last resorts, never assumed. pci_fallback_valid set only when the
     * fallback ECAM probe finds a plausible host bridge; the window
     * fallbacks are accepted only in that case. */
    int pci_fallback_valid;
    int ecam_fallback_checked;
    UINT32 ecam_fallback_id;
    int mmio32_fallback_valid;
    int pio_fallback_valid;
    int have_mmio32;
    UINT64 mmio32_base, mmio32_size;
    int have_pio;
    UINT64 pio_base, pio_size;
    int have_mmio64;
    UINT64 mmio64_base, mmio64_size;

    int have_prt;
    const char *dsdt_src;
    const char *prt_src;
    UINT32 prt_count;
    UINT64 prt_map[128][5];

    UINT32 ncpu;
    UINT64 cpu_mpidr[MAX_BOOT_CPUS];
    const char *cpu_src;

    char psci_method[8];
    const char *psci_src;
} platform_facts_t;

static platform_facts_t gFacts;

static UINT16 rd_le16(const UINT8 *p)
{
    return (UINT16)((UINT16)p[0] | ((UINT16)p[1] << 8));
}
static UINT32 rd_le32(const UINT8 *p)
{
    return (UINT32)p[0] | ((UINT32)p[1] << 8) | ((UINT32)p[2] << 16) | ((UINT32)p[3] << 24);
}
static UINT64 rd_le64(const UINT8 *p)
{
    return (UINT64)rd_le32(p) | ((UINT64)rd_le32(p + 4) << 32);
}

static UINT32 rd_be32v(const UINT8 *p)
{
    return ((UINT32)p[0] << 24) | ((UINT32)p[1] << 16) | ((UINT32)p[2] << 8) | (UINT32)p[3];
}
static int guid_bytes_eq(const EFI_GUID *a, const EFI_GUID *b)
{
    const UINT8 *x = (const UINT8 *)a, *y = (const UINT8 *)b;
    UINTN i;
    for (i = 0; i < 16; i++) {
        if (x[i] != y[i]) { return 0; }
    }
    return 1;
}
static int memeq(const void *a, const void *b, UINTN n)
{
    const UINT8 *x = a, *y = b;
    UINTN i;
    for (i = 0; i < n; i++) {
        if (x[i] != y[i]) { return 0; }
    }
    return 1;
}
static int str_has(const char *hay, const char *needle)
{
    UINTN i, j;
    for (i = 0; hay[i]; i++) {
        for (j = 0; needle[j] && hay[i + j] == needle[j]; j++) { }
        if (!needle[j]) { return 1; }
    }
    return 0;
}

/* SMBIOS Type 1 (System Information): the firmware's machine identity.
 * QEMU/EDK2 fills Manufacturer/Product Name/Version; real UEFI PCs put
 * the maker's product name here. Parsed before ExitBootServices and
 * kept in static storage for the DT builder. */
typedef struct {
    int valid;
    char manufacturer[64];
    char product[96];
    char version[64];
    char serial[64];
} smbios_system_t;

static smbios_system_t gSmbiosSystem;

static void smbios_copy_clean(char *dst, UINTN cap, const char *src)
{
    UINTN i = 0, o = 0;
    if (!dst || cap == 0) { return; }
    while (src && src[i] && o + 1 < cap) {
        UINT8 c = (UINT8)src[i++];
        if (c < 0x20 || c > 0x7e) { c = ' '; }
        if (c == ' ' && (o == 0 || dst[o - 1] == ' ')) { continue; }
        dst[o++] = (char)c;
    }
    while (o > 0 && dst[o - 1] == ' ') { o--; }
    dst[o] = 0;
}

static void smbios_get_string(const UINT8 *table, UINTN table_len, UINTN str_off,
                              UINT8 index, char *dst, UINTN cap)
{
    UINTN off = str_off, n, end;
    UINT8 cur;
    char tmp[128];
    if (!dst || cap == 0) { return; }
    dst[0] = 0;
    if (!index) { return; }
    for (cur = 1; cur < index; cur++) {
        while (off < table_len && table[off] != 0) { off++; }
        if (off >= table_len) { break; }
        off++;
        if (off < table_len && table[off] == 0) { break; }
    }
    if (cur != index || off >= table_len || table[off] == 0) { return; }
    end = off;
    while (end < table_len && table[end] != 0) { end++; }
    n = 0;
    while (off + n < end && n + 1 < sizeof(tmp)) {
        tmp[n] = (char)table[off + n];
        n++;
    }
    tmp[n] = 0;
    smbios_copy_clean(dst, cap, tmp);
}

static void smbios_system_discover(void)
{
    const UINT8 *ep;
    const UINT8 *table;
    UINTN table_len, off = 0;
    UINT64 ep_addr = gFwTables.smbios3_phys ? gFwTables.smbios3_phys : gFwTables.smbios_phys;

    if (!ep_addr) { return; }
    ep = (const UINT8 *)(UINTN)ep_addr;
    if (memeq(ep, "_SM3_", 5)) {
        UINT32 len;
        UINT64 addr;
        if (ep[6] < 0x18) { return; }
        len = rd_le32(ep + 12);
        addr = rd_le64(ep + 16);
        if (!addr || len < 4 || len > (1u << 20)) { return; }
        table = (const UINT8 *)(UINTN)addr;
        table_len = (UINTN)len;
    } else if (memeq(ep, "_SM_", 4)) {
        UINT16 len;
        UINT32 addr;
        if (ep[5] < 0x1f || !memeq(ep + 16, "_DMI_", 5)) { return; }
        len = rd_le16(ep + 22);
        addr = rd_le32(ep + 24);
        if (!addr || len < 4) { return; }
        table = (const UINT8 *)(UINTN)addr;
        table_len = (UINTN)len;
    } else {
        return;
    }

    while (off + 4 <= table_len) {
        UINT8 type = table[off];
        UINT8 flen = table[off + 1];
        UINTN str_off, next;
        if (flen < 4 || off + flen > table_len) { break; }
        str_off = off + flen;
        next = str_off;
        while (next < table_len) {
            if (table[next] == 0) {
                if (next + 1 < table_len && table[next + 1] == 0) {
                    next += 2;
                    break;
                }
                next++;
            } else {
                next++;
            }
        }
        if (type == 1) {
            if (flen >= 9) {
                smbios_get_string(table, table_len, str_off, table[off + 4],
                                  gSmbiosSystem.manufacturer,
                                  sizeof(gSmbiosSystem.manufacturer));
                smbios_get_string(table, table_len, str_off, table[off + 5],
                                  gSmbiosSystem.product,
                                  sizeof(gSmbiosSystem.product));
                smbios_get_string(table, table_len, str_off, table[off + 6],
                                  gSmbiosSystem.version,
                                  sizeof(gSmbiosSystem.version));
                smbios_get_string(table, table_len, str_off, table[off + 7],
                                  gSmbiosSystem.serial,
                                  sizeof(gSmbiosSystem.serial));
                if (gSmbiosSystem.manufacturer[0] || gSmbiosSystem.product[0]) {
                    gSmbiosSystem.valid = 1;
                }
            }
            break;
        }
        if (type == 127) { break; }
        if (next <= off) { break; }
        off = next;
    }
}

static int smbios_is_qemu(void)
{
    if (gSmbiosSystem.valid &&
        (str_has(gSmbiosSystem.manufacturer, "QEMU") ||
         str_has(gSmbiosSystem.product, "QEMU"))) {
        return 1;
    }
    if (gFwCfgProbeBase && memeq(gFwCfgSig, "QEMU", 4)) {
        return 1;
    }
    return 0;
}

/* Model identity published in the DT:
 *   root "model"       -> hw.model (short identifier)
 *   /product product-name -> readable Model Name / window title
 * QEMU guests get the EdenOS virtual machine identity; real PCs use the
 * maker's SMBIOS Type 1 product name, falling back to firmware FDT
 * identity when SMBIOS is absent. */
static char gIdentityModel[128];
static char gProductName[128];
static const char *gIdentitySource = "fallback";

static void identity_concat(char *dst, UINTN cap, const char *a, const char *b)
{
    UINTN o = 0, i = 0;
    while (a && a[i] && o + 1 < cap) { dst[o++] = a[i++]; }
    if (o > 0 && o + 1 < cap) { dst[o++] = ' '; }
    i = 0;
    while (b && b[i] && o + 1 < cap) { dst[o++] = b[i++]; }
    dst[o] = 0;
}

static void platform_identity(void)
{
    gIdentityModel[0] = 0;
    gProductName[0] = 0;
    gIdentitySource = "fallback";
    if (smbios_is_qemu()) {
        fwstr_copy(gIdentityModel, sizeof(gIdentityModel), "EdenVM1,1");
        fwstr_copy(gProductName, sizeof(gProductName), "EdenOS Virtual Machine");
        gIdentitySource = "qemu";
        return;
    }
    if (gSmbiosSystem.product[0]) {
        if (gSmbiosSystem.manufacturer[0] &&
            !str_has(gSmbiosSystem.product, gSmbiosSystem.manufacturer)) {
            identity_concat(gProductName, sizeof(gProductName),
                            gSmbiosSystem.manufacturer, gSmbiosSystem.product);
        } else {
            fwstr_copy(gProductName, sizeof(gProductName), gSmbiosSystem.product);
        }
    } else if (gSmbiosSystem.manufacturer[0]) {
        fwstr_copy(gProductName, sizeof(gProductName), gSmbiosSystem.manufacturer);
    }
    if (gFwModel[0]) {
        fwstr_copy(gIdentityModel, sizeof(gIdentityModel), gFwModel);
        gIdentitySource = gFwModelSrc ? gFwModelSrc : "fdt";
        if (!gProductName[0]) {
            fwstr_copy(gProductName, sizeof(gProductName), gFwModel);
        }
    } else if (gSmbiosSystem.product[0]) {
        fwstr_copy(gIdentityModel, sizeof(gIdentityModel), gSmbiosSystem.product);
        gIdentitySource = "smbios";
    } else if (gSmbiosSystem.manufacturer[0]) {
        fwstr_copy(gIdentityModel, sizeof(gIdentityModel), gSmbiosSystem.manufacturer);
        gIdentitySource = "smbios";
    } else {
        fwstr_copy(gIdentityModel, sizeof(gIdentityModel), "GenericPC1,1");
        gIdentitySource = "fallback";
    }
    if (!gProductName[0]) {
        fwstr_copy(gProductName, sizeof(gProductName), "Generic PC");
    }
}

/* UEFI config table lookup by GUID; returns the table pointer or 0. */
static void *config_table(EFI_SYSTEM_TABLE *st, const EFI_GUID *want)
{
    const config_table_entry_t *ct;
    UINTN i;
    if (!st || !st->ConfigurationTable) { return 0; }
    ct = (const config_table_entry_t *)st->ConfigurationTable;
    for (i = 0; i < st->NumberOfTableEntries; i++) {
        if (guid_bytes_eq(&ct[i].Guid, want)) { return ct[i].Table; }
    }
    return 0;
}

/* ACPI RSDP -> XSDT/RSDT -> one table by 4-byte signature (ACPI 6.x:
 * RSDP rev>=2 has the 64-bit XSDT pointer at 24, else RSDT at 16). Every
 * offset is bounds-checked; a table must at least carry a 36-byte header. */
static int gAcpiPresent;
static const UINT8 *acpi_find_idx(EFI_SYSTEM_TABLE *st, const char sig[4], UINT32 idx, UINT32 *len_out)
{
    static EFI_GUID acpi20 = { 0x8868e871, 0xe4f1, 0x11d3, { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } };
    static EFI_GUID acpi10 = { 0xeb9d2d30, 0x2d88, 0x11d3, { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } };
    const UINT8 *rsdp = (const UINT8 *)config_table(st, &acpi20);
    UINT8 sum = 0;
    UINTN i;
    UINT64 xsdt;
    UINT32 rsdt, sdlen, n, off, esz, seen = 0;

    if (!rsdp) { rsdp = (const UINT8 *)config_table(st, &acpi10); }
    if (!rsdp || !memeq(rsdp, "RSD PTR ", 8)) { return 0; }
    for (i = 0; i < 20; i++) { sum = (UINT8)(sum + rsdp[i]); }
    if (sum != 0) { return 0; }
    gAcpiPresent = 1;
    xsdt = (rsdp[15] >= 2) ? rd_le64(rsdp + 24) : 0;
    rsdt = rd_le32(rsdp + 16);
    if (xsdt) {
        const UINT8 *t = (const UINT8 *)(UINTN)xsdt;
        sdlen = rd_le32(t + 4);
        esz = 8;
        if (memeq(t, "XSDT", 4) && sdlen >= 36 && sdlen <= (1u << 20)) {
            n = (sdlen - 36) / esz;
            for (i = 0; i < n && i < 64; i++) {
                UINT64 p = rd_le64(t + 36 + i * esz);
                const UINT8 *tt = (const UINT8 *)(UINTN)p;
                UINT32 l;
                if (!p) { continue; }
                l = rd_le32(tt + 4);
                if (l >= 36 && l <= (1u << 20) && memeq(tt, sig, 4)) {
                    if (seen == idx) { *len_out = l; return tt; }
                    seen++;
                }
            }
        }
    }
    if (rsdt) {
        const UINT8 *t = (const UINT8 *)(UINTN)rsdt;
        sdlen = rd_le32(t + 4);
        esz = 4;
        if (memeq(t, "RSDT", 4) && sdlen >= 36 && sdlen <= (1u << 20)) {
            n = (sdlen - 36) / esz;
            for (i = 0; i < n && i < 64; i++) {
                UINT32 p = rd_le32(t + 36 + i * esz);
                const UINT8 *tt = (const UINT8 *)(UINTN)p;
                UINT32 l;
                if (!p) { continue; }
                l = rd_le32(tt + 4);
                if (l >= 36 && l <= (1u << 20) && memeq(tt, sig, 4)) {
                    if (seen == idx) { *len_out = l; return tt; }
                    seen++;
                }
            }
        }
    }
    off = 0; (void)off;
    return 0;
}
static const UINT8 *acpi_find(EFI_SYSTEM_TABLE *st, const char sig[4], UINT32 *len_out)
{
    return acpi_find_idx(st, sig, 0, len_out);
}

/* MADT (ACPI 6.x §5.2.12): GICC type 0x0B (MPIDR at +68, enabled = flags
 * bit0), GICD 0x0C (base +8 as u64, ACPI 6.0+), GICR 0x0E (discovery base
 * +4, length +12). Offsets are the ACPICA actbl2.h structures. */
static void acpi_parse_madt(const UINT8 *t, UINT32 len)
{
    UINT32 off = 44; /* 36-byte header + LAPIC address + flags */
    UINT32 ncpu = 0;
    int gicd = 0, gicr = 0;

    while (off + 2 <= len) {
        UINT8 type = t[off], elen = t[off + 1];
        if (elen < 2 || off + elen > len) { break; }
        if (type == 0x0b && elen >= 76) {
            UINT32 flags = rd_le32(t + off + 12);
            UINT64 mpidr = rd_le64(t + off + 68);
            if ((flags & 1u) && ncpu < MAX_BOOT_CPUS) {
                gFacts.cpu_mpidr[ncpu] = mpidr;
                ncpu++;
            }
        } else if (type == 0x0c && elen >= 24) {
            gFacts.gicd_base = rd_le64(t + off + 8);
            gFacts.gicd_size = 0x10000ULL;
            gicd = 1;
        } else if (type == 0x0e && elen >= 16) {
            gFacts.gicr_base = rd_le64(t + off + 4);
            gFacts.gicr_size = rd_le32(t + off + 12);
            gicr = 1;
        }
        off += elen;
    }
    if (ncpu) {
        gFacts.ncpu = ncpu;
        gFacts.cpu_src = "MADT";
    }
    if (gicd && gicr) {
        gFacts.have_gic = 1;
        gFacts.gic_src = "MADT";
    } else if (gicd) {
        gFacts.have_gic = 1;
        gFacts.gic_src = "MADT (GICD only)";
    }
}

/* GTDT (§5.2.24): Secure EL1 GSIV +48, NS EL1 +56, virtual +64, NS EL2
 * +72, then CntReadBase +80, PlatformTimerCount +88, PlatformTimerOffset
 * +92, and (ACPI 6.5) the EL2 virtual timer GSIV at +96. DT entry [3] is
 * the EL2 virtual PPI when firmware describes one, else the Secure EL1
 * GSIV field, else the architectural 29 (last resort, logged). */
static void acpi_parse_gtdt(const UINT8 *t, UINT32 len)
{
    UINT32 secure, el2virt;
    if (len < 80) { return; }
    gFacts.timer_irq[0] = rd_le32(t + 56);
    gFacts.timer_irq[1] = rd_le32(t + 64);
    gFacts.timer_irq[2] = rd_le32(t + 72);
    secure = rd_le32(t + 48);
    el2virt = (len >= 100) ? rd_le32(t + 96) : 0;
    gFacts.timer_irq[3] = el2virt ? el2virt : (secure ? secure : 29);
    gFacts.have_timer = 1;
    gFacts.timer_src = "GTDT";
}

/* SPCR (§5.2.16, ACPI 6.x): Interface Type +36, Serial Port Register is a
 * 12-byte Generic Address Structure at +40 (the 8-byte Address is at +44),
 * Interrupt Type +52, IRQ +53, Global System Interrupt +54 (u32). The
 * table is 80 bytes. */
static void acpi_parse_spcr(const UINT8 *t, UINT32 len)
{
    UINT64 base;
    UINT8 itype, access_size;
    UINT32 gsi;
    if (len < 80) { return; }
    itype = t[36];
    access_size = t[43];
    base = rd_le64(t + 44);
    gsi = rd_le32(t + 54);
    if (base == 0) { return; }
    gFacts.uart_base = base;
    gFacts.uart_size = 0x1000;
    gFacts.uart_irq = gsi;
    /* 0x03 = ARM SBSA UART, 0x0E = ARM PL011 UART;
     * 0x00 = full 16550, 0x02 = 16550 subset, 0x12 = 16550/DW-APB MMIO. */
    gFacts.uart_is_pl011 = (itype == 0x03 || itype == 0x0e);
    gFacts.uart_is_16550 = (itype == 0x00 || itype == 0x02 || itype == 0x12);
    gFacts.uart_reg_shift = (access_size >= 3 || itype == 0x12) ? 2 : 0;
    gFacts.have_uart = 1;
    gFacts.uart_src = "SPCR";
}

/* MCFG (§5.2.19 / PCI FW spec): entries at +44, 16 bytes each:
 * base (8), segment (2), start bus (1), end bus (1), reserved (4). */
static void acpi_parse_mcfg(const UINT8 *t, UINT32 len)
{
    if (len < 60) { return; }
    gFacts.ecam_base = rd_le64(t + 44);
    {
        UINT8 start_bus = t[54], end_bus = t[55];
        if (end_bus >= start_bus) {
            gFacts.ecam_size = ((UINT64)(end_bus - start_bus) + 1ULL) << 20;
        }
    }
    if (gFacts.ecam_base && gFacts.ecam_size) {
        gFacts.have_pci = 1;
        gFacts.pci_src = "MCFG";
    }
}

/* ---- ACPI AML: PCI host bridge _PRT / _CRS (lane X5) ----
 * Mini-parser for exactly the objects firmware emits for a PCI host
 * bridge (QEMU gpex-acpi.c acpi_dsdt_add_pci_route_table / _CRS builder;
 * ACPI 6.x §5.6.5 _PRT, §6.2.2/6.4 resource descriptors, §18.4 packages):
 *   _PRT  = Name(_PRT, Package|VarPackage{ {addr,pin,source,idx}, ... })
 *           addr=(dev<<16)|fn (fn may be 0xFFFF = all functions),
 *           pin 0..3 = INTA..D, source = 0 (direct GSI in idx) or a
 *           link-device name whose _CRS Interrupt descriptor carries
 *           the GSI.
 *   _CRS  = Name(_CRS, ResourceTemplate{ descriptors }) in a Buffer:
 *           WordBusNumber (0x88 type 2) marks the host bridge, then
 *           DWord/QWord Memory (0x87/0x8A type 0) and DWord IO (0x87
 *           type 1) windows; CPU base = RangeMinimum + Translation.
 * Both are also accepted in the Method form (flags byte, ReturnOp).
 * The EdenOS DT map is exact dev/fn, so a wildcard fn expands to fn 0
 * only (the pre-X5 QEMU fallback likewise covered fn 0). Any shape we
 * do not understand discards the whole object: the caller keeps the
 * documented QEMU-virt fallback, so this can never regress it. */
static const UINT8 *gAmlStart, *gAmlEnd;

static int aml_pkglen(const UINT8 *p, const UINT8 *end, UINT64 *len,
                      const UINT8 **data)
{
    UINT64 v;
    UINT32 lead, i;
    if (p >= end) { return 0; }
    lead = (UINT32)p[0] >> 6;
    if ((UINT64)(end - p) < 1u + lead) { return 0; }
    v = (lead == 0) ? (UINT64)(p[0] & 0x3fu) : (UINT64)(p[0] & 0x0fu);
    for (i = 0; i < lead; i++) { v |= (UINT64)p[1 + i] << (4 + 8 * i); }
    /* PkgLength is inclusive of the PkgLength field itself (ACPI 6.x
     * §18.4; QEMU build_prepend_package_length): payload = v - hdr. */
    if (v < 1u + lead) { return 0; }
    *len = v - (1u + lead);
    *data = p + 1 + lead;
    return (UINT64)(end - *data) >= *len;
}
static int aml_int_term(const UINT8 *p, const UINT8 *end, UINT64 *v,
                        const UINT8 **next)
{
    if (p >= end) { return 0; }
    switch (*p) {
    case 0x00: *v = 0; break;
    case 0x01: *v = 1; break;
    case 0xff: *v = ~0ULL; break;
    case 0x0a: if (end - p < 2) { return 0; } *v = p[1]; *next = p + 2; return 1;
    case 0x0b: if (end - p < 3) { return 0; } *v = rd_le16(p + 1); *next = p + 3; return 1;
    case 0x0c: if (end - p < 5) { return 0; } *v = rd_le32(p + 1); *next = p + 5; return 1;
    case 0x0e: if (end - p < 9) { return 0; } *v = rd_le64(p + 1); *next = p + 9; return 1;
    default: return 0;
    }
    *next = p + 1;
    return 1;
}
static int aml_seg_char(UINT8 c, int first)
{
    if (c >= 'A' && c <= 'Z') { return 1; }
    if (c == '_') { return 1; }
    return !first && c >= '0' && c <= '9';
}
static int aml_name_string(const UINT8 *p, const UINT8 *end,
                           const UINT8 **next, char seg[5])
{
    UINT32 nseg = 0;
    seg[0] = 0;
    if (p < end && (*p == '\\' || *p == '^')) {
        while (p < end && (*p == '\\' || *p == '^')) { p++; }
    }
    if (p < end && *p == 0x2e) {
        UINT32 cnt, i;
        p++;
        if (p >= end) { return 0; }
        cnt = *p++;
        for (i = 0; i < cnt; i++) {
            UINT32 k;
            if (end - p < 4) { return 0; }
            for (k = 0; k < 4; k++) {
                if (!aml_seg_char(p[k], k == 0)) { return 0; }
                seg[k] = (char)p[k];
            }
            seg[4] = 0;
            p += 4;
            nseg++;
        }
        *next = p;
        return nseg > 0;
    }
    for (;;) {
        UINT32 k;
        if (end - p < 4) { return 0; }
        for (k = 0; k < 4; k++) {
            if (!aml_seg_char(p[k], k == 0)) { return 0; }
            seg[k] = (char)p[k];
        }
        seg[4] = 0;
        p += 4;
        nseg++;
        if (p < end && *p == '.') { p++; continue; }
        break;
    }
    *next = p;
    return nseg > 0;
}
static int aml_element(const UINT8 *p, const UINT8 *end, UINT64 *v,
                       const UINT8 **next, char seg[5], int *is_name)
{
    seg[0] = 0;
    *is_name = 0;
    if (aml_int_term(p, end, v, next)) { return 1; }
    if (p < end && *p == 0x0d) {
        *is_name = 1;
        *next = p + 1;
        while (*next < end && **next != 0) { (*next)++; }
        return *next < end;
    }
    if (aml_name_string(p, end, next, seg)) { *is_name = 1; *v = 0; return 1; }
    return 0;
}
typedef struct {
    int has_bus, has_gsi;
    UINT32 first_gsi;
    int has_mem32, has_mem64, has_io;
    UINT64 mem32_base, mem32_size, mem64_base, mem64_size;
    UINT64 io_base, io_size;
} aml_crs_t;
static void aml_win_union(UINT64 *base, UINT64 *size, int *has,
                          UINT64 b, UINT64 s)
{
    if (!s) { return; }
    if (!*has) { *base = b; *size = s; *has = 1; return; }
    if (b < *base) { *size += *base - b; *base = b; }
    if (b + s > *base + *size) { *size = b + s - *base; }
}
static int aml_crs_walk(const UINT8 *d, UINT64 len, aml_crs_t *o)
{
    const UINT8 *p = d, *end = d + len;
    o->has_bus = o->has_gsi = o->has_mem32 = o->has_mem64 = o->has_io = 0;
    o->first_gsi = 0;
    o->mem32_base = o->mem32_size = o->mem64_base = o->mem64_size = 0;
    o->io_base = o->io_size = 0;
    while (p < end) {
        UINT8 tag = *p++;
        UINT64 plen;
        if (tag == 0x79) { break; }
        if (tag < 0x80) {
            plen = tag & 7u;
            if ((UINT64)(end - p) < plen) { return 0; }
            p += plen;
            continue;
        }
        if (end - p < 2) { return 0; }
        plen = rd_le16(p);
        p += 2;
        if ((UINT64)(end - p) < plen) { return 0; }
        switch (tag) {
        case 0x86:
            if (plen >= 9) {
                aml_win_union(&o->mem32_base, &o->mem32_size, &o->has_mem32,
                              rd_le32(p + 1), rd_le32(p + 5));
            }
            break;
        case 0x88:
            if (plen >= 13 && p[0] == 2) { o->has_bus = 1; }
            else if (plen >= 13 && p[0] == 1) {
                aml_win_union(&o->io_base, &o->io_size, &o->has_io,
                              (UINT64)rd_le16(p + 5) + rd_le16(p + 9),
                              rd_le16(p + 11));
            }
            break;
        case 0x87:
            if (plen >= 23 && p[0] == 0) {
                UINT64 mn = rd_le32(p + 7), mx = rd_le32(p + 11);
                UINT64 ln = rd_le32(p + 19);
                aml_win_union(&o->mem32_base, &o->mem32_size, &o->has_mem32,
                              mn + rd_le32(p + 15), ln ? ln : (mx - mn + 1));
            } else if (plen >= 23 && p[0] == 1) {
                UINT64 mn = rd_le32(p + 7), mx = rd_le32(p + 11);
                UINT64 ln = rd_le32(p + 19);
                aml_win_union(&o->io_base, &o->io_size, &o->has_io,
                              mn + rd_le32(p + 15), ln ? ln : (mx - mn + 1));
            }
            break;
        case 0x8a:
            if (plen >= 43 && p[0] == 0) {
                UINT64 mn = rd_le64(p + 11), mx = rd_le64(p + 19);
                UINT64 ln = rd_le64(p + 35);
                aml_win_union(&o->mem64_base, &o->mem64_size, &o->has_mem64,
                              mn + rd_le64(p + 27), ln ? ln : (mx - mn + 1));
            }
            break;
        case 0x89:
            if (plen >= 6 && !o->has_gsi) {
                o->first_gsi = rd_le32(p + 2);
                o->has_gsi = 1;
            }
            break;
        default:
            break;
        }
        p += plen;
    }
    return 1;
}
static int aml_buffer_at(const UINT8 *p, const UINT8 *end,
                         const UINT8 **data, UINT64 *len)
{
    UINT64 plen, bsz;
    const UINT8 *q, *pkg_end;
    if (p >= end || *p != 0x11) { return 0; }
    if (!aml_pkglen(p + 1, end, &plen, &q)) { return 0; }
    pkg_end = q + plen;
    if (!aml_int_term(q, pkg_end, &bsz, &q)) { return 0; }
    if (bsz > (UINT64)(pkg_end - q)) { return 0; }
    *data = q;
    *len = bsz;
    return 1;
}
static int aml_link_gsi(const char seg[5], UINT32 *gsi_out)
{
    const UINT8 *p;
    if (!seg[0]) { return 0; }
    for (p = gAmlStart; p + 5 <= gAmlEnd; p++) {
        const UINT8 *q, *lim;
        /* DefDevice is ExtOpPrefix+DeviceOp (0x5B 0x82) + PkgLength +
         * NameSeg in both ASL-compiler and QEMU-builder encoding. */
        UINTN hdr = 0;
        if (*p == 0x5b && p + 2 < gAmlEnd && p[1] == 0x82) {
            UINT64 dlen;
            const UINT8 *dp;
            if (aml_pkglen(p + 2, gAmlEnd, &dlen, &dp) &&
                (UINT64)(gAmlEnd - dp) >= 4 && memeq(dp, seg, 4)) {
                hdr = (UINTN)(dp + 4 - p);
            }
        } else if (*p == 0x5b && memeq(p + 1, seg, 4)) {
            hdr = 5;
        }
        if (!hdr) { continue; }
        lim = (p + 8192 < gAmlEnd) ? p + 8192 : gAmlEnd;
        for (q = p + hdr; q + 4 <= lim; q++) {
            const UINT8 *d;
            UINT64 dl;
            aml_crs_t crs;
            if (!memeq(q, "_CRS", 4)) { continue; }
            q += 4;
            if (q < lim && *q == 0xa4) { q++; }
            if (!aml_buffer_at(q, lim, &d, &dl)) { continue; }
            if (aml_crs_walk(d, dl, &crs) && crs.has_gsi) {
                *gsi_out = crs.first_gsi;
                return 1;
            }
        }
    }
    return 0;
}
static int aml_seg_ok(const char seg[5])
{
    return seg[0] != 0;
}
static void aml_seg_copy(char dst[5], const char src[5])
{
    UINTN i;
    for (i = 0; i < 5; i++) { dst[i] = src[i]; }
}
static int aml_parse_prt(const UINT8 *p, const UINT8 *end)
{
    UINT64 plen, count, i;
    const UINT8 *q;
    UINT32 n = 0;
    if (p >= end || (*p != 0x12 && *p != 0x13)) { return 0; }
    if (!aml_pkglen(p + 1, end, &plen, &q)) { return 0; }
    {
        const UINT8 *pkg_end = q + plen;
        if (*p == 0x12) {
            if (q >= pkg_end) { return 0; }
            count = *q++;
        } else if (!aml_int_term(q, pkg_end, &count, &q)) {
            return 0;
        }
        if (!count || count > 4096) { return 0; }
        for (i = 0; i < count; i++) {
            UINT64 eplen, addr, pin, srcidx, src;
            const UINT8 *eq, *eend, *nx;
            char seg[5];
            int is_name, j;
            UINT64 el[4];
            int named = 0;
            char srcseg[5];
            UINT32 gsi = 0;
            srcseg[0] = 0;
            if (q >= pkg_end || *q != 0x12) { return 0; }
            if (!aml_pkglen(q + 1, pkg_end, &eplen, &eq)) { return 0; }
            eend = eq + eplen;
            if (eq >= eend || *eq != 4) { return 0; }
            eq++;
            for (j = 0; j < 4; j++) {
                is_name = 0;
                if (!aml_element(eq, eend, &el[j], &nx, seg, &is_name)) { return 0; }
                if (is_name) {
                    if (j != 2) { return 0; }
                    named = 1;
                    if (!aml_seg_ok(seg)) { return 0; }
                    aml_seg_copy(srcseg, seg);
                }
                eq = nx;
            }
            addr = el[0]; pin = el[1]; src = el[2]; srcidx = el[3];
            if ((addr >> 16) == 0xffffu) { q = eend; continue; }
            if ((addr >> 16) > 31 || pin > 3) { return 0; }
            if ((addr & 0xffffu) != 0xffffu && (addr & 0xffffu) > 7) { return 0; }
            if (named) {
                if (!aml_link_gsi(srcseg, &gsi)) { return 0; }
            } else {
                if (src != 0 || srcidx < 32 || srcidx > 1019) { return 0; }
                gsi = (UINT32)srcidx;
            }
            if (gsi < 32 || gsi > 1019) { return 0; }
            if (n >= 128) { return 0; }
            gFacts.prt_map[n][0] = 0;
            gFacts.prt_map[n][1] = addr >> 16;
            gFacts.prt_map[n][2] = ((addr & 0xffffu) == 0xffffu) ? 0 : (addr & 0xffffu);
            gFacts.prt_map[n][3] = pin + 1;
            gFacts.prt_map[n][4] = gsi;
            n++;
            q = eend;
        }
    }
    if (!n) { return 0; }
    gFacts.prt_count = n;
    gFacts.have_prt = 1;
    gFacts.prt_src = "ACPI DSDT _PRT";
    return 1;
}
static void aml_scan_table(const UINT8 *t, UINT32 len, int is_ssdt)
{
    const UINT8 *p;
    int got_prt = 0, got_crs = 0;
    gAmlStart = t + 36;
    gAmlEnd = t + len;
    for (p = gAmlStart; p + 4 <= gAmlEnd && !got_prt && !gFacts.have_prt; p++) {
        const UINT8 *q;
        if (!memeq(p, "_PRT", 4)) { continue; }
        q = p + 4;
        if (q < gAmlEnd && *q < 0x10) { q++; if (q < gAmlEnd && *q == 0xa4) { q++; } }
        if (q < gAmlEnd && (*q == 0x12 || *q == 0x13)) {
            got_prt = aml_parse_prt(q, gAmlEnd);
        }
    }
    if (gFacts.have_prt) { got_prt = 1; }
    if (is_ssdt && got_prt) { gFacts.prt_src = "ACPI SSDT _PRT"; }
    for (p = gAmlStart; p + 4 <= gAmlEnd && !got_crs; p++) {
        const UINT8 *q, *d;
        UINT64 dl;
        aml_crs_t crs;
        if (!memeq(p, "_CRS", 4)) { continue; }
        q = p + 4;
        if (q < gAmlEnd && *q < 0x10 && q + 1 < gAmlEnd && q[1] == 0xa4) {
            q += 2;
        }
        if (!aml_buffer_at(q, gAmlEnd, &d, &dl)) { continue; }
        if (!aml_crs_walk(d, dl, &crs)) { continue; }
        if (!crs.has_bus) { continue; }
        if (crs.has_mem32 && !gFacts.have_mmio32) {
            gFacts.mmio32_base = crs.mem32_base;
            gFacts.mmio32_size = crs.mem32_size;
            gFacts.have_mmio32 = 1;
        }
        if (crs.has_io && !gFacts.have_pio) {
            gFacts.pio_base = crs.io_base;
            gFacts.pio_size = crs.io_size;
            gFacts.have_pio = 1;
        }
        if (crs.has_mem64 && !gFacts.have_mmio64 &&
            crs.mem64_base >= 0x100000000ULL) {
            gFacts.mmio64_base = crs.mem64_base;
            gFacts.mmio64_size = crs.mem64_size;
            gFacts.have_mmio64 = 1;
        }
        if ((crs.has_mem32 || crs.has_io || crs.has_mem64)) { got_crs = 1; }
    }
}
static void acpi_parse_dsdt_pci(EFI_SYSTEM_TABLE *st)
{
    UINT32 len = 0;
    const UINT8 *t = acpi_find(st, "DSDT", &len);
    if (!t) {
        /* The DSDT is pointed to by the FADT, not listed in the
         * XSDT/RSDT (ACPI 6.x §5.2.9): X_DSDT at +140 (u64), DSDT
         * at +40 (u32) (ACPICA actbl.h ACPI_TABLE_FADT; QEMU
         * build_fadt patches only X_DSDT for rev>=2). */
        UINT32 flen = 0;
        const UINT8 *f = acpi_find(st, "FACP", &flen);
        UINT64 xd = 0;
        UINT32 d32 = 0;
        if (f && flen >= 148) { xd = rd_le64(f + 140); }
        if (f && flen >= 44) { d32 = rd_le32(f + 40); }
        if (xd) {
            t = (const UINT8 *)(UINTN)xd;
            gFacts.dsdt_src = "FADT X_DSDT";
        } else if (d32) {
            t = (const UINT8 *)(UINTN)d32;
            gFacts.dsdt_src = "FADT Dsdt";
        }
        if (t && (!memeq(t, "DSDT", 4) || rd_le32(t + 4) < 37 ||
                  rd_le32(t + 4) > (1u << 20))) {
            t = 0;
        }
        if (t) { len = rd_le32(t + 4); }
    } else {
        gFacts.dsdt_src = "XSDT";
    }
    if (t && len >= 37) { aml_scan_table(t, len, 0); }
    /* SSDT-located host bridges (lane X6): consulted only for facts the
     * DSDT did not provide; first complete SSDT wins per fact. */
    if (!gFacts.have_prt || !gFacts.have_mmio32) {
        UINT32 si;
        for (si = 0; si < 8; si++) {
            UINT32 slen = 0;
            const UINT8 *s = acpi_find_idx(st, "SSDT", si, &slen);
            if (!s) { break; }
            if (slen < 37) { continue; }
            aml_scan_table(s, slen, 1);
            if (!gFacts.dsdt_src) { gFacts.dsdt_src = "XSDT SSDT"; }
            if (gFacts.have_prt && gFacts.have_mmio32) { break; }
        }
    }
}

/* FADT (ACPI 6.x §5.2.9): ARM Boot Architecture Flags at +129 (u16):
 * bit0 = PSCI compliant, bit1 = use HVC conduit (ACPICA actbl.h
 * ACPI_FADT_ARM_PSCI_COMPLIANT / ACPI_FADT_ARM_PSCI_USE_HVC). This is the
 * only ACPI description of the PSCI conduit; a firmware FDT `method`
 * (parsed earlier) stays authoritative when present. */
static void acpi_parse_fadt(const UINT8 *t, UINT32 len)
{
    UINT16 arm_boot_arch;
    if (len < 131) { return; }
    arm_boot_arch = rd_le16(t + 129);
    if (!(arm_boot_arch & 1u) || !str_has(gFacts.psci_src, "fallback")) { return; }
    gFacts.psci_method[0] = (arm_boot_arch & 2u) ? 'h' : 's';
    gFacts.psci_method[1] = (arm_boot_arch & 2u) ? 'v' : 'm';
    gFacts.psci_method[2] = 'c';
    gFacts.psci_method[3] = 0;
    gFacts.psci_src = "ACPI FADT";
}

/* ---- Firmware FDT facts ----
 * Standard devicetree bindings on arm64 (compatible strings are normative:
 * devicetree.org soc/arm/arm,gic-v3.yaml, arm/arm,pl011.yaml, ...). The
 * kernel consumes Apple DT, not raw FDT (pexpert/device_tree.h), so a
 * firmware FDT is merged by extracting the same facts ACPI provides.
 * CPU reg properties are MPIDR-valued. Parent #address/#size-cells are
 * honoured (default 2/2, the arm64 convention). */
#define FDT_MAX_DEPTH 16
typedef struct {
    char name[32];
    char device_type[32];
    char compatible[256];
    char status[16];
    const UINT8 *reg; UINTN reg_len;
    const UINT8 *interrupts; UINTN int_len;
    const UINT8 *method; UINTN method_len;
    const UINT8 *ranges; UINTN ranges_len;
    const UINT8 *intmap; UINTN intmap_len;
    UINT32 address_cells, size_cells;
    UINT32 interrupt_cells;
} fdt_node_t;
static fdt_node_t gFdtNodes[FDT_MAX_DEPTH];
/* #interrupt-cells of the interrupt controller (GICv3 binding: 3). Used to
 * decode <type number flags>; SPI/PPI types map to the GSI the kernel DT
 * expects (SPI = 32 + n, PPI = 16 + n, ARM GIC binding). */
static UINT32 gFdtIrqCells = 3;

static UINT64 fdt_cells(const UINT8 *p, UINT32 ncells)
{
    UINT64 v = 0;
    UINT32 i;
    for (i = 0; i < ncells && i < 4; i++) {
        v = (v << 32) | rd_be32v(p + i * 4);
    }
    return v;
}
static void fdt_reg_pair(fdt_node_t *n, int parent_ac, int parent_sc, int pair,
                         UINT64 *addr, UINT64 *size)
{
    UINTN need = (UINTN)(parent_ac + parent_sc) * 4 * (pair + 1);
    *addr = 0; *size = 0;
    if (!n->reg || n->reg_len < need) { return; }
    *addr = fdt_cells(n->reg + (UINTN)(parent_ac + parent_sc) * 4 * pair, (UINT32)parent_ac);
    *size = fdt_cells(n->reg + (UINTN)(parent_ac + parent_sc) * 4 * pair + parent_ac * 4, (UINT32)parent_sc);
}
/* Interrupt entry `entry` of a node as a GIC GSI (SPI 32+n, PPI 16+n). */
static UINT32 fdt_irq_gsi(const fdt_node_t *n, UINT32 entry)
{
    UINTN base = (UINTN)entry * gFdtIrqCells * 4;
    UINT32 type, num;
    if (!n->interrupts || gFdtIrqCells < 2 || base + 8 > n->int_len) { return 0; }
    type = rd_be32v(n->interrupts + base);
    num = rd_be32v(n->interrupts + base + 4);
    return (type == 0 ? 32u : 16u) + num;
}
static void fdt_node_facts(int depth)
{
    fdt_node_t *n = &gFdtNodes[depth];
    int ac = depth > 0 ? (int)gFdtNodes[depth - 1].address_cells : 2;
    int sc = depth > 0 ? (int)gFdtNodes[depth - 1].size_cells : 2;

    if (!gFacts.have_uart &&
        (str_has(n->compatible, "arm,pl011") || str_has(n->compatible, "arm,sbsa-uart") ||
         str_has(n->compatible, "ns16550a") || str_has(n->compatible, "snps,dw-apb-uart"))) {
        UINT64 a, s;
        fdt_reg_pair(n, ac, sc, 0, &a, &s);
        if (a) {
            gFacts.uart_base = a;
            gFacts.uart_size = s ? s : 0x1000;
            gFacts.uart_irq = fdt_irq_gsi(n, 0);
            gFacts.uart_is_pl011 = str_has(n->compatible, "arm,pl011") ||
                                   str_has(n->compatible, "arm,sbsa-uart");
            gFacts.uart_is_16550 = str_has(n->compatible, "ns16550a") ||
                                   str_has(n->compatible, "snps,dw-apb-uart");
            gFacts.uart_reg_shift = str_has(n->compatible, "snps,dw-apb-uart") ? 2 : 0;
            gFacts.have_uart = 1;
            gFacts.uart_src = "firmware FDT";
        }
    }
    if (!gFacts.have_gic && str_has(n->compatible, "arm,gic-v3")) {
        UINT64 a0, s0, a1, s1;
        fdt_reg_pair(n, ac, sc, 0, &a0, &s0);
        fdt_reg_pair(n, ac, sc, 1, &a1, &s1);
        if (n->interrupt_cells >= 2) { gFdtIrqCells = n->interrupt_cells; }
        if (a0 && a1) {
            gFacts.gicd_base = a0; gFacts.gicd_size = s0;
            gFacts.gicr_base = a1; gFacts.gicr_size = s1;
            gFacts.have_gic = 1;
            gFacts.gic_src = "firmware FDT";
        }
    }
    /* arm,armv7-timer: QEMU emits it when the DTB-generating cpu lacks
     * the AArch64 feature (e.g. dumpdtb without -cpu host); same PPI
     * list semantics, identity selection below is order-independent. */
    if (!gFacts.have_timer &&
        (str_has(n->compatible, "arm,armv8-timer") || str_has(n->compatible, "arm,armv7-timer")) &&
        n->int_len >= 4 * gFdtIrqCells) {
        /* DT order (arm gic binding): secure EL1 phys, NS EL1 phys,
         * virtual, hyp phys[, hyp virt]. The kernel consumes the tuple
         * {30,27,26,29} (fallback above; pe_gicv3.c uses [0] as the CNTP
         * PPI and the CNTP line is INTID 30 on QEMU virt), so select by
         * PPI identity, not position: firmware DTB order differs from
         * the old positional assumption (lane X7; QEMU virt.c emits
         * {14,11,10,13} PPIs in binding order). */
        {
            UINT32 g[5];
            int i;
            for (i = 0; i < 5; i++) { g[i] = fdt_irq_gsi(n, (UINT32)i); }
            gFacts.timer_irq[0] = g[0];
            gFacts.timer_irq[1] = g[1];
            gFacts.timer_irq[2] = g[2];
            gFacts.timer_irq[3] = g[3];
            for (i = 0; i < 5; i++) {
                if (g[i] == 30) { gFacts.timer_irq[0] = 30; }
                if (g[i] == 27) { gFacts.timer_irq[1] = 27; }
                if (g[i] == 26) { gFacts.timer_irq[2] = 26; }
                if (g[i] == 29) { gFacts.timer_irq[3] = 29; }
            }
            if (!gFacts.timer_irq[3]) { gFacts.timer_irq[3] = 29; }
        }
        gFacts.have_timer = 1;
        gFacts.timer_src = "firmware FDT";
    }
    if (str_has(n->compatible, "pci-host-ecam-generic")) {
        UINT64 a, s;
        fdt_reg_pair(n, ac, sc, 0, &a, &s);
        if (!gFacts.have_pci && a && s) {
            gFacts.ecam_base = a; gFacts.ecam_size = s;
            gFacts.have_pci = 1;
            gFacts.pci_src = "firmware FDT";
        }
        if (n->ranges && n->ranges_len) {
            UINT32 ecells = 3u + (UINT32)ac + n->size_cells;
            UINTN off;
            for (off = 0; off + ecells * 4u <= n->ranges_len; off += ecells * 4u) {
                const UINT8 *e = n->ranges + off;
                UINT32 hi = rd_be32v(e);
                UINT64 pa = fdt_cells(e + 12, (UINT32)ac);
                UINT64 sz = fdt_cells(e + 12 + (UINT32)ac * 4, n->size_cells);
                UINT32 kind = (hi >> 24) & 0xffu;
                if (!sz) { continue; }
                if (kind == 1 && !gFacts.have_pio) {
                    gFacts.pio_base = pa; gFacts.pio_size = sz; gFacts.have_pio = 1;
                } else if (kind == 2 && !gFacts.have_mmio32) {
                    gFacts.mmio32_base = pa; gFacts.mmio32_size = sz; gFacts.have_mmio32 = 1;
                } else if (kind == 3 && !gFacts.have_mmio64) {
                    gFacts.mmio64_base = pa; gFacts.mmio64_size = sz; gFacts.have_mmio64 = 1;
                }
            }
        }
        if (n->intmap && n->intmap_len && !gFacts.have_prt) {
            /* Parent specifier length is the parent's #interrupt-cells
             * (here gFdtIrqCells, the GIC node's), but QEMU virt.dtb
             * entries carry a 5-cell parent specifier {0,0,type,num,flags}
             * (hw/arm/virt.c create_pcie_irq_map; lane X7). The GIC
             * <type num flags> triple is the LAST 3 parent cells in both
             * encodings, so try the spec stride first, then pc=5; an
             * entry walk that fails validation discards its candidate
             * (previous all-or-nothing semantics kept). */
            UINT32 cic = n->interrupt_cells ? n->interrupt_cells : 1;
            UINT32 pcands[2];
            int ci;
            pcands[0] = gFdtIrqCells;
            pcands[1] = 5;
            for (ci = 0; ci < 2; ci++) {
                UINT32 pc = pcands[ci];
                UINT32 ecells, cnt = 0;
                UINTN off;
                int bad = 0;
                if (pc < 3 || pc > 8) { continue; }
                if (ci && pc == pcands[0]) { continue; }
                ecells = 3u + cic + 1u + pc;
                if ((UINT64)ecells * 4u > n->intmap_len ||
                    n->intmap_len % (ecells * 4u)) { continue; }
                for (off = 0; off + ecells * 4u <= n->intmap_len && !bad; off += ecells * 4u) {
                    const UINT8 *e = n->intmap + off;
                    UINT32 c0 = rd_be32v(e);
                    UINT32 pin = rd_be32v(e + 12);
                    const UINT8 *sp = e + (ecells - 3u) * 4u;
                    UINT32 typ = rd_be32v(sp), num = rd_be32v(sp + 4);
                    UINT32 intid = (typ == 0) ? 32u + num : 16u + num;
                    UINT32 dev = (c0 >> 11) & 0x1fu, fn = (c0 >> 8) & 7u;
                    if (pin < 1 || pin > 4 || typ > 1 || intid < 32 || intid > 1019 ||
                        cnt >= 128) { bad = 1; break; }
                    gFacts.prt_map[cnt][0] = 0;
                    gFacts.prt_map[cnt][1] = dev;
                    gFacts.prt_map[cnt][2] = fn;
                    gFacts.prt_map[cnt][3] = pin;
                    gFacts.prt_map[cnt][4] = intid;
                    cnt++;
                }
                if (!bad && cnt) {
                    gFacts.prt_count = cnt;
                    gFacts.have_prt = 1;
                    gFacts.prt_src = "firmware FDT interrupt-map";
                    break;
                }
            }
        }
    }
    if (str_has(n->compatible, "arm,psci") && n->method &&
        n->method_len >= 4 && str_has(gFacts.psci_src, "fallback")) {
        UINTN i;
        for (i = 0; i < sizeof(gFacts.psci_method) - 1 && i + 1 < n->method_len; i++) {
            gFacts.psci_method[i] = (char)n->method[i];
        }
        gFacts.psci_method[i] = 0;
        gFacts.psci_src = "firmware FDT";
    }
    if ((str_has(n->device_type, "cpu") || str_has(n->name, "cpu@")) &&
        (!n->status[0] || str_has(n->status, "okay") || str_has(n->status, "ok")) &&
        gFacts.ncpu < MAX_BOOT_CPUS && n->reg && n->reg_len >= 4) {
        UINT32 nc = (UINT32)(n->reg_len / 4);
        if (ac > 0 && nc > (UINT32)ac) { nc = (UINT32)ac; }
        if (nc > 2) { nc = 2; } /* MPIDR is at most 2 cells */
        gFacts.cpu_mpidr[gFacts.ncpu] = fdt_cells(n->reg, nc);
        gFacts.ncpu++;
        gFacts.cpu_src = "firmware FDT";
    }
}
static void fdt_facts(const UINT8 *fdt)
{
    UINT32 total, off_struct, off_strings;
    UINT64 off;
    int depth = 0;
    UINTN guard;

    if (rd_be32v(fdt) != FDT_MAGIC) { return; }
    total = rd_be32v(fdt + 4);
    off_struct = rd_be32v(fdt + 8);
    off_strings = rd_be32v(fdt + 12);
    if (total < 56 || total > (16u << 20) ||
        off_struct >= total || off_strings >= total) { return; }
    off = off_struct;
    for (guard = 0; guard < 200000; guard++) {
        UINT32 tok;
        if (off + 4 > total) { break; }
        tok = rd_be32v(fdt + off);
        off += 4;
        if (tok == FDT_END) { break; }
        if (tok == FDT_NOP) { continue; }
        if (tok == FDT_BEGIN_NODE) {
            UINTN nl = 0;
            fdt_node_t *n;
            while (off + nl < total && fdt[off + nl] != 0) { nl++; }
            if (depth < FDT_MAX_DEPTH) {
                n = &gFdtNodes[depth];
                UINTN k;
                for (k = 0; k < sizeof(n->name) - 1 && k < nl; k++) { n->name[k] = (char)fdt[off + k]; }
                n->name[k < sizeof(n->name) ? k : sizeof(n->name) - 1] = 0;
                n->device_type[0] = 0; n->compatible[0] = 0;
                n->status[0] = 0;
                n->reg = 0; n->reg_len = 0; n->interrupts = 0; n->int_len = 0;
                n->method = 0; n->method_len = 0;
                n->ranges = 0; n->ranges_len = 0; n->intmap = 0; n->intmap_len = 0;
                n->address_cells = 2; n->size_cells = 2;
                n->interrupt_cells = 0;
            }
            depth++;
            off += (nl + 1 + 3) & ~(UINT64)3;
            continue;
        }
        if (tok == FDT_END_NODE) {
            if (depth > 0) {
                depth--;
                if (depth < FDT_MAX_DEPTH) { fdt_node_facts(depth); }
            }
            continue;
        }
        if (tok == FDT_PROP) {
            UINT32 len, nameoff;
            const char *nm;
            if (off + 8 > total) { break; }
            len = rd_be32v(fdt + off);
            nameoff = rd_be32v(fdt + off + 4);
            off += 8;
            if (len > total || off + len > total ||
                (UINT64)off_strings + nameoff >= total) { break; }
            nm = (const char *)(fdt + off_strings + nameoff);
            if (depth >= 1 && depth <= FDT_MAX_DEPTH) {
                fdt_node_t *n = &gFdtNodes[depth - 1];
                const UINT8 *v = fdt + off;
                if (memeq(nm, "compatible", 11)) {
                    UINTN k;
                    for (k = 0; k < sizeof(n->compatible) - 1 && k < len; k++) { n->compatible[k] = (char)v[k]; }
                    n->compatible[k] = 0;
                } else if (memeq(nm, "device_type", 12)) {
                    UINTN k;
                    for (k = 0; k < sizeof(n->device_type) - 1 && k < len; k++) { n->device_type[k] = (char)v[k]; }
                    n->device_type[k] = 0;
                } else if (memeq(nm, "status", 7)) {
                    UINTN k;
                    for (k = 0; k < sizeof(n->status) - 1 && k < len; k++) { n->status[k] = (char)v[k]; }
                    n->status[k] = 0;
                } else if (memeq(nm, "reg", 4)) {
                    n->reg = v; n->reg_len = len;
                } else if (memeq(nm, "interrupts", 11)) {
                    n->interrupts = v; n->int_len = len;
                } else if (memeq(nm, "method", 7)) {
                    n->method = v; n->method_len = len;
                } else if (memeq(nm, "ranges", 7)) {
                    n->ranges = v; n->ranges_len = len;
                } else if (memeq(nm, "interrupt-map", 14)) {
                    n->intmap = v; n->intmap_len = len;
                } else if (memeq(nm, "#address-cells", 15)) {
                    n->address_cells = len >= 4 ? rd_be32v(v) : 2;
                } else if (memeq(nm, "#size-cells", 12)) {
                    n->size_cells = len >= 4 ? rd_be32v(v) : 2;
                } else if (memeq(nm, "#interrupt-cells", 17)) {
                    n->interrupt_cells = len >= 4 ? rd_be32v(v) : 3;
                }
            }
            off += (len + 3) & ~(UINT64)3;
            continue;
        }
        break;
    }
}

/* ---- Firmware FDT via fw_cfg / ESP (lane X7) ----
 * EDK2 on QEMU virt installs no DeviceTreeTable config entry even with
 * acpi=off + QEMU -dtb (X6, BULKTEST c408): -dtb bytes go to guest RAM
 * for the arm64 Linux boot protocol, and QEMU adds no automatic fw_cfg
 * DTB entry (hw/arm/virt.c create_fw_cfg). So when the config-table
 * scan misses, look for a real flattened DTB over two standard
 * channels, in order: (1) fw_cfg file "opt/eden/dtb" (QEMU -fw_cfg
 * name=...,file=...; opt/ prefix for externally provided items), or
 * "etc/dtb" if a producer used that name; (2) ESP file \EFI\DTB staged
 * by the image builder. Both are header-validated against the bytes
 * actually read before fdt_facts() trusts them; a miss changes nothing.
 * Lane X10: the fw_cfg base comes from the DT when a DT source that
 * needs no fw_cfg is at hand (the ESP \EFI\DTB is peeked facts-free for
 * its "qemu,fw-cfg-mmio" node before acceptance, so fw_cfg priority is
 * preserved); with no DT source at all (fw_cfg-only boot) the QEMU-virt
 * memmap value below is the documented last-resort fallback. Either way
 * a probe is accepted only when selector 0 answers "QEMU"
 * (fw_cfg_common_realize). An ESP FDT describing no fw_cfg device skips
 * the fallback probe entirely: its base may be unrelated MMIO on real
 * hardware. */
#define FWCFG_BASE_FALLBACK 0x09020000ULL /* documented QEMU-virt fallback (virt.c VIRT_FW_CFG) */
#define FWCFG_MIN_SIZE      0x10ULL /* data window + selector reg must fit the DT reg size */
#define FWCFG_OFF_DATA  0x0ULL
#define FWCFG_OFF_SEL   0x8ULL
#define FWCFG_SEL_SIG   0x0000u
#define FWCFG_SEL_DIR   0x0019u
#define FWCFG_DIR_ENT   64u   /* qemu_fw_cfg.h struct fw_cfg_file */

/* The ctl region is DEVICE_BIG_ENDIAN in QEMU (fw_cfg_ctl_mem_ops):
 * a native LE strh of 0x0019 lands as bytes 19 00 and selects 0x1900
 * (invalid, reads 0) — selector 0 masks the bug (swap-invariant),
 * which is why the signature read succeeded in round 1 (BULKTEST
 * c24/c27: sig=51454d55 count=0). Store the byte-swapped key. */
static void fwcfg_select(UINT16 key) { fw_wr16(gFwCfgProbeBase + FWCFG_OFF_SEL, (UINT16)((key >> 8) | (key << 8))); }
static UINT8 fwcfg_rd8(void) { return fw_rd8(gFwCfgProbeBase + FWCFG_OFF_DATA); }
static UINT32 fwcfg_rd_be32(void)
{
    UINT32 v = 0;
    int i;
    for (i = 0; i < 4; i++) { v = (v << 8) | fwcfg_rd8(); }
    return v;
}
static int fdt_header_ok(const UINT8 *buf, UINT64 len)
{
    UINT32 total, os, ostr;
    if (!buf || len < 56) { return 0; }
    if (rd_be32v(buf) != FDT_MAGIC) { return 0; }
    total = rd_be32v(buf + 4);
    os = rd_be32v(buf + 8);
    ostr = rd_be32v(buf + 12);
    return total >= 56 && (UINT64)total <= len && total <= (16u << 20) &&
           os < total && ostr < total;
}
static int fw_name_eq(const char *entry, const char *want)
{
    UINTN i = 0;
    while (want[i]) {
        if (entry[i] != want[i]) { return 0; }
        i++;
    }
    return entry[i] == 0;
}
/* x10-probe:begin */
/* Shallow FDT scan for a "qemu,fw-cfg-mmio" node: returns its first reg
 * pair decoded with the parent node's cell counts. No loader facts are
 * touched, so a candidate FDT (ESP \EFI\DTB) may be peeked before it is
 * accepted or loses to fw_cfg. */
static int x10_prop_eq(const char *nm, const char *want)
{
    UINTN i = 0;
    while (want[i] && nm[i] == want[i]) { i++; }
    return want[i] == 0 && nm[i] == 0;
}
static int x10_bytes_has(const UINT8 *v, UINT32 len, const char *needle)
{
    UINT32 nl = 0, i, j;
    while (needle[nl]) { nl++; }
    if (len < nl) { return 0; }
    for (i = 0; i + nl <= len; i++) {
        for (j = 0; j < nl && v[i + j] == (UINT8)needle[j]; j++) { }
        if (j == nl) { return 1; }
    }
    return 0;
}
static int fdt_fwcfg_reg(const UINT8 *fdt, UINT64 *addr, UINT64 *size)
{
    UINT32 total, off_struct, off_strings;
    UINT64 off;
    UINT32 ac[16], sc[16];
    const UINT8 *regp[16];
    UINT32 regl[16];
    int compat[16], dis[16];
    int depth = -1, ret = 0;
    UINTN guard;
    *addr = 0; *size = 0;
    if (!fdt || fdt_be32(fdt) != FDT_MAGIC) { return 0; }
    total = fdt_be32(fdt + 4);
    off_struct = fdt_be32(fdt + 8);
    off_strings = fdt_be32(fdt + 12);
    if (total < 56 || total > (16u << 20) ||
        off_struct >= total || off_strings >= total) { return 0; }
    off = off_struct;
    for (guard = 0; guard < 200000; guard++) {
        UINT32 tok;
        if (off + 4 > total) { break; }
        tok = fdt_be32(fdt + off);
        off += 4;
        if (tok == FDT_END) { break; }
        if (tok == FDT_NOP) { continue; }
        if (tok == FDT_BEGIN_NODE) {
            UINTN nl = 0;
            while (off + nl < total && fdt[off + nl] != 0) { nl++; }
            if (off + nl >= total) { break; }
            off += (nl + 1 + 3) & ~(UINT64)3;
            depth++;
            if (depth >= 16) { break; }
            ac[depth] = 2; sc[depth] = 2; regp[depth] = 0; regl[depth] = 0;
            compat[depth] = 0; dis[depth] = 0;
            continue;
        }
        if (tok == FDT_END_NODE) {
            if (depth < 0) { break; }
            if (compat[depth] && !dis[depth] && regp[depth]) {
                UINT32 pac = depth ? ac[depth - 1] : 2;
                UINT32 psc = depth ? sc[depth - 1] : 2;
                if (pac >= 1 && pac <= 2 && psc <= 2 &&
                    regl[depth] >= (pac + psc) * 4) {
                    UINT32 i;
                    UINT64 a = 0, s = 0;
                    for (i = 0; i < pac; i++) { a = (a << 32) | fdt_be32(regp[depth] + i * 4); }
                    for (i = 0; i < psc; i++) { s = (s << 32) | fdt_be32(regp[depth] + (pac + i) * 4); }
                    if (a) { *addr = a; *size = s; ret = 1; }
                }
            }
            depth--;
            if (ret) { break; }
            continue;
        }
        if (tok == FDT_PROP) {
            UINT32 len, nameoff;
            const char *nm;
            if (off + 8 > total) { break; }
            len = fdt_be32(fdt + off);
            nameoff = fdt_be32(fdt + off + 4);
            off += 8;
            if (len > total || off + len > total ||
                (UINT64)off_strings + nameoff >= total) { break; }
            nm = (const char *)(fdt + off_strings + nameoff);
            if (depth >= 0) {
                const UINT8 *v = fdt + off;
                if (x10_prop_eq(nm, "compatible")) {
                    compat[depth] = x10_bytes_has(v, len, "qemu,fw-cfg-mmio");
                } else if (x10_prop_eq(nm, "reg")) {
                    regp[depth] = v; regl[depth] = len;
                } else if (x10_prop_eq(nm, "status") && len >= 8 &&
                           x10_bytes_has(v, len, "disabled")) {
                    dis[depth] = 1;
                } else if (x10_prop_eq(nm, "#address-cells") && len >= 4) {
                    ac[depth] = fdt_be32(v);
                } else if (x10_prop_eq(nm, "#size-cells") && len >= 4) {
                    sc[depth] = fdt_be32(v);
                }
            }
            off += (len + 3) & ~(UINT64)3;
            continue;
        }
        break;
    }
    return ret;
}
/* x10-probe:end */
static int fwcfg_try_dtb(EFI_SYSTEM_TABLE *st, UINT64 base, const char *base_src)
{
    static const char *names[2] = { "opt/eden/dtb", "etc/dtb" };
    UINT16 sels[2] = { 0, 0 };
    UINT32 sizes[2] = { 0, 0 };
    UINT8 sig[4];
    UINT32 count, i;
    int k, hit = -1;
    EFI_BOOT_SERVICES *bs = st ? st->BootServices : 0;
    EFI_PHYSICAL_ADDRESS addr = 0;
    UINT8 *buf;
    UINTN pages;

    if (!base) { return 0; }
    gFwCfgProbeBase = base;
    gFwCfgBaseSrc = base_src;
    fwcfg_select(FWCFG_SEL_SIG);
    for (i = 0; i < 4; i++) { sig[i] = fwcfg_rd8(); }
    for (i = 0; i < 4; i++) { gFwCfgSig[i] = sig[i]; }
    if (!memeq(sig, "QEMU", 4)) { return 0; }
    fwcfg_select(FWCFG_SEL_DIR);
    count = fwcfg_rd_be32();
    gFwCfgRawCount = count;
    if (!count || count > 64) { return 0; }
    gFwCfgDirCount = count;
    for (i = 0; i < count; i++) {
        UINT32 sz = fwcfg_rd_be32();
        UINT16 esel = (UINT16)(((UINT16)fwcfg_rd8() << 8) | fwcfg_rd8());
        char nm[57];
        UINT32 j;
        (void)fwcfg_rd8(); (void)fwcfg_rd8(); /* reserved */
        for (j = 0; j < 56; j++) { nm[j] = (char)fwcfg_rd8(); }
        nm[56] = 0;
        for (k = 0; k < 2; k++) {
            if (fw_name_eq(nm, names[k])) { sels[k] = esel; sizes[k] = sz; }
        }
    }
    for (k = 0; k < 2; k++) {
        if (sizes[k] && sels[k]) { hit = k; break; }
    }
    if (hit < 0 || sizes[hit] < 56 || sizes[hit] > (16u << 20) || !bs) { return 0; }
    pages = (sizes[hit] + EFI_PAGE_SIZE - 1) >> EFI_PAGE_SHIFT;
    if (EFI_ERROR(bs->AllocatePages(0 /*AnyPages*/, EfiLoaderData, pages, &addr))) { return 0; }
    buf = (UINT8 *)(UINTN)addr;
    fwcfg_select(sels[hit]);
    for (i = 0; i < sizes[hit]; i++) { buf[i] = fwcfg_rd8(); }
    if (!fdt_header_ok(buf, sizes[hit])) {
        bs->FreePages(addr, pages);
        return 0;
    }
    gFacts.fdt = buf;
    gFacts.have_fdt = 1;
    gFacts.fw_source |= EDEN_FW_FDT;
    gFwAltFdt = buf;
    gFwAltFdtChan = "fw_cfg";
    gFwAltFdtBytes = sizes[hit];
    fdt_facts(buf);
    return 1;
}
/* Lane X10: load without accepting, so platform_discover can peek at
 * the ESP FDT (fw_cfg node) before deciding the channel winner. */
static int esp_load_dtb(EFI_SYSTEM_TABLE *st, EFI_HANDLE image_handle,
                        UINT8 **out_buf, UINT64 *out_sz, UINTN *out_cap)
{
    static EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_BOOT_SERVICES *bs = st ? st->BootServices : 0;
    EFI_LOADED_IMAGE_PROTOCOL *loaded = 0;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    void *buf = 0;
    UINTN sz = 0, cap = 0;

    *out_buf = 0; *out_sz = 0; *out_cap = 0;
    if (!bs || !image_handle) { return 0; }
    if (EFI_ERROR(bs->HandleProtocol(image_handle, &loaded_guid, (void **)&loaded)) || !loaded) { return 0; }
    if (EFI_ERROR(bs->HandleProtocol(loaded->DeviceHandle, &sfs_guid, (void **)&fs)) || !fs) { return 0; }
    if (EFI_ERROR(read_file(bs, fs, u"\\EFI\\DTB", &buf, &sz, &cap))) { return 0; }
    if (!fdt_header_ok((const UINT8 *)buf, sz)) {
        bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf, cap >> EFI_PAGE_SHIFT);
        return 0;
    }
    *out_buf = (UINT8 *)buf;
    *out_sz = sz;
    *out_cap = cap;
    return 1;
}
static void esp_accept_dtb(const UINT8 *buf, UINT64 sz)
{
    gFacts.fdt = buf;
    gFacts.have_fdt = 1;
    gFacts.fw_source |= EDEN_FW_FDT;
    gFwAltFdt = buf;
    gFwAltFdtChan = "ESP";
    gFwAltFdtBytes = sz;
    fdt_facts(buf);
}

/* Lane X12: validity probe for the QEMU-virt ECAM fallback geometry
 * (0x4010000000+0x10000000, highmem+2G virt). Accepted only when bus 0
 * device 0 function 0 reads back a stable, plausible PCI header:
 * vendor/device neither 0 nor 0xffff (an unassigned window reads 0 and
 * an absent function reads 0xffffffff, the kernel bridge's evidence,
 * EdenPCIECAMBridge.cpp) and header type 0. Runs only when firmware
 * described no PCI at all; the caller logs the verdict, never silent. */
static int ecam_fallback_probe(UINT64 base, UINT32 *id_out)
{
    UINT32 id1, id2, hdr;
    if (base & 0xfffffULL) { if (id_out) { *id_out = 0; } return 0; }
    id1 = mmio_rd32(base);
    id2 = mmio_rd32(base);
    hdr = mmio_rd32(base + 0x0c);
    if (id_out) { *id_out = id1; }
    if (id1 != id2) { return 0; }
    if ((id1 & 0xffffu) == 0 || (id1 & 0xffffu) == 0xffffu) { return 0; }
    if ((id1 >> 16) == 0 || (id1 >> 16) == 0xffffu) { return 0; }
    if (((hdr >> 16) & 0x7fu) != 0) { return 0; }
    return 1;
}

/* One discovery pass at loader entry, before the first [loader] line: the
 * console address itself must come from firmware. Logging happens in
 * platform_log() after pl011_init(). */
static void platform_discover(EFI_SYSTEM_TABLE *st, EFI_HANDLE image_handle)
{
    static EFI_GUID dt_guid = EFI_DEVICE_TREE_TABLE_GUID;
    const UINT8 *t;
    UINT32 len;

    gFacts.psci_method[0] = 'h'; gFacts.psci_method[1] = 'v'; gFacts.psci_method[2] = 'c';
    gFacts.psci_method[3] = 0;
    gFacts.psci_src = "fallback";

    gFacts.fdt = (const UINT8 *)config_table(st, &dt_guid);
    if (gFacts.fdt) {
        gFacts.have_fdt = 1;
        gFacts.fw_source |= EDEN_FW_FDT;
        fdt_facts(gFacts.fdt);
    } else {
        /* Lane X10: peek the ESP FDT for its fw-cfg node first. A DT
         * base keeps fw_cfg priority (X9) without the hardcoded value;
         * an ESP FDT with no usable fw-cfg node is accepted directly
         * (fallback probe skipped, see FWCFG_BASE_FALLBACK note); only
         * with no ESP DTB at all does the documented fallback apply. */
        UINT8 *esp_buf = 0;
        UINT64 esp_sz = 0, fw_base = 0, fw_size = 0;
        UINTN esp_cap = 0;
        EFI_BOOT_SERVICES *bs = st ? st->BootServices : 0;
        if (esp_load_dtb(st, image_handle, &esp_buf, &esp_sz, &esp_cap) &&
            fdt_fwcfg_reg(esp_buf, &fw_base, &fw_size) &&
            fw_size >= FWCFG_MIN_SIZE) {
            if (fwcfg_try_dtb(st, fw_base, "firmware FDT fw-cfg node")) {
                if (bs) {
                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)esp_buf,
                                  esp_cap >> EFI_PAGE_SHIFT);
                }
            } else {
                esp_accept_dtb(esp_buf, esp_sz);
            }
        } else if (esp_buf) {
            gFwCfgNodeAbsent = 1;
            esp_accept_dtb(esp_buf, esp_sz);
        } else if (fwcfg_try_dtb(st, FWCFG_BASE_FALLBACK, "QEMU-virt fallback")) {
            /* fw_cfg FDT facts + fw_source set by fwcfg_try_dtb (lane X7). */
        }
    }

    t = 0; len = 0;
    {
        const UINT8 *rsdp = acpi_find(st, "APIC", &len);
        if (rsdp) { t = rsdp; acpi_parse_madt(t, len); }
    }
    {
        UINT32 l2 = 0;
        const UINT8 *g = acpi_find(st, "GTDT", &l2);
        if (g) { acpi_parse_gtdt(g, l2); }
    }
    {
        UINT32 l2 = 0;
        const UINT8 *s = acpi_find(st, "SPCR", &l2);
        if (s) { acpi_parse_spcr(s, l2); }
    }
    {
        UINT32 l2 = 0;
        const UINT8 *m = acpi_find(st, "MCFG", &l2);
        if (m) { acpi_parse_mcfg(m, l2); }
    }
    acpi_parse_dsdt_pci(st);
    {
        UINT32 l2 = 0;
        const UINT8 *f = acpi_find(st, "FACP", &l2);
        if (f) { acpi_parse_fadt(f, l2); }
    }
    /* ACPI present if the RSDP was found: re-check cheaply (acpi_find of
     * any signature returns 0 only without a valid RSDP). */
    {
        UINT32 l2 = 0;
        if (acpi_find(st, "APIC", &l2) || acpi_find(st, "SPCR", &l2)) {
            gFacts.fw_source |= EDEN_FW_ACPI;
        }
    }

    /* Last-resort QEMU-virt fallbacks, each logged by platform_log(). */
    if (!gFacts.have_uart) {
        gFacts.uart_base = PL011_BASE_FALLBACK;
        gFacts.uart_size = 0x1000;
        gFacts.uart_irq = 33;
        gFacts.uart_is_pl011 = 1;
        gFacts.uart_src = "fallback QEMU virt";
        gFacts.fw_source |= EDEN_FW_FABRICATED;
    }
    if (!gFacts.have_gic) {
        gFacts.gicd_base = GICD_BASE_FALLBACK; gFacts.gicd_size = 0x10000ULL;
        gFacts.gicr_base = GICR_SCAN_BASE_FALLBACK; gFacts.gicr_size = 0;
        gFacts.gic_src = "fallback QEMU virt";
        gFacts.fw_source |= EDEN_FW_FABRICATED;
    }
    if (!gFacts.have_timer) {
        gFacts.timer_irq[0] = 30; gFacts.timer_irq[1] = 27;
        gFacts.timer_irq[2] = 26; gFacts.timer_irq[3] = 29;
        gFacts.timer_src = "fallback QEMU virt (EL2 virt PPI 29 always)";
        gFacts.fw_source |= EDEN_FW_FABRICATED;
    }
    if (!gFacts.have_pci) {
        /* Lane X12: the virt ECAM geometry is a last resort accepted
         * only if a host bridge actually answers there (probe above);
         * on firmware describing no PCI and no such bridge, publish no
         * ECAM at all instead of a guessed address. */
        gFacts.ecam_fallback_checked = 1;
        if (ecam_fallback_probe(ECAM_BASE_FALLBACK, &gFacts.ecam_fallback_id)) {
            gFacts.ecam_base = ECAM_BASE_FALLBACK; gFacts.ecam_size = 0x10000000ULL;
            gFacts.pci_fallback_valid = 1;
            gFacts.pci_src = "fallback QEMU virt (ECAM probe-validated)";
            gFacts.fw_source |= EDEN_FW_FABRICATED;
        } else {
            gFacts.ecam_base = 0; gFacts.ecam_size = 0;
            gFacts.pci_src = "none (QEMU-virt ECAM fallback refused: no host bridge)";
        }
    }
    /* MMIO32/PIO windows: firmware _CRS/FDT ranges win. The virt windows
     * are accepted only together with a probe-validated virt ECAM (same
     * machine identification); with firmware ECAM but unparseable _CRS
     * (Docs/X3.md INFO_NEEDED) no window is published -- a guessed
     * window on a real machine would misdirect BAR assignment. */
    if (!gFacts.have_mmio32 && gFacts.pci_fallback_valid) {
        gFacts.mmio32_base = MMIO32_BASE_FALLBACK; gFacts.mmio32_size = 0x2eff0000ULL;
        gFacts.mmio32_fallback_valid = 1;
        gFacts.fw_source |= EDEN_FW_FABRICATED;
    }
    if (!gFacts.have_pio && gFacts.pci_fallback_valid) {
        gFacts.pio_base = PIO_BASE_FALLBACK; gFacts.pio_size = 0x00010000ULL;
        gFacts.pio_fallback_valid = 1;
        gFacts.fw_source |= EDEN_FW_FABRICATED;
    }
    if (!gFacts.ncpu) {
        gFacts.ncpu = 1;
        gFacts.cpu_src = "fallback (GICR scan / PSCI probe)";
        gFacts.fw_source |= EDEN_FW_FABRICATED;
    }

    /* Discover SMBIOS 3.x / 2.x and ACPI 2.0 / 1.0 configuration tables. */
    {
        static EFI_GUID smbios3_g = EDENBOOT_SMBIOS3_TABLE_GUID_INIT;
        static EFI_GUID smbios_g  = EDENBOOT_SMBIOS_TABLE_GUID_INIT;
        static EFI_GUID acpi20_g  = EDENBOOT_ACPI20_TABLE_GUID_INIT;
        static EFI_GUID acpi10_g  = EDENBOOT_ACPI10_TABLE_GUID_INIT;
        gFwTables.smbios3_phys = (UINT64)(UINTN)config_table(st, &smbios3_g);
        gFwTables.smbios_phys  = (UINT64)(UINTN)config_table(st, &smbios_g);
        gFwTables.acpi20_phys  = (UINT64)(UINTN)config_table(st, &acpi20_g);
        gFwTables.acpi10_phys  = (UINT64)(UINTN)config_table(st, &acpi10_g);
    }
    smbios_system_discover();

    /* Console driver selection: drive PL011 or 16550/DW-APB directly when
     * firmware describes one; else fall back to ConOut mirror. */
    if (gFacts.have_uart && gFacts.uart_is_pl011) {
        gPl011Base = gFacts.uart_base;
        gPl011Usable = 1;
        gUart16550Usable = 0;
    } else if (gFacts.have_uart && gFacts.uart_is_16550) {
        gPl011Usable = 0;
        gUart16550Base = gFacts.uart_base;
        gUart16550Shift = gFacts.uart_reg_shift;
        gUart16550Usable = 1;
    } else if (gFacts.have_uart) {
        gPl011Usable = 0;
        gUart16550Usable = 0;
    }
}

static void platform_log(void)
{
    loader_log(LOG_INFO, "platform: firmware source%s%s%s",
               (gFacts.fw_source & EDEN_FW_FDT) ? " FDT" : "",
               (gFacts.fw_source & EDEN_FW_ACPI) ? " ACPI" : "",
               (gFacts.fw_source & EDEN_FW_FABRICATED) ? " + fabricating fallbacks" : "");
    if (gFwAltFdt) {
        loader_log(LOG_INFO, "platform: FDT via %s %llu bytes (source firmware FDT)",
                   gFwAltFdtChan, (unsigned long long)gFwAltFdtBytes);
    } else if (!gFacts.have_fdt && gFwCfgDirCount) {
        loader_log(LOG_INFO, "platform: fw_cfg present (%u file entries), no DTB entry; fallback unchanged",
                   (unsigned)gFwCfgDirCount);
    } else if (!gFacts.have_fdt) {
        loader_log(LOG_INFO, "platform: no usable fw_cfg DTB sig=%02x%02x%02x%02x count=%u; fallback unchanged",
                   (unsigned)gFwCfgSig[0], (unsigned)gFwCfgSig[1],
                   (unsigned)gFwCfgSig[2], (unsigned)gFwCfgSig[3],
                   (unsigned)gFwCfgRawCount);
    }
    if (gFwCfgProbeBase) {
        loader_log(LOG_INFO, "platform: fw_cfg base 0x%016llx (source %s)",
                   (unsigned long long)gFwCfgProbeBase,
                   gFwCfgBaseSrc ? gFwCfgBaseSrc : "unknown");
    } else if (gFwCfgNodeAbsent) {
        loader_log(LOG_INFO, "platform: fw_cfg: no usable fw-cfg node in firmware FDT; fallback probe skipped");
    }
    loader_log(LOG_INFO, "platform: console %s 0x%016llx %s",
               gPl011Usable ? "PL011" : (gUart16550Usable ? "16550" : "none"),
               (UINT64)(gPl011Usable || gUart16550Usable) ? gFacts.uart_base : 0,
               (gPl011Usable || gUart16550Usable) ? gFacts.uart_src : "(ConOut mirror only)");
    loader_log(LOG_INFO, "platform: SMBIOS3=0x%llx SMBIOS2=0x%llx ACPI20=0x%llx ACPI10=0x%llx",
               gFwTables.smbios3_phys, gFwTables.smbios_phys,
               gFwTables.acpi20_phys, gFwTables.acpi10_phys);
    if (gSmbiosSystem.valid) {
        loader_log(LOG_INFO, "platform: SMBIOS Type1 manufacturer=\"%s\" product=\"%s\" version=\"%s\"",
                   gSmbiosSystem.manufacturer, gSmbiosSystem.product,
                   gSmbiosSystem.version);
    } else {
        loader_log(LOG_INFO, "platform: SMBIOS Type1 system information unavailable");
    }
    loader_log(LOG_INFO, "platform: GICD 0x%016llx GICR 0x%016llx (source %s)",
               gFacts.gicd_base, gFacts.gicr_base, gFacts.gic_src);
    loader_log(LOG_INFO, "platform: timer PPIs %u %u %u %u (source %s)",
               (unsigned)gFacts.timer_irq[0], (unsigned)gFacts.timer_irq[1],
               (unsigned)gFacts.timer_irq[2], (unsigned)gFacts.timer_irq[3],
               gFacts.timer_src);
    loader_log(LOG_INFO, "platform: PCI ECAM 0x%016llx+0x%llx (source %s)",
               gFacts.ecam_base, gFacts.ecam_size, gFacts.pci_src);
    if (gFacts.ecam_fallback_checked) {
        loader_log(LOG_INFO, "platform: ECAM fallback probe 0x%016llx id=0x%08x: %s",
                   (UINT64)ECAM_BASE_FALLBACK, gFacts.ecam_fallback_id,
                   gFacts.pci_fallback_valid ? "host bridge present, fallback accepted"
                                             : "no host bridge, fallback refused");
    }
    loader_log(LOG_INFO, "platform: PCI MMIO32 0x%016llx+0x%llx PIO 0x%016llx+0x%llx (source %s)",
               gFacts.mmio32_base, gFacts.mmio32_size,
               gFacts.pio_base, gFacts.pio_size,
               (gFacts.have_mmio32 && gFacts.have_pio) ? "firmware _CRS/ranges"
                   : (gFacts.pci_fallback_valid ? "fallback QEMU virt (ECAM probe-validated; _CRS unparseable, Docs/X3.md)"
                                                : "none published (QEMU-virt window fallback refused; Docs/X3.md INFO_NEEDED)"));
    loader_log(LOG_INFO, "platform: PCI MMIO64 0x%016llx+0x%llx (source %s)",
               gFacts.mmio64_base, gFacts.mmio64_size,
               gFacts.have_mmio64 ? "firmware _CRS/ranges" : "none published");
    loader_log(LOG_INFO, "platform: PCI INTx %u entries (source %s)",
               (unsigned)(gFacts.have_prt ? gFacts.prt_count : 32),
               gFacts.have_prt ? gFacts.prt_src : "fallback QEMU virt dev0-7");
    loader_log(LOG_INFO, "platform: PCI AML DSDT (source %s)",
               gFacts.dsdt_src ? gFacts.dsdt_src : "none found");
    loader_log(LOG_INFO, "platform: cpus %u (source %s) boot mpidr 0x%016llx",
               (unsigned)gFacts.ncpu, gFacts.cpu_src, rd_mpidr());
    loader_log(LOG_INFO, "platform: PSCI method %s (source %s)",
               gFacts.psci_method, gFacts.psci_src);
}

static UINT64 build_device_tree(EFI_BOOT_SERVICES *bs, UINT8 *buf, UINT64 cntfrq, UINT64 mpidr,
                                const char *chosen_args, UINTN chosen_len,
                                UINT32 ncpu, UINT64 redist_size, const char *root_model,
                                UINT64 boot_time, UINT64 dram_base, UINT64 dram_size)
{
    UINT8 seed[256];
    UINTN i;
    for (i = 0; i < sizeof(seed); i++) { seed[i] = (UINT8)(i * 37u + 11u); }
    /* Randomness beyond this is booter work; seed content is opaque to consumers
     * (pe_gen.c zeroes it in place) so a fixed pattern only hurts entropy, not boot.
     * 256 = 4 * SHA512_DIGEST_LENGTH: osfmk/prng/prng_random.c requests that much
     * on arm64 and panics on a short read. */
    bs->SetMem(buf, (UINTN)BD_DT_CAP, 0);
    gDtBuf = buf; gDtP = buf;
    /* root: name, compatible, model (lane A2h; compatible stays the
     * expert match key, model carries firmware identity) and boot time
     * (lane A17: UTC seconds from EFI GetTime, u64, 0 = unknown). */
    WU32(4); WU32((gFacts.ecam_base ? 6 : 5) + (gProductName[0] ? 1 : 0));
    /* chosen, cpus, arm-io, psci, efi, [product], [pci] */
    wprop_str("name", "");
    wprop_str("compatible", "qemu-virt");
    wprop_str("model", (root_model && root_model[0]) ? root_model : "GenericPC1,1");
    wprop_u64("ravyn-boot-time", boot_time);
    /* chosen (firmware-version: read by pe_init.c on /chosen; dram-base/size:
     * read by osfmk/arm/arm_init.c before arm_vm_init; smbios-table/acpi-rsdp
     * + eden-display for P8-HW-1 bare-metal readiness) */
    {
        UINT64 smbios_p = gFwTables.smbios3_phys ? gFwTables.smbios3_phys : gFwTables.smbios_phys;
        UINT64 acpi_p   = gFwTables.acpi20_phys  ? gFwTables.acpi20_phys  : gFwTables.acpi10_phys;
        UINT32 chosen_props = 6u + (smbios_p ? 1u : 0u) + (acpi_p ? 1u : 0u);
        WU32(chosen_props); WU32(2); /* memory-map, eden-display */
        wprop_str("name", "chosen");
        wprop_bytes("boot-args", chosen_args, chosen_len + 1);
        wprop_bytes("random-seed", seed, sizeof(seed));
        wprop_str("firmware-version", "EdenBoot BOOTAA64");
        wprop_u64("dram-base", dram_base);
        wprop_u64("dram-size", dram_size);
        if (smbios_p) { wprop_u64("smbios-table", smbios_p); }
        if (acpi_p)   { wprop_u64("acpi-rsdp", acpi_p); }
    }
    /* memory-map (required: arm_vm_prot_init asserts it exists, arm64/arm_vm_init.c:1069) */
    WU32(1); WU32(0);
    wprop_str("name", "memory-map");
    /* eden-display (P8-HW-1: GOP pixel format, geometry, channel masks, EDID) */
    {
        UINT32 dprops = 9u + (gDisplayInfo.edid_len > 0 ? 1u : 0u);
        WU32(dprops); WU32(0);
        wprop_str("name", "eden-display");
        wprop_str("pixel-format", gDisplayInfo.valid ? gDisplayInfo.pixel_format_name : "None");
        wprop_u32("width", gDisplayInfo.width);
        wprop_u32("height", gDisplayInfo.height);
        wprop_u32("row-bytes", gDisplayInfo.row_bytes);
        wprop_u32("red-mask", gDisplayInfo.red_mask);
        wprop_u32("green-mask", gDisplayInfo.green_mask);
        wprop_u32("blue-mask", gDisplayInfo.blue_mask);
        wprop_u32("reserved-mask", gDisplayInfo.reserved_mask);
        if (gDisplayInfo.edid_len > 0) {
            wprop_bytes("edid", gDisplayInfo.edid, gDisplayInfo.edid_len);
        }
    }
    /* product (readable machine name from loader identity; read by
     * System Information through IODeviceTree:/product product-name) */
    if (gProductName[0]) {
        WU32(2); WU32(0);
        wprop_str("name", "product");
        wprop_str("product-name", gProductName);
    }
    /* cpus (lane X3: firmware MADT/FDT MPIDRs first; GICR TYPER.Last scan
     * supplies the count only when firmware described none; sequential
     * Aff0 synthesis is the last logged fallback, contract §6/§8) */
    { UINT32 fw = gFacts.ncpu, pub, ci, boot_idx = 0;
      if (ncpu < 1) { ncpu = 1; }
      pub = fw > ncpu ? fw : ncpu;
      if (pub > MAX_BOOT_CPUS) { pub = MAX_BOOT_CPUS; }
      for (ci = 0; ci < fw && ci < MAX_BOOT_CPUS; ci++) {
          if ((gFacts.cpu_mpidr[ci] & 0xffULL) == (mpidr & 0xffULL)) { boot_idx = ci; }
      }
      WU32(1); WU32(pub);
      wprop_str("name", "cpus");
      for (ci = 0; ci < pub; ci++) {
        UINT64 reg = (ci < fw) ? gFacts.cpu_mpidr[ci] :
            ((ci == boot_idx) ? mpidr : ((mpidr & ~0xffULL) | (UINT64)ci));
        WU32(5); WU32(0);
        wprop_str("name", "cpu");
        wprop_str("state", ci == boot_idx ? "running" : "idle");
        wprop_u64("reg", reg);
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
    /* uart0 (interrupt-parent=1: GIC phandle, A1d.md loader DT fix;
     * lane X3: base/size/irq from SPCR or firmware FDT) */
    WU32(6); WU32(0);
    wprop_str("name", "uart0");
    wprop_str("compatible", (gFacts.uart_is_16550 && !gFacts.uart_is_pl011) ? "ns16550a" : "arm,pl011");
    wprop_reg2("reg", gFacts.uart_base, gFacts.uart_size ? gFacts.uart_size : 0x1000ULL);
    wprop_u32("interrupts", gFacts.uart_irq);
    wprop_u32("interrupt-parent", 1);
    wprop_str("boot-console", "");
    /* interrupt-controller (GICv3). #interrupt-cells/#address-cells/
     * AAPL,phandle register it as an interrupt parent in IOKit's
     * AddPHandle (IODeviceTreeSupport.cpp); without them
     * IODeviceTreeAlloc loops forever (A1d.md). Lane X3: GICD/GICR
     * from MADT or firmware FDT. */
    { UINT64 r[4]; r[0] = gFacts.gicd_base; r[1] = gFacts.gicd_size ? gFacts.gicd_size : 0x10000ULL;
      r[2] = gFacts.gicr_base; r[3] = redist_size; /* n RD(64K)+SGI(64K) frames */
      WU32(7); WU32(0);
      wprop_str("name", "interrupt-controller");
      wprop_str("interrupt-controller", "master");
      wprop_str("compatible", "arm,gic-v3");
      wprop_bytes("reg", r, sizeof(r));
      wprop_u32("#interrupt-cells", 1);
      wprop_u32("#address-cells", 0);
      wprop_u32("AAPL,phandle", 1);
    }
    /* timer (interrupt-parent=1: GIC phandle, A1d.md loader DT fix;
     * lane X3: PPI numbers from GTDT or firmware FDT) */
    { WU32(5); WU32(0);
      wprop_str("name", "timer");
      wprop_str("device_type", "timer");
      wprop_str("compatible", "arm,armv8-timer");
      wprop_bytes("interrupts", gFacts.timer_irq, sizeof(gFacts.timer_irq));
      wprop_u32("interrupt-parent", 1);
    }
    /* psci (lane A2d; conduit from firmware FDT when described, else the
     * documented QEMU-virt HVC fallback, contract §6) */
    WU32(3); WU32(0);
    wprop_str("name", "psci");
    wprop_str("compatible", "arm,psci-0.2");
    wprop_str("method", gFacts.psci_method);
    /* efi/configuration-table (P8-HW-1: forward SMBIOS 3.x/2.x & ACPI 2.0/1.0) */
    {
        UINT32 ct_props = 1u
            + (gFwTables.smbios3_phys ? 1u : 0u)
            + (gFwTables.smbios_phys  ? 1u : 0u)
            + (gFwTables.acpi20_phys  ? 1u : 0u)
            + (gFwTables.acpi10_phys  ? 1u : 0u);
        WU32(1); WU32(1);
        wprop_str("name", "efi");
        WU32(ct_props); WU32(0);
        wprop_str("name", "configuration-table");
        if (gFwTables.smbios3_phys) { wprop_u64("smbios3-table", gFwTables.smbios3_phys); }
        if (gFwTables.smbios_phys)  { wprop_u64("smbios-table",  gFwTables.smbios_phys); }
        if (gFwTables.acpi20_phys)  { wprop_u64("acpi-20-table", gFwTables.acpi20_phys); }
        if (gFwTables.acpi10_phys)  { wprop_u64("acpi-10-table", gFwTables.acpi10_phys); }
    }
    /* pci (root child, lane A2f per A7.md §5): ECAM from MCFG or firmware
     * FDT when described; QEMU virt values are the logged fallback.
     * Lane X5: mmio64-reg published when firmware describes it (_CRS
     * QWordMemory / FDT ranges). interrupt-map is the EdenOS 5xu64
     * encoding ({bus,dev,fn,pin,GIC INTID}) from firmware _PRT or FDT
     * interrupt-map when present; the fallback synthesis below stays
     * the QEMU virt map (INTID = 35 + ((pin-1+dev) % 4), AHCI dev2
     * fn0 pin1 -> 37) for firmware that describes neither. */
    if (gFacts.ecam_base) { /* lane X12: omitted entirely when the ECAM fallback was refused */
    { static UINT64 map[128 * 5]; UINTN n = 0; UINT32 dev, pin, i;
      UINTN map_bytes;
      int have_mmio32_pub = gFacts.have_mmio32 || gFacts.mmio32_fallback_valid;
      int have_pio_pub = gFacts.have_pio || gFacts.pio_fallback_valid;
      int windows_refused = !have_mmio32_pub || !have_pio_pub;
      if (gFacts.have_prt) {
          for (i = 0; i < gFacts.prt_count; i++)
              for (UINT32 k = 0; k < 5; k++) { map[n++] = gFacts.prt_map[i][k]; }
      } else {
          for (dev = 0; dev < 8; dev++)
            for (pin = 1; pin <= 4; pin++) {
                map[n++] = 0; map[n++] = dev; map[n++] = 0; map[n++] = pin;
                map[n++] = 35 + ((pin - 1 + dev) & 3u);
            }
      }
      map_bytes = n * 8;
      WU32(4 + (have_mmio32_pub ? 1 : 0) + (have_pio_pub ? 1 : 0) +
           (gFacts.have_mmio64 ? 1 : 0) + (windows_refused ? 1 : 0)); WU32(0);
      wprop_str("name", "pci");
      wprop_str("compatible", "pci-host-ecam-generic");
      wprop_reg2("reg", gFacts.ecam_base, gFacts.ecam_size);
      if (have_mmio32_pub) {
          wprop_reg2("mmio32-reg", gFacts.mmio32_base, gFacts.mmio32_size);
      }
      if (gFacts.have_mmio64) {
          wprop_reg2("mmio64-reg", gFacts.mmio64_base, gFacts.mmio64_size);
      }
      if (have_pio_pub) {
          wprop_reg2("pio-reg", gFacts.pio_base, gFacts.pio_size);
      }
      if (windows_refused) {
          /* Kernel must not substitute its virt windows (lane X12). */
          wprop_str("ravyn-pci-no-window-fallback", "1");
      }
      wprop_bytes("interrupt-map", map, map_bytes);
      /* No interrupt-controller-name until an IOInterruptController for
       * the GIC is registered by the kernel (arm64 INTx is not wired yet,
       * Docs/arm64/A7.md): a name nobody registers makes
       * IOPlatformExpert::lookUpInterruptController sleep forever and
       * wedges every driver that asks for an interrupt. Drivers poll. */
    }
    }
    return (UINT64)(gDtP - gDtBuf);
}

/* ---- EdenBoot A/B slot persistence, NVRAM mirror, and zero-delay picker ---- */
static void ascii_to_char16(const char *src, CHAR16 *dst, UINTN cap)
{
    UINTN i = 0;
    if (!dst || cap == 0) { return; }
    while (src && src[i] && i + 1 < cap) {
        dst[i] = (CHAR16)(UINT8)src[i];
        i++;
    }
    dst[i] = 0;
}

static int write_esp_plist(EFI_SIMPLE_FILE_SYSTEM *fs, const char *data, UINTN len)
{
    EFI_FILE *root = 0, *d1 = 0, *d2 = 0, *f = 0;
    UINTN wr;
    EFI_STATUS stt;
    if (!fs || !data || len == 0) { return 0; }
    if (EFI_ERROR(fs->OpenVolume(fs, &root)) || !root) { return 0; }

    /* Ensure \EFI and \EFI\EDEN exist. */
    if (!EFI_ERROR(root->Open(root, &d1, u"\\EFI",
            EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
            EFI_FILE_DIRECTORY)) && d1) {
        d1->Close(d1);
    }
    if (!EFI_ERROR(root->Open(root, &d2, u"\\EFI\\EDEN",
            EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
            EFI_FILE_DIRECTORY)) && d2) {
        d2->Close(d2);
    }

    /* Write staging copy first, flush, then replace target cleanly. */
    if (!EFI_ERROR(root->Open(root, &f, u"\\EFI\\EDEN\\EdenBoot.plist.tmp",
            EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0)) && f) {
        f->Delete(f);
        f = 0;
    }
    if (!EFI_ERROR(root->Open(root, &f, u"\\EFI\\EDEN\\EdenBoot.plist.tmp",
            EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0)) && f) {
        wr = len;
        f->Write(f, &wr, data);
        if (f->Flush) { f->Flush(f); }
        f->Close(f);
        f = 0;
    }

    /* Replace \EFI\EDEN\EdenBoot.plist (delete-then-create avoids stale tail bytes). */
    if (!EFI_ERROR(root->Open(root, &f, u"\\EFI\\EDEN\\EdenBoot.plist",
            EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0)) && f) {
        f->Delete(f);
        f = 0;
    }
    stt = root->Open(root, &f, u"\\EFI\\EDEN\\EdenBoot.plist",
                     EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (EFI_ERROR(stt) || !f) {
        root->Close(root);
        return 0;
    }
    wr = len;
    stt = f->Write(f, &wr, data);
    if (f->Flush) { f->Flush(f); }
    f->Close(f);

    /* Remove staging copy now that target is committed. */
    if (!EFI_ERROR(root->Open(root, &f, u"\\EFI\\EDEN\\EdenBoot.plist.tmp",
            EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0)) && f) {
        f->Delete(f);
    }
    root->Close(root);
    return !EFI_ERROR(stt) && wr == len;
}

static void mirror_nvram_state(EFI_SYSTEM_TABLE *st, const char *data, UINTN len)
{
    EFI_RUNTIME_SERVICES *rs;
    static EFI_GUID eden_guid = EDENBOOT_STATE_GUID_INIT;
    EFI_STATUS stt;
    if (!st || !st->RuntimeServices || !data || len == 0) { return; }
    rs = (EFI_RUNTIME_SERVICES *)st->RuntimeServices;
    if (!rs->SetVariable) { return; }
    stt = rs->SetVariable(u"EdenBootState", &eden_guid,
                          EFI_VARIABLE_NON_VOLATILE |
                          EFI_VARIABLE_BOOTSERVICE_ACCESS |
                          EFI_VARIABLE_RUNTIME_ACCESS,
                          len, data);
    if (EFI_ERROR(stt)) {
        loader_log(LOG_WARN, "EdenBoot: NVRAM mirror SetVariable failed (0x%llx)", (UINT64)stt);
    } else {
        loader_log(LOG_INFO, "EdenBoot: NVRAM EdenBootState mirrored (%llu bytes)", (UINT64)len);
    }
}

static void persist_edenboot_state(EFI_SYSTEM_TABLE *st, EFI_SIMPLE_FILE_SYSTEM *fs,
                                   const edenboot_state_t *eb_st)
{
    static char plist_out[EDENBOOT_PLIST_MAX_BYTES];
    eb_usize n = edenboot_plist_serialize(eb_st, plist_out, sizeof(plist_out));
    if (n == 0) {
        loader_log(LOG_WARN, "EdenBoot: plist serialization overflow");
        return;
    }
    if (write_esp_plist(fs, plist_out, (UINTN)n)) {
        loader_log(LOG_INFO, "EdenBoot: persisted \\EFI\\EDEN\\EdenBoot.plist (Active=%s Pending=%s Tries=%d LastFailed=%s)",
                   eb_st->active_slot,
                   eb_st->pending_slot[0] ? eb_st->pending_slot : "-",
                   eb_st->tries_remaining,
                   eb_st->last_failed_slot[0] ? eb_st->last_failed_slot : "-");
    } else {
        loader_log(LOG_WARN, "EdenBoot: failed to write \\EFI\\EDEN\\EdenBoot.plist");
    }
    mirror_nvram_state(st, plist_out, (UINTN)n);
}

static int boot_args_has_tok_arm64(const char *tok)
{
    UINTN i = 0, tlen = 0;
    if (!tok || !tok[0] || !gBootArgsFileLen) return 0;
    while (tok[tlen]) tlen++;
    while (i + tlen <= gBootArgsFileLen) {
        UINTN k = 0;
        if (i == 0 || gBootArgsFile[i - 1] == ' ') {
            while (k < tlen && gBootArgsFile[i + k] == tok[k]) k++;
            if (k == tlen &&
                (i + tlen == gBootArgsFileLen || gBootArgsFile[i + tlen] == ' ')) {
                return 1;
            }
        }
        i++;
    }
    return 0;
}

static void strip_verbose_arg_arm64(char *cmdline)
{
    UINTN r = 0, w = 0;
    if (!cmdline) return;
    while (cmdline[r]) {
        if ((r == 0 || cmdline[r - 1] == ' ') &&
            cmdline[r] == '-' && cmdline[r + 1] == 'v' &&
            (cmdline[r + 2] == ' ' || cmdline[r + 2] == 0)) {
            r += 2;
            while (cmdline[r] == ' ') r++;
            continue;
        }
        cmdline[w++] = cmdline[r++];
    }
    while (w > 0 && cmdline[w - 1] == ' ') w--;
    cmdline[w] = 0;
}

static void init_boot_splash_arm64(EFI_BOOT_SERVICES *bs, EFI_SYSTEM_TABLE *st)
{
    EFI_INPUT_KEY key;
    int is_ci = boot_args_has_tok_arm64("eden_ci_probe=1") ||
                boot_args_has_tok_arm64("eden_ebs_test=1");
    int opened = 0;
    int step;

    if (!bs || !st || is_ci) {
        gMirrorConOut = 1;
        return;
    }
    discover_gop_arm64(bs);
    if (!gDisplayInfo.valid || !gDisplayInfo.fb_base ||
        gDisplayInfo.width < 320 || gDisplayInfo.height < 240) {
        gMirrorConOut = 1;
        return;
    }

    gMirrorConOut = 0;
    gBootSplashEnabled = 1;
    gBootDebugMode = 0;
    eden_splash_set_gop(&gBootSplash, gGopProto,
                        gGopProto ? (EDEN_GOP_BLT_FN)gGopProto->Blt : 0);
    eden_splash_begin(&gBootSplash, gDisplayInfo.fb_base, gDisplayInfo.pitch,
                      gDisplayInfo.width, gDisplayInfo.height, 1);

    if (st->ConIn && st->ConIn->ReadKeyStroke) {
        while (!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            opened = 1;
        }
    }

    for (step = 0; !opened && step < 40; step++) {
        if (st->ConIn && st->ConIn->ReadKeyStroke &&
            !EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            opened = 1;
            break;
        }
        if ((step % 5) == 0) {
            eden_splash_progress(&gBootSplash, (UINT32)(4 + (step * 14) / 40));
        }
        if (bs->Stall) ((EFI_STATUS (*)(UINTN))bs->Stall)(25000);
    }

    if (!opened) {
        strip_verbose_arg_arm64(gBootArgsFile);
        gBootArgsFileLen = 0;
        while (gBootArgsFile[gBootArgsFileLen]) gBootArgsFileLen++;
        eden_splash_clear_hint(&gBootSplash);
        eden_splash_progress(&gBootSplash, 20);
        return;
    }

    {
        int selected = 0;
        eden_splash_draw_menu(&gBootSplash, selected);
        for (;;) {
            if (st->ConIn && st->ConIn->ReadKeyStroke &&
                !EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
                if (key.ScanCode == 0x01 || key.ScanCode == 0x02 ||
                    key.UnicodeChar == L'j' || key.UnicodeChar == L'k' ||
                    key.UnicodeChar == L' ' || key.UnicodeChar == L'\t') {
                    selected ^= 1;
                    eden_splash_draw_menu(&gBootSplash, selected);
                } else if (key.UnicodeChar == L'1') {
                    selected = 0;
                    break;
                } else if (key.UnicodeChar == L'2') {
                    selected = 1;
                    break;
                } else if (key.UnicodeChar == L'\r' || key.UnicodeChar == L'\n') {
                    break;
                } else if (key.ScanCode == 0x17) {
                    selected = 0;
                    break;
                }
            }
            if (bs->Stall) ((EFI_STATUS (*)(UINTN))bs->Stall)(15000);
        }
        gBootDebugMode = selected;
        if (gBootDebugMode) {
            eden_splash_fill_rect(&gBootSplash, 0, 0, gDisplayInfo.width, gDisplayInfo.height, 0x00);
            gBootSplash.active = 0;
            gMirrorConOut = 1;
            loader_log(LOG_INFO, "Boot Options: Debug Mode (Verbose) selected");
        } else {
            strip_verbose_arg_arm64(gBootArgsFile);
            gBootArgsFileLen = 0;
            while (gBootArgsFile[gBootArgsFileLen]) gBootArgsFileLen++;
            eden_splash_restore_bar(&gBootSplash, 20);
            loader_log(LOG_INFO, "Boot Options: Normal Boot selected");
        }
    }
}

static void run_boot_picker_if_requested(EFI_SYSTEM_TABLE *st, edenboot_state_t *eb_st,
                                         edenboot_decision_t *dec)
{
    EFI_INPUT_KEY key;
    int open_menu = 0;

    if (eb_st->boot_menu_once) {
        open_menu = 1;
        eb_st->boot_menu_once = 0;
        dec->dirty = 1;
    }

    /* Zero-delay non-blocking key poll: 0 ms normal boot overhead. */
    if (!open_menu && st && st->ConIn && st->ConIn->ReadKeyStroke) {
        if (!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            if (key.ScanCode == 0x17 /* ESC */ || key.UnicodeChar == (CHAR16)' ') {
                open_menu = 1;
            }
        }
    }
    if (!open_menu) {
        return;
    }

    loader_log(LOG_INFO, "EdenBoot: interactive Boot Picker opened");
    if (st && st->ConOut) {
        st->ConOut->OutputString(st->ConOut,
            u"\r\n=== EdenBoot Picker ===\r\n"
            u"  [1] Boot Slot A\r\n"
            u"  [2] Boot Slot B\r\n"
            u"  [3] Recovery / Single-User (-s)\r\n"
            u"  [4] UEFI Firmware Settings\r\n"
            u"  [Enter/Esc] Continue default boot\r\n"
            u"Select: ");
    }
    if (!st || !st->ConIn || !st->ConIn->ReadKeyStroke) {
        return;
    }
    for (;;) {
        if (!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            if (key.UnicodeChar == (CHAR16)'1') {
                edenboot_apply_picker_choice(eb_st, 'A', 0, dec);
                break;
            } else if (key.UnicodeChar == (CHAR16)'2') {
                edenboot_apply_picker_choice(eb_st, 'B', 0, dec);
                break;
            } else if (key.UnicodeChar == (CHAR16)'3') {
                char cur = eb_st->active_slot[0] ? eb_st->active_slot[0] : 'A';
                edenboot_apply_picker_choice(eb_st, cur, 1, dec);
                break;
            } else if (key.UnicodeChar == (CHAR16)'4') {
                EFI_RUNTIME_SERVICES *rs = (EFI_RUNTIME_SERVICES *)st->RuntimeServices;
                static EFI_GUID gv = EDENBOOT_GLOBAL_VAR_GUID_INIT;
                UINT64 ind = 1ULL; /* EFI_OS_INDICATIONS_BOOT_TO_FW_UI */
                if (rs && rs->SetVariable && rs->ResetSystem) {
                    rs->SetVariable(u"OsIndications", &gv,
                                    EFI_VARIABLE_NON_VOLATILE |
                                    EFI_VARIABLE_BOOTSERVICE_ACCESS |
                                    EFI_VARIABLE_RUNTIME_ACCESS,
                                    sizeof(ind), &ind);
                    rs->ResetSystem(EFI_RESET_COLD, EFI_SUCCESS, 0, 0);
                }
                break;
            } else if (key.ScanCode == 0x17 || key.UnicodeChar == (CHAR16)'\r' ||
                       key.UnicodeChar == (CHAR16)'\n') {
                break;
            }
        }
    }
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st)
{
    EFI_BOOT_SERVICES *bs = st ? st->BootServices : 0;
    EFI_LOADED_IMAGE_PROTOCOL *loaded = 0;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    void *payload = 0;
    UINTN payload_size = 0, payload_cap = 0;
    UINT64 virt_base = 0, span = 0, entryoff = 0, cntfrq, mpidr;
    UINT64 phys_base = 0, ram_base = 0, ram_end = 0, entry = 0, dt_len = 0, mem_actual = 0;
    UINT64 boot_time = 0;
    UINT8 *window = 0;
    EFI_PHYSICAL_ADDRESS window_phys = 0;
    boot_args_arm64_t *ba;
    char cmdline[ARM64_BOOT_LINE_LENGTH];
    UINTN cmd_i = 0;
    EFI_STATUS stt;
    edenboot_state_t eb_state;
    edenboot_decision_t eb_dec;
    static EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    static const CHAR16 *const kernel_paths[] = {
        u"\\EFI\\KERNEL", u"\\BOOT\\KERNEL", u"\\EFI\\KERNEL.ELF"
    };
    UINTN ki;

    platform_discover(st, image_handle); /* before the first line: console address is firmware-described (lane X3) */
    pl011_init();
    if (st && st->ConOut) { gConsole = st->ConOut; }
    gMirrorConOut = 0;
    loader_log(LOG_INFO, "BOOTAA64 entry; console at 0x%016llx (%s)",
               (UINT64)gFacts.uart_base, gFacts.uart_src);
    platform_log();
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

    /* Show minimal Apple-style EdenOS boot splash & optional boot menu. */
    init_boot_splash_arm64(bs, st);

    /* A/B slot state machine (\EFI\EDEN\EdenBoot.plist) + zero-delay picker. */
    edenboot_state_init(&eb_state);
    {
        void *pbuf = 0;
        UINTN psz = 0, pcap = 0;
        if (!EFI_ERROR(read_file(bs, fs, u"\\EFI\\EDEN\\EdenBoot.plist", &pbuf, &psz, &pcap))) {
            if (edenboot_plist_parse((const char *)pbuf, (eb_usize)psz, &eb_state)) {
                loader_log(LOG_INFO, "EdenBoot: loaded plist Active=%s Pending=%s Tries=%d",
                           eb_state.active_slot,
                           eb_state.pending_slot[0] ? eb_state.pending_slot : "-",
                           eb_state.tries_remaining);
            } else {
                loader_log(LOG_WARN, "EdenBoot: malformed \\EFI\\EDEN\\EdenBoot.plist; using legacy boot");
            }
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)pbuf, pcap >> EFI_PAGE_SHIFT);
        }
    }
    edenboot_resolve_boot(&eb_state, &eb_dec);
    run_boot_picker_if_requested(st, &eb_state, &eb_dec);
    if (eb_state.loaded_from_plist && eb_dec.dirty) {
        persist_edenboot_state(st, fs, &eb_state);
        eb_dec.dirty = 0;
    }

    cntfrq = rd_cntfrq();
    mpidr = rd_mpidr();
    loader_log(LOG_INFO, "cntfrq_el0=%llu mpidr=0x%016llx", cntfrq, mpidr);
    loader_log(LOG_INFO, "EDENOS-LOADER-OK64");

    /* Kernel payload: A/B slot path first when EdenBoot.plist is present,
     * with panic-safe rollback if a pending slot's kernelcache is missing or
     * corrupt; otherwise legacy \EFI\KERNEL / \BOOT\KERNEL / \EFI\KERNEL.ELF. */
    if (eb_dec.use_slot_path) {
        CHAR16 kpath16[EDENBOOT_PATH_MAX];
        int ok = 0;
        ascii_to_char16(eb_dec.kernel_path_ascii, kpath16, EDENBOOT_PATH_MAX);
        loader_log(LOG_INFO, "EdenBoot: loading slot %c kernel %s",
                   eb_dec.selected_slot, eb_dec.kernel_path_ascii);
        if (!EFI_ERROR(read_file(bs, fs, kpath16, &payload, &payload_size, &payload_cap)) &&
            macho_layout((const UINT8 *)payload, payload_size, &virt_base, &span, &entryoff)) {
            ok = 1;
        } else {
            if (payload) {
                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)payload, payload_cap >> EFI_PAGE_SHIFT);
                payload = 0; payload_size = 0; payload_cap = 0;
            }
            if (eb_dec.is_pending && edenboot_rollback_on_load_failure(&eb_state, &eb_dec)) {
                loader_log(LOG_WARN, "EdenBoot: pending slot %c kernel invalid/missing; rolling back to slot %c",
                           eb_dec.rollback_from, eb_dec.selected_slot);
                persist_edenboot_state(st, fs, &eb_state);
                ascii_to_char16(eb_dec.kernel_path_ascii, kpath16, EDENBOOT_PATH_MAX);
                if (!EFI_ERROR(read_file(bs, fs, kpath16, &payload, &payload_size, &payload_cap)) &&
                    macho_layout((const UINT8 *)payload, payload_size, &virt_base, &span, &entryoff)) {
                    ok = 1;
                }
            }
        }
        if (!ok) {
            if (payload) {
                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)payload, payload_cap >> EFI_PAGE_SHIFT);
                payload = 0; payload_size = 0; payload_cap = 0;
            }
            loader_log(LOG_ERROR, "EdenBoot: failed to load slot kernel %s", eb_dec.kernel_path_ascii);
            blackbox_flush_to_esp();
            return EFI_UNSUPPORTED;
        }
    } else {
        for (ki = 0; ki < sizeof(kernel_paths) / sizeof(kernel_paths[0]); ki++) {
            if (!EFI_ERROR(read_file(bs, fs, kernel_paths[ki], &payload, &payload_size, &payload_cap))) {
                loader_log(LOG_INFO, "kernel payload %llu bytes from ESP path %u", (UINT64)payload_size, (unsigned)ki);
                break;
            }
            payload = 0; payload_size = 0; payload_cap = 0;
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
    }
    loader_log(LOG_INFO, "kernel virtBase=0x%016llx span=%llu bytes entryoff=0x%llx",
               virt_base, span, entryoff);

    {
        UINT64 min_need = round_up(span, EFI_PAGE_SIZE) + BD_WINDOW_SIZE + BOOTKSTACK_SIZE + 0x100000ULL;
        UINT64 pref_need = round_up(span, EFI_PAGE_SIZE) + (64ULL << 20);
        if (pref_need < min_need) { pref_need = min_need; }
        phys_base = find_load_base(bs, pref_need, &ram_end, &mem_actual, &ram_base);
        if (!phys_base) {
            phys_base = find_load_base(bs, min_need, &ram_end, &mem_actual, &ram_base);
        }
    }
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
    if (!entry) {
        loader_log(LOG_ERROR, "Mach-O entry could not be resolved (refusing jump to 0)");
        blackbox_flush_to_esp();
        return EFI_UNSUPPORTED;
    }
    window_phys = phys_base + round_up(span, EFI_PAGE_SIZE);
    window = (UINT8 *)(UINTN)window_phys;
    bs->SetMem(window, (UINTN)BD_WINDOW_SIZE, 0);

    {
        /* serial=3 mirrors the x86_64 loader default (uefi_stub.c,
         * UART-gated there): OUTPUT|INPUT so plain boots accept typed
         * input via the serial keyboard poll thread. */
        cmdline[0] = 0;
        edenboot_append_args(cmdline, sizeof(cmdline), "-v debug=0x8 serial=3");
        if (gBootArgsFileLen) {
            edenboot_append_args(cmdline, sizeof(cmdline), gBootArgsFile);
        }
        if (eb_dec.extra_boot_args[0]) {
            edenboot_append_args(cmdline, sizeof(cmdline), eb_dec.extra_boot_args);
        }
        if (gBootSplashEnabled) {
            if (gBootDebugMode) {
                edenboot_append_args(cmdline, sizeof(cmdline), "-v");
            } else {
                strip_verbose_arg_arm64(cmdline);
            }
        }
        cmd_i = 0;
        while (cmdline[cmd_i]) { cmd_i++; }
    }

    eden_splash_progress(&gBootSplash, 65);
    if (!gDisplayInfo.valid) {
        discover_gop_arm64(bs);
    }
    boot_time = rtc_utc_seconds(st);
    { UINT64 redist_sz; UINT32 ncpu_found;
      scan_gicr_frames(gFacts.gicr_base, gFacts.gicr_size, &redist_sz, &ncpu_found);
      firmware_root_model(st);
      platform_identity();
      loader_log(LOG_INFO, "DT identity model=%s product=%s (source %s)",
                 gIdentityModel, gProductName, gIdentitySource);
      dt_len = build_device_tree(bs, window, cntfrq, mpidr, cmdline, cmd_i,
                                 ncpu_found, redist_sz, gIdentityModel, boot_time,
                                 ram_base, ram_end > ram_base ? ram_end - ram_base : 0);
    }
    loader_log(LOG_INFO, "DT built %llu bytes at 0x%016llx", dt_len, window_phys);
    loader_log(LOG_INFO, "handoff: dram-base 0x%016llx dram-size 0x%016llx",
               ram_base, ram_end > ram_base ? ram_end - ram_base : 0);
    loader_log(LOG_NOTE, "DT bytes %llu (detail in contract §6)", dt_len);
    eden_splash_progress(&gBootSplash, 90);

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
    fill_video_from_gop_arm64(ba);   /* D14: zeroed Video if no GOP */
    /* EdenOS handoff extension (lane X3): early UART for start.s before it can
     * read the DT, plus the firmware source bits for diagnostics. */
    {
        eden_handoff_arm64_t *ho = (eden_handoff_arm64_t *)(void *)
            (window + BD_BA_OFF + sizeof(boot_args_arm64_t));
        ho->magic = EDEN_HANDOFF_MAGIC;
        ho->version = EDEN_HANDOFF_VERSION;
        /* start.s drives this as a PL011 (DR+0, FR+0x18): publish the
         * address only when the firmware console really is one, else 0
         * (early trace disabled) rather than poking a foreign UART. */
        ho->early_uart_pa = gPl011Usable ? gFacts.uart_base : 0;
        ho->fw_source = gFacts.fw_source;
        loader_log(LOG_INFO, "handoff ext: early_uart_pa=0x%016llx fw_source=0x%x",
                   ho->early_uart_pa, (unsigned)ho->fw_source);
    }
    { UINTN i; for (i = 0; i <= cmd_i; i++) { ba->CommandLine[i] = cmdline[i]; } }
    loader_log(LOG_INFO, "handoff: kernel phys 0x%016llx entry 0x%016llx boot_args 0x%016llx cmdline=%s",
               phys_base, entry, (UINT64)(UINTN)ba, ba->CommandLine);
    loader_log(LOG_INFO, "EDENOS-KERNEL-LOAD64 phys=0x%llx entry=0x%llx", phys_base, entry);

    /* Pre-allocate the ExitBootServices memory-map buffer ONCE with generous
     * slack (+64 descriptors) BEFORE flushing the blackbox and entering the
     * retry loop. Inside the loop, zero UEFI allocations or ConOut calls
     * occur (UEFI 2.10 §7.4.6). */
    {
        UINTN probe_sz = 0, descsize = 0, key = 0, map_cap = 0;
        UINT32 descver = 0;
        EFI_MEMORY_DESCRIPTOR *map = 0;
        int ebs_test = edenboot_args_has_token(cmdline, "eden_ebs_test=1") ||
                       edenboot_args_has_token(cmdline, "eden_ebs_test=1");
        UINT64 boot_stack_top = ba->topOfKernelData + BOOTKSTACK_SIZE;
        int attempt;

        bs->GetMemoryMap(&probe_sz, 0, &key, &descsize, &descver);
        if (descsize < sizeof(EFI_MEMORY_DESCRIPTOR)) {
            descsize = sizeof(EFI_MEMORY_DESCRIPTOR);
        }
        map_cap = probe_sz + 64u * descsize;
        if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, map_cap, (void **)&map)) || !map) {
            loader_log(LOG_FATAL, "handoff: failed to pre-allocate ExitBootServices map (%llu bytes)",
                       (UINT64)map_cap);
            blackbox_flush_to_esp();
            return EFI_UNSUPPORTED;
        }

        blackbox_flush_to_esp();
        /* No ConOut output from here on: a GOP-backed ConOut write between
         * GetMemoryMap and ExitBootServices can mutate the memory map. */
        gMirrorConOut = 0;

        /* Strictly zero-allocation retry loop: only GetMemoryMap + ExitBootServices. */
        for (attempt = 0; attempt < 8; attempt++) {
            UINTN cur_sz = map_cap;
            UINTN call_key;
            stt = bs->GetMemoryMap(&cur_sz, map, &key, &descsize, &descver);
            if (EFI_ERROR(stt)) {
                loader_log(LOG_ERROR, "handoff: GetMemoryMap failed (attempt %d, st=0x%llx)",
                           attempt + 1, (UINT64)stt);
                continue;
            }
            call_key = (ebs_test && attempt == 0) ? (key ^ 1ULL) : key;
            loader_log(LOG_INFO, "handoff: ExitBootServices (attempt %d%s)...",
                       attempt + 1, (ebs_test && attempt == 0) ? ", stale-key test" : "");
            stt = bs->ExitBootServices(image_handle, call_key);
            if (!EFI_ERROR(stt)) {
                UINT64 ba_phys = (UINT64)(UINTN)ba;
                gBootServicesGone = 1;
                gMirrorConOut = 0;
                eden_handoff_arm64(ba_phys, entry, boot_stack_top);
                for (;;) { __asm__ volatile("wfi"); }
            }
            loader_log(LOG_WARN, "handoff: ExitBootServices refused (0x%llx), retrying", (UINT64)stt);
        }
        loader_log(LOG_FATAL, "handoff: ExitBootServices failed after 8 retries");
        return EFI_UNSUPPORTED;
    }
}
