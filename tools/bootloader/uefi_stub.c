/*
 * EdenOS UEFI loader skeleton -- Step B of Docs/BootLoader.md.
 *
 * A freestanding PE32+ UEFI application with no dependencies beyond the
 * compiler: the few firmware types and tables it needs are declared here, in
 * the order the UEFI specification lays them out.  It finds a console that a
 * headless CI run can read (the EFI Serial I/O protocol, falling back to the
 * console output protocol), prints the boot milestone markers, and returns.
 *
 * Nothing here loads a kernel yet -- that is Step C/D -- so this file's job is
 * to prove the plumbing: ISO/ESP construction, the El Torito UEFI catalog
 * entry, the firmware handoff, and a serial console that bootcheck.sh can read.
 *
 * Build:  ./build.sh      (clang + lld-link, or zig as a fallback)
 * See tools/bootloader/README.md.
 *
 * The entry symbol is ``EfiMain``, not ``efi_main``: lld-link's default entry
 * for a PE image is ``EfiMain``, and zig's bundled COFF linker -- the only
 * linker on hosts without LLVM -- accepts no /entry: override at all.  Using
 * the conventional name means one source file links with both.
 *
 * Milestone contract: Docs/Pipeline.md §4.  Do not rename the markers without
 * updating tools/bootcheck.sh and Docs/BootLoader.md in the same commit.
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

typedef enum {
    EfiReservedMemoryType, EfiLoaderCode, EfiLoaderData, EfiBootServicesCode,
    EfiBootServicesData, EfiRuntimeServicesCode, EfiRuntimeServicesData,
    EfiConventionalMemory, EfiUnusableMemory, EfiACPIReclaimMemory,
    EfiACPIMemoryNVS, EfiMemoryMappedIO, EfiMemoryMappedIOPortSpace,
    EfiPalCode, EfiPersistentMemory, EfiMaxMemoryType
} EFI_MEMORY_TYPE;


#define EFIERR(a)                 (0x8000000000000000ULL | (a))
#define EFI_SUCCESS               0ULL
#define EFI_ERROR(Status)         (((Status) & 0x8000000000000000ULL) != 0)
#define EFI_INVALID_PARAMETER     0x8000000000000002ULL /* UEFI 2.x App. D */
#define EFI_BUFFER_TOO_SMALL      EFIERR(5)
#define EFI_UNSUPPORTED           EFIERR(3)
#define EFI_NOT_FOUND             EFIERR(14)
#define EFIAPI                    __attribute__((ms_abi))

#define EFI_PAGE_SHIFT            12
#define EFI_PAGE_SIZE             (1ULL << EFI_PAGE_SHIFT)

typedef struct {
    UINT64 Signature;
    UINT32 Revision;
    UINT32 HeaderSize;
    UINT32 CRC32;
    UINT32 Reserved;
} EFI_TABLE_HEADER;

typedef struct {
    UINT32 Data1;
    UINT16 Data2;
    UINT16 Data3;
    UINT8  Data4[8];
} EFI_GUID;

typedef struct {
    UINT16 ScanCode;
    CHAR16 UnicodeChar;
} EFI_INPUT_KEY;

#include "edenboot_common.h"
#include "eden_boot_splash.h"

/* ---------------------------------------------------------------------- */
/* Device paths (only what LoadImage needs)                                */
/* ---------------------------------------------------------------------- */
#define MEDIA_DEVICE_PATH 0x04
#define MEDIA_HARDDRIVE_DP 0x01
#define END_ENTIRE_DEVICE_PATH_SUBTYPE 0xFF

#pragma pack(push, 1)
typedef struct {
    UINT8 Type;
    UINT8 SubType;
    UINT16 Length;
} EFI_DEVICE_PATH_HEADER;

typedef struct {
    EFI_DEVICE_PATH_HEADER Hdr;
    UINT32 PartitionNumber;
    UINT64 StartingLBA;
    UINT64 EndingLBA;
    UINT16 PartTypeGUID[4];   /* signature only; zero = "don't care" */
    UINT16 Attributes;
} HARDDRIVE_DEVICE_PATH;

typedef struct {
    EFI_DEVICE_PATH_HEADER Hdr;
    CHAR16 FileName[1];       /* variable length, NUL-terminated */
} FILEPATH_DEVICE_PATH;
#pragma pack(pop)

/* ---------------------------------------------------------------------- */
/* Block I/O protocol (UEFI 2.x section 13.2), read-only use here           */
/* ---------------------------------------------------------------------- */
typedef struct {
    UINT32 MediaId;
    UINT8  RemovableMedia;
    UINT8  MediaPresent;
    UINT8  LogicalPartition;
    UINT8  ReadOnly;
    UINT8  WriteCaching;
    UINT8  Pad[3];
    UINT32 BlockSize;
    UINT32 IoAlign;
    UINT64 LastBlock;
    UINT64 LowestAlignedLba;
    UINT32 LogicalBlocksPerPhysicalBlock;
    UINT32 OptimalTransferLengthGranularity;
} EFI_BLOCK_IO_MEDIA;

typedef struct {
    UINT64 Revision;
    EFI_BLOCK_IO_MEDIA *Media;
    EFI_STATUS (EFIAPI *Reset)(void *This, UINT8 ExtendedVerification);
    EFI_STATUS (EFIAPI *ReadBlocks)(void *This, UINT32 MediaId, UINT64 Lba,
                                    UINTN BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *WriteBlocks)(void *This, UINT32 MediaId, UINT64 Lba,
                                     UINTN BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *FlushBlocks)(void *This);
} EFI_BLOCK_IO_PROTOCOL;

_Static_assert(sizeof(EFI_BLOCK_IO_MEDIA) == 48,
               "EFI_BLOCK_IO_MEDIA must match the UEFI 64-bit layout");
_Static_assert(__builtin_offsetof(EFI_BLOCK_IO_MEDIA, LastBlock) == 24,
               "EFI_BLOCK_IO_MEDIA.LastBlock offset");
_Static_assert(__builtin_offsetof(EFI_BLOCK_IO_MEDIA, BlockSize) == 12,
               "EFI_BLOCK_IO_MEDIA.BlockSize offset");
_Static_assert(__builtin_offsetof(EFI_BLOCK_IO_MEDIA, LogicalPartition) == 6,
               "EFI_BLOCK_IO_MEDIA.LogicalPartition offset");
_Static_assert(sizeof(EFI_BLOCK_IO_PROTOCOL) == 48,
               "EFI_BLOCK_IO_PROTOCOL must match the UEFI 64-bit layout");
_Static_assert(__builtin_offsetof(EFI_BLOCK_IO_PROTOCOL, ReadBlocks) == 24,
               "EFI_BLOCK_IO_PROTOCOL.ReadBlocks offset");

/* ---------------------------------------------------------------------- */
/* Loaded image protocol                                                   */
/* ---------------------------------------------------------------------- */
typedef struct {
    UINT32 Revision;
    EFI_HANDLE ParentHandle;
    void *SystemTable;
    EFI_HANDLE DeviceHandle;
    EFI_DEVICE_PATH_HEADER *FilePath;
    void *Reserved;
    UINT32 LoadOptionsSize;
    void *LoadOptions;
    EFI_PHYSICAL_ADDRESS ImageBase;
    UINT64 ImageSize;
    EFI_MEMORY_TYPE ImageCodeType;
    EFI_MEMORY_TYPE ImageDataType;
    void *Unload;
} EFI_LOADED_IMAGE_PROTOCOL;

/* UEFI 2.x: 4 + 4(pad) + 5 pointers, then Reserved/LoadOptionsSize/
 * LoadOptions before ImageBase/ImageSize.  The earlier declaration omitted
 * those three fields, so the log read LoadOptions as ImageBase and
 * LoadOptionsSize as ImageSize ("image base 0x0 size 0" on every boot); every
 * field after FilePath was shifted.  DeviceHandle/FilePath came before the gap
 * and stayed correct, which is why the kernel still loaded. */
_Static_assert(sizeof(EFI_LOADED_IMAGE_PROTOCOL) == 96,
               "EFI_LOADED_IMAGE_PROTOCOL must match the UEFI layout");

#define EFI_LOADED_IMAGE_PROTOCOL_GUID \
    { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }

#define EFI_DEVICE_PATH_PROTOCOL_GUID \
    { 0x09576E91, 0x6D3F, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }
#define EFI_BLOCK_IO_PROTOCOL_GUID \
    { 0x964E5B21, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }
#define ROOT_PART_NAME "EDENROOT"
/* Disks written by older image tools use this name; still accepted. */
#define ROOT_PART_NAME_OLD "RAVYNROOT"

/* ---------------------------------------------------------------------- */
/* Console output                                                          */
/* ---------------------------------------------------------------------- */
typedef struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL EFI_SIMPLE_TEXT_INPUT;
struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_INPUT *This, UINT8 ExtendedVerification);
    EFI_STATUS (EFIAPI *ReadKeyStroke)(EFI_SIMPLE_TEXT_INPUT *This, EFI_INPUT_KEY *Key);
    EFI_EVENT WaitForKey;
};

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT;

struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_OUTPUT *This, UINT8 ExtendedVerification);
    EFI_STATUS (EFIAPI *OutputString)(EFI_SIMPLE_TEXT_OUTPUT *This, CHAR16 *String);
    EFI_STATUS (EFIAPI *TestString)(EFI_SIMPLE_TEXT_OUTPUT *This, CHAR16 *String);
    EFI_STATUS (EFIAPI *QueryMode)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN ModeNumber,
                                   UINTN *Columns, UINTN *Rows);
    EFI_STATUS (EFIAPI *SetMode)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN ModeNumber);
    EFI_STATUS (EFIAPI *SetAttribute)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN Attribute);
    EFI_STATUS (EFIAPI *ClearScreen)(EFI_SIMPLE_TEXT_OUTPUT *This);
    EFI_STATUS (EFIAPI *SetCursorPosition)(EFI_SIMPLE_TEXT_OUTPUT *This, UINTN Column, UINTN Row);
    EFI_STATUS (EFIAPI *EnableCursor)(EFI_SIMPLE_TEXT_OUTPUT *This, UINT8 Visible);
    void *Mode;
};

/* ---------------------------------------------------------------------- */
/* Serial I/O                                                              */
/* ---------------------------------------------------------------------- */
typedef struct {
    UINT32 ControlMask;
    UINT32 Timeout;
    UINT64 BaudRate;
    UINT32 ReceiveFifoDepth;
    UINT32 DataBits;
    UINT32 Parity;
    UINT32 StopBits;
} EFI_SERIAL_IO_MODE;

typedef struct EFI_SERIAL_IO_PROTOCOL EFI_SERIAL_IO;

/* The UEFI specification puts a UINT32 Revision in front of every one of
 * these members (EFI_SERIAL_IO_PROTOCOL.Revision).  Leaving it out shifted
 * every function pointer by eight bytes, so this->Reset() called the address
 * 0x00010000 -- the Revision value read as a pointer -- which is one of the
 * ways an EFI application dies on an "invalid opcode" far outside its own
 * image.  Do not "simplify" this field away. */
struct EFI_SERIAL_IO_PROTOCOL {
    UINT32 Revision;
    UINT32 Pad;
    EFI_STATUS (EFIAPI *Reset)(EFI_SERIAL_IO *This);
    EFI_STATUS (EFIAPI *SetAttributes)(EFI_SERIAL_IO *This, UINT64 BaudRate,
                                       UINT32 ReceiveFifoDepth, UINT32 Timeout,
                                       UINT32 Parity, UINT32 DataBits, UINT32 StopBits);
    EFI_STATUS (EFIAPI *SetControlBits)(EFI_SERIAL_IO *This, UINT32 Control);
    EFI_STATUS (EFIAPI *GetControlBits)(EFI_SERIAL_IO *This, UINT32 *Control);
    EFI_STATUS (EFIAPI *Write)(EFI_SERIAL_IO *This, UINTN *BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *Read)(EFI_SERIAL_IO *This, UINTN *BufferSize, void *Buffer);
    EFI_SERIAL_IO_MODE *Mode;
    const EFI_GUID *DeviceTypeGuid;   /* added in UEFI 2.8; unused, but sized */
};

/* ---------------------------------------------------------------------- */
/* Boot services                                                           */
/* ---------------------------------------------------------------------- */
typedef enum { AllocateAnyPages, AllocateMaxAddress, AllocateAddress } EFI_ALLOCATE_TYPE;

typedef struct {
    UINT32 Type;
    UINT32 Pad;
    EFI_PHYSICAL_ADDRESS PhysicalStart;
    EFI_VIRTUAL_ADDRESS VirtualStart;
    UINT64 NumberOfPages;
    UINT64 Attribute;
} EFI_MEMORY_DESCRIPTOR;

#define EFI_MEMORY_RUNTIME 0x8000000000000000ULL /* pexpert/i386/efi.h:232 */

#define EVT_TIMER 0x80000000
typedef void (*EFI_EVENT_NOTIFY)(EFI_EVENT Event, void *Context);

typedef struct EFI_BOOT_SERVICES EFI_BOOT_SERVICES;

struct EFI_BOOT_SERVICES {
    EFI_TABLE_HEADER Hdr;

    /* Task priority services */
    EFI_STATUS (EFIAPI *RaiseTPL)(UINTN NewTPL);
    void (EFIAPI *RestoreTPL)(UINTN OldTPL);

    /* Memory services */
    EFI_STATUS (EFIAPI *AllocatePages)(EFI_ALLOCATE_TYPE Type, EFI_MEMORY_TYPE MemoryType,
                                       UINTN Pages, EFI_PHYSICAL_ADDRESS *Memory);
    EFI_STATUS (EFIAPI *FreePages)(EFI_PHYSICAL_ADDRESS Memory, UINTN Pages);
    EFI_STATUS (EFIAPI *GetMemoryMap)(UINTN *MemoryMapSize,
                                      EFI_MEMORY_DESCRIPTOR *MemoryMap,
                                      UINTN *MapKey, UINTN *DescriptorSize,
                                      UINT32 *DescriptorVersion);
    EFI_STATUS (EFIAPI *AllocatePool)(EFI_MEMORY_TYPE PoolType, UINTN Size, void **Buffer);
    EFI_STATUS (EFIAPI *FreePool)(void *Buffer);

    /* Event, timer and task priority services */
    EFI_STATUS (EFIAPI *CreateEvent)(UINT32 Type, UINTN NotifyTpl,
                                     EFI_EVENT_NOTIFY NotifyFunction,
                                     void *NotifyContext, EFI_EVENT *Event);
    EFI_STATUS (EFIAPI *SetTimer)(EFI_EVENT Event, UINT64 Type, UINT64 TriggerTime);
    EFI_STATUS (EFIAPI *WaitForEvent)(UINTN NumberOfEvents, EFI_EVENT *Event, UINTN *Index);
    EFI_STATUS (EFIAPI *SignalEvent)(EFI_EVENT Event);
    EFI_STATUS (EFIAPI *CloseEvent)(EFI_EVENT Event);
    EFI_STATUS (EFIAPI *CheckEvent)(EFI_EVENT Event);

    /* Protocol handler services */
    EFI_STATUS (EFIAPI *InstallProtocolInterface)(EFI_HANDLE *Handle, EFI_GUID *Protocol,
                                                  UINTN InterfaceType, void *Interface);
    EFI_STATUS (EFIAPI *ReinstallProtocolInterface)(EFI_HANDLE Handle, EFI_GUID *Protocol,
                                                    void *OldInterface, void *NewInterface);
    EFI_STATUS (EFIAPI *UninstallProtocolInterface)(EFI_HANDLE Handle, EFI_GUID *Protocol,
                                                    void *Interface);
    EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE Handle, EFI_GUID *Protocol,
                                        void **Interface);
    void *Reserved;
    EFI_STATUS (EFIAPI *RegisterProtocolNotify)(EFI_GUID *Protocol, EFI_EVENT Event,
                                                void **Registration);
    EFI_STATUS (EFIAPI *LocateHandle)(UINTN SearchType, EFI_GUID *Protocol,
                                      void *SearchKey, UINTN *BufferSize, EFI_HANDLE *Buffer);
    EFI_STATUS (EFIAPI *LocateDevicePath)(EFI_GUID *Protocol, void **DevicePath,
                                          EFI_HANDLE *Device);
    EFI_STATUS (EFIAPI *InstallConfigurationTable)(EFI_GUID *Guid, void *Table);

    /* Image services */
    EFI_STATUS (EFIAPI *LoadImage)(UINT8 BootPolicy, EFI_HANDLE ParentImageHandle,
                                   void *DevicePath, void *SourceBuffer,
                                   UINTN SourceSize, EFI_HANDLE *ImageHandle);
    EFI_STATUS (EFIAPI *StartImage)(EFI_HANDLE ImageHandle, UINTN *ExitDataSize,
                                    CHAR16 **ExitData);
    EFI_STATUS (EFIAPI *Exit)(EFI_HANDLE ImageHandle, EFI_STATUS ExitStatus,
                              UINTN ExitDataSize, CHAR16 *ExitData);
    EFI_STATUS (EFIAPI *UnloadImage)(EFI_HANDLE ImageHandle);
    EFI_STATUS (EFIAPI *ExitBootServices)(EFI_HANDLE ImageHandle, UINTN MapKey);

    /* Miscellaneous services */
    EFI_STATUS (EFIAPI *GetNextMonotonicCount)(UINT64 *Count);
    EFI_STATUS (EFIAPI *Stall)(UINTN Microseconds);
    EFI_STATUS (EFIAPI *SetWatchdogTimer)(UINTN Timeout, UINT64 WatchdogCode,
                                          UINTN DataSize, CHAR16 *WatchdogData);

    /* Driver support services */
    EFI_STATUS (EFIAPI *ConnectController)(EFI_HANDLE ControllerHandle,
                                           EFI_HANDLE *DriverImageHandle,
                                           void *RemainingDevicePath, UINT8 Recursive);
    EFI_STATUS (EFIAPI *DisconnectController)(EFI_HANDLE ControllerHandle,
                                              EFI_HANDLE DriverImageHandle,
                                              EFI_HANDLE ChildHandle);

    /* Open and close protocol services */
    EFI_STATUS (EFIAPI *OpenProtocol)(EFI_HANDLE Handle, EFI_GUID *Protocol,
                                      void **Interface, EFI_HANDLE AgentHandle,
                                      EFI_HANDLE ControllerHandle, UINT32 Attributes);
    EFI_STATUS (EFIAPI *CloseProtocol)(EFI_HANDLE Handle, EFI_GUID *Protocol,
                                       EFI_HANDLE AgentHandle, EFI_HANDLE ControllerHandle);
    EFI_STATUS (EFIAPI *OpenProtocolInformation)(EFI_HANDLE Handle, EFI_GUID *Protocol,
                                                 void **EntryBuffer, UINTN *EntryCount);

    /* Library services */
    EFI_STATUS (EFIAPI *ProtocolsPerHandle)(EFI_HANDLE Handle, EFI_GUID ***ProtocolBuffer,
                                            UINTN *ProtocolBufferCount);
    EFI_STATUS (EFIAPI *LocateHandleBuffer)(UINTN SearchType, EFI_GUID *Protocol,
                                            void *SearchKey, UINTN *NoHandles,
                                            EFI_HANDLE **Buffer);
    EFI_STATUS (EFIAPI *LocateProtocol)(EFI_GUID *Protocol, void *Registration,
                                        void **Interface);
    EFI_STATUS (EFIAPI *InstallMultipleProtocolInterfaces)(EFI_HANDLE *Handle, ...);
    EFI_STATUS (EFIAPI *UninstallMultipleProtocolInterfaces)(EFI_HANDLE Handle, ...);
    EFI_STATUS (EFIAPI *CalculateCrc32)(void *Data, UINTN DataSize, UINT32 *Crc32);
    void (EFIAPI *CopyMem)(void *Destination, void *Source, UINTN Length);
    void (EFIAPI *SetMem)(void *Buffer, UINTN Size, UINT8 Value);
    EFI_STATUS (EFIAPI *CreateEventEx)(UINT32 Type, UINTN NotifyTpl,
                                       EFI_EVENT_NOTIFY NotifyFunction,
                                       const void *NotifyContext, const EFI_GUID *EventGroup,
                                       EFI_EVENT *Event);
};

/* ---------------------------------------------------------------------- */
/* Runtime services (UEFI 2.10 §8.2/§8.5: GetVariable/SetVariable/Reset)  */
/* ---------------------------------------------------------------------- */
#define EFI_VARIABLE_NON_VOLATILE        0x00000001u
#define EFI_VARIABLE_BOOTSERVICE_ACCESS  0x00000002u
#define EFI_VARIABLE_RUNTIME_ACCESS      0x00000004u

typedef enum {
    EfiResetCold,
    EfiResetWarm,
    EfiResetShutdown,
    EfiResetPlatformSpecific
} EFI_RESET_TYPE;

typedef struct EFI_RUNTIME_SERVICES EFI_RUNTIME_SERVICES;
struct EFI_RUNTIME_SERVICES {
    EFI_TABLE_HEADER Hdr;
    void *GetTime;
    void *SetTime;
    void *GetWakeupTime;
    void *SetWakeupTime;
    void *SetVirtualAddressMap;
    void *ConvertPointer;
    EFI_STATUS (EFIAPI *GetVariable)(const CHAR16 *VariableName,
                                     const EFI_GUID *VendorGuid,
                                     UINT32 *Attributes, UINTN *DataSize,
                                     void *Data);
    void *GetNextVariableName;
    EFI_STATUS (EFIAPI *SetVariable)(const CHAR16 *VariableName,
                                     const EFI_GUID *VendorGuid,
                                     UINT32 Attributes, UINTN DataSize,
                                     const void *Data);
    void *GetNextHighMonotonicCount;
    void (EFIAPI *ResetSystem)(EFI_RESET_TYPE ResetType, EFI_STATUS ResetStatus,
                               UINTN DataSize, void *ResetData);
};

/* ---------------------------------------------------------------------- */
/* System table                                                            */
/* ---------------------------------------------------------------------- */
typedef struct {
    EFI_TABLE_HEADER Hdr;
    CHAR16 *FirmwareVendor;
    UINT32 FirmwareRevision;
    UINT32 Pad0;
    EFI_HANDLE ConsoleInHandle;
    EFI_SIMPLE_TEXT_INPUT *ConIn;
    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT *ConOut;
    EFI_HANDLE StandardErrorHandle;
    EFI_SIMPLE_TEXT_OUTPUT *StdErr;
    EFI_RUNTIME_SERVICES *RuntimeServices;
    EFI_BOOT_SERVICES *BootServices;
    UINTN NumberOfTableEntries;
    void *ConfigurationTable;
} EFI_SYSTEM_TABLE;

typedef struct {
    EFI_GUID VendorGuid;
    void *VendorTable;
} EFI_CONFIGURATION_TABLE;

_Static_assert(sizeof(EFI_CONFIGURATION_TABLE) == 24,
               "EFI_CONFIGURATION_TABLE must match the UEFI 64-bit layout");

/* UEFI 2.x §4.6: ACPI 2.0+ RSDP (XSDT) first, ACPI 1.0 fallback. */
#define EFI_ACPI_20_TABLE_GUID \
    { 0x8868e871, 0xe4f1, 0x11d3, { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } }
#define EFI_ACPI_TABLE_GUID \
    { 0xeb9d2d30, 0x2d88, 0x11d3, { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } }

/* BB25CF6F-F1D4-11D2-9A0C-0090273FC1FD */
static EFI_GUID gSerialIoGuid = {
    0xBB25CF6F, 0xF1D4, 0x11D2,
    { 0x9A, 0x0C, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0xFD }
};

static EFI_SERIAL_IO *gSerial = 0;
static EFI_SIMPLE_TEXT_OUTPUT *gConsole = 0;
static int gBootServicesGone = 0; /* set after ExitBootServices: UART only */
static void fb_mark(unsigned int slot, unsigned int color);
/* Handoff progress-mark colours (see fb_mark). */
#define FB_MARK_GREEN   0x0000FF00u
#define FB_MARK_WHITE   0x00FFFFFFu
#define FB_MARK_MAGENTA 0x00FF00FFu
static int gMirrorConOut = 1;     /* cleared when ConOut *is* the serial port */

/* ---------------------------------------------------------------------- */
/* Output: the 16550 UART first, firmware protocols second                 */
/*                                                                         */
/* This is the loader's most important diagnostic property.  In the first  */
/* CI runs nothing at all appeared in serial.log before OVMF's exception   */
/* dump, and there was no way to tell "the firmware never ran us" from     */
/* "we ran and crashed before printing".  Firmware is not obliged to       */
/* install the Serial I/O protocol (OVMF's own debug output goes to the    */
/* UART through DebugLib, not through that protocol), so a loader that     */
/* prints only through SerialIo can be silent on the very host that is     */
/* testing it.  Writing COM1 directly needs no protocol at all.            */
/*                                                                         */
/* ConOut is mirrored only when the firmware has *no* Serial I/O protocol: */
/* that is the graphical-console case, where the mirror is the only way a  */
/* user sees anything.  When SerialIo exists the firmware console is       */
/* already the serial port and mirroring would print every line twice.     */
/* ---------------------------------------------------------------------- */
#define COM1          0x3F8
#define COM1_LSR      (COM1 + 5)
#define LSR_RX_READY  0x01
#define LSR_THR_EMPTY 0x20

static void uart_outb(UINT16 port, UINT8 val)
{
    __asm__ volatile("outb %0, %1" :: "a"(val), "Nd"(port));
}

static UINT8 uart_inb(UINT16 port)
{
    UINT8 v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

/* Is there a 16550 at COM1?  Laptops have none, and an unclaimed port may
 * never report THR-empty: then every character waits out the full spin
 * below (minutes per line on the first bare-metal boot, 2026-11-27).  Same
 * scratch-register test as Apple xnu pexpert/i386/pe_serial.c
 * legacy_uart_probe(); a port that times out once is treated as absent. */
#define COM1_SCR      (COM1 + 7)
static int gUartPresent = 0;

static int uart_probe(void)
{
    uart_outb(COM1_SCR, 0x5a);
    if (uart_inb(COM1_SCR) != 0x5a) {
        return 0;
    }
    uart_outb(COM1_SCR, 0xa5);
    if (uart_inb(COM1_SCR) != 0xa5) {
        return 0;
    }
    return 1;
}

static void uart_init(void)
{
    gUartPresent = uart_probe();
    if (!gUartPresent) {
        return;
    }
    uart_outb(COM1 + 1, 0x00);   /* no interrupts               */
    uart_outb(COM1 + 3, 0x80);   /* DLAB on                     */
    uart_outb(COM1 + 0, 0x01);   /* divisor 1 => 115200 baud    */
    uart_outb(COM1 + 1, 0x00);
    uart_outb(COM1 + 3, 0x03);   /* DLAB off, 8n1               */
    uart_outb(COM1 + 2, 0xC7);   /* FIFO enable + clear         */
    uart_outb(COM1 + 4, 0x0B);   /* DTR/RTS/OUT2                */
}

static void uart_putc(char c)
{
    int spin = 200000;
    if (!gUartPresent) {
        return;
    }
    while ((uart_inb(COM1_LSR) & LSR_THR_EMPTY) == 0 && --spin)
        ;
    if (spin == 0) {
        gUartPresent = 0;        /* never drains: stop paying the timeout */
        return;
    }
    uart_outb(COM1, (UINT8)c);
}

static void serial_putc(char c)
{
    UINTN size = 1;
    uart_putc(c);
    /* The protocol write is a no-op duplicate of the UART write above when
     * the protocol drives the same port, so it is not used at all: the UART
     * is the channel, the protocol only tells us whether ConOut is serial. */
    (void)size;
}

static void serial_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            serial_putc('\r');
        }
        serial_putc(*s++);
    }
}

/* Mirror to ConOut so a graphical console shows the same text. */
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

static void say(const char *s)
{
    serial_puts(s);
    console_puts(s);
}

/* Unsigned decimal, for sizes and counts (no libc). */
static void say_dec(UINT64 v)
{
    char buf[21];
    int i = 20;

    buf[i] = 0;
    if (v == 0) {
        buf[--i] = '0';
    }
    while (v) {
        buf[--i] = (char)('0' + (v % 10));
        v /= 10;
    }
    say(&buf[i]);
}

static void say_hex(UINT64 v, int width)
{
    static const char digits[] = "0123456789abcdef";
    char buf[17];
    int i;

    if (width > 16) {
        width = 16;
    }
    for (i = width - 1; i >= 0; i--) {
        buf[i] = digits[v & 0xF];
        v >>= 4;
    }
    buf[width] = 0;
    say(buf);
}

/* ---------------------------------------------------------------------- */
/* loader_log: the tagged log channel (Docs/Logging.md)                    */
/*                                                                         */
/* Emits exactly one line `[loader] LEVEL: message` to the UART (and to    */
/* the ConOut mirror when there is one).  Format directives: %s %c %% and  */
/* %d %u %x %p, each with an optional `0` flag, a decimal width and an     */
/* optional `l`/`ll` length.  `l`/`ll` both read a 64-bit value (UINT64 or */
/* UINTN); without one the argument is read as a 32-bit int.  Output is    */
/* clipped to LOADER_LOG_MAX-1 bytes.  Usable after ExitBootServices too.  */
/* ---------------------------------------------------------------------- */
typedef enum {
    LOG_DEBUG = 0, LOG_INFO, LOG_NOTE, LOG_WARN, LOG_ERROR, LOG_FATAL
} loader_log_level;

typedef struct { char *p; char *end; } lbuf;

static void lbuf_putc(lbuf *b, char c)
{
    if (b->p < b->end) {
        *b->p++ = c;
    }
}

static void lbuf_puts(lbuf *b, const char *s)
{
    while (*s) {
        lbuf_putc(b, *s++);
    }
}

static void lbuf_num(lbuf *b, UINT64 v, unsigned base, int neg,
                     int width, int zero)
{
    static const char digits[] = "0123456789abcdef";
    char tmp[24];
    int n = 0, pad;

    do {
        tmp[n++] = digits[v % base];
        v /= base;
    } while (v);
    pad = width - n - (neg ? 1 : 0);
    if (neg && zero) {
        lbuf_putc(b, '-');
    }
    while (pad-- > 0) {
        lbuf_putc(b, zero ? '0' : ' ');
    }
    if (neg && !zero) {
        lbuf_putc(b, '-');
    }
    while (n) {
        lbuf_putc(b, tmp[--n]);
    }
}

static void loader_vformat(lbuf *b, const char *fmt, __builtin_va_list ap)
{
    for (; *fmt; fmt++) {
        int zero = 0, width = 0, lng = 0;
        char c;

        if (*fmt != '%') {
            lbuf_putc(b, *fmt);
            continue;
        }
        fmt++;
        if (*fmt == '0') {
            zero = 1;
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt++ - '0');
        }
        while (*fmt == 'l' || *fmt == 'z') {
            lng = 1;
            fmt++;
        }
        c = *fmt;
        if (!c) {
            break;
        }
        switch (c) {
        case 's': {
            const char *a = __builtin_va_arg(ap, const char *);
            lbuf_puts(b, a ? a : "(null)");
            break;
        }
        case 'c':
            lbuf_putc(b, (char)__builtin_va_arg(ap, int));
            break;
        case 'd': {
            long long v = lng ? __builtin_va_arg(ap, long long)
                              : (long long)__builtin_va_arg(ap, int);
            int neg = v < 0;
            lbuf_num(b, neg ? (UINT64)0 - (UINT64)v : (UINT64)v, 10, neg,
                     width, zero);
            break;
        }
        case 'u':
        case 'x': {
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
        case '%':
            lbuf_putc(b, '%');
            break;
        default:
            lbuf_putc(b, '%');
            lbuf_putc(b, c);
            break;
        }
    }
}

/* D3 black box: keep the exact lines we print on the UART in a bounded
 * buffer, so a boot with no serial port still leaves a readable trace on the
 * stick.  The buffer lives in the loader's .bss; it is flushed to the ESP
 * through SimpleFileSystem before ExitBootServices (UEFI spec 13.5). */
#define BLACKBOX_LOG_CAP (64 * 1024)
static char gBlackboxLog[BLACKBOX_LOG_CAP];
static UINTN gBlackboxLen;
static int gBlackboxFull;
static int gBlackboxFlushed;

static void blackbox_append(const char *s, UINTN n)
{
    UINTN i;

    if (gBlackboxLen + n + 1 >= sizeof(gBlackboxLog)) {
        if (!gBlackboxFull) {
            static const char warn[] =
                "[loader] WARN: blackbox buffer full, log truncated\n";
            UINTN w = sizeof(warn) - 1;
            if (gBlackboxLen + w + 1 < sizeof(gBlackboxLog)) {
                for (i = 0; i < w; i++) {
                    gBlackboxLog[gBlackboxLen + i] = warn[i];
                }
                gBlackboxLen += w;
                gBlackboxLog[gBlackboxLen] = 0;
            }
            gBlackboxFull = 1;
        }
        return;
    }
    for (i = 0; i < n; i++) {
        gBlackboxLog[gBlackboxLen + i] = s[i];
    }
    gBlackboxLen += n;
    gBlackboxLog[gBlackboxLen++] = '\n';
    gBlackboxLog[gBlackboxLen] = 0;
}

static void loader_log(loader_log_level level, const char *fmt, ...)
{
    static const char *const names[] = {
        "DEBUG", "INFO", "NOTE", "WARN", "ERROR", "FATAL"
    };
    char line[LOADER_LOG_MAX + 1];
    lbuf b;
    __builtin_va_list ap;

    b.p = line;
    b.end = line + LOADER_LOG_MAX;
    lbuf_puts(&b, "[loader] ");
    lbuf_puts(&b, names[(unsigned)level <= LOG_FATAL ? level : LOG_ERROR]);
    lbuf_puts(&b, ": ");
    __builtin_va_start(ap, fmt);
    loader_vformat(&b, fmt, ap);
    __builtin_va_end(ap);
    *b.p = 0;
    blackbox_append(line, (UINTN)(b.p - line));
    serial_puts(line);
    serial_puts("\n");
    console_puts(line);      /* ConOut mirror adds its own CRLF */
}

/* Like loader_log(LOG_INFO, ...) but to the on-stick black box only: bulk
 * facts (the full memory map) that would scroll the screen away. */
static void loader_note(const char *fmt, ...)
{
    char line[LOADER_LOG_MAX + 1];
    lbuf b;
    __builtin_va_list ap;

    b.p = line;
    b.end = line + LOADER_LOG_MAX;
    lbuf_puts(&b, "[loader] NOTE: ");
    __builtin_va_start(ap, fmt);
    loader_vformat(&b, fmt, ap);
    __builtin_va_end(ap);
    *b.p = 0;
    blackbox_append(line, (UINTN)(b.p - line));
}

/* ---------------------------------------------------------------------- */
/* Console discovery                                                       */
/* ---------------------------------------------------------------------- */
static void find_console(EFI_SYSTEM_TABLE *st)
{
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_SERIAL_IO *serial = 0;

    uart_init();                 /* always: this is the primary channel */

    if (bs && !EFI_ERROR(bs->LocateProtocol(&gSerialIoGuid, 0,
                                            (void **)&serial)) && serial) {
        serial->Reset(serial);
        /* 115200 8N1: the rate tools/bootcheck.sh reads at. */
        serial->SetAttributes(serial, 115200, 0, 0, 0 /* no parity */,
                              8 /* data bits */, 1 /* stop bits */);
        gSerial = serial;
        gMirrorConOut = 0;       /* ConOut is this same serial terminal */
    }
    if (st->ConOut) {
        gConsole = st->ConOut;
    }
}

/* ---------------------------------------------------------------------- */
/* ELF64 payload support (K2/K3 of Docs/KernelHandoff.md)                  */
/*                                                                         */
/* The stub kernel is a raw ELF64 linked at 0x100000.  We read it off the  */
/* ESP through the firmware's SimpleFileSystem protocol (no FAT parsing    */
/* here -- same principle as the shell chain-load), copy every PT_LOAD     */
/* segment verbatim, harvest the memory map into a bootinfo block at       */
/* 0x90000, call ExitBootServices() and jump to e_entry in long mode with  */
/* paging still on (firmware page tables).  rdi = &bootinfo.               */
/* ---------------------------------------------------------------------- */

/* Where a kernel may live on the boot volume, in the order they are tried.
 * The image pipeline stages it as /EFI/KERNEL.ELF (readable by the shell's
 * `kernel` command too); /BOOT/KERNEL is what mkimage --kernel writes, and
 * the other two are the obvious hand-made variants.  Every candidate is
 * tried and the winner is reported, so "not found" is never ambiguous. */
static const CHAR16 *const gKernelPaths[] = {
    u"\\EFI\\KERNEL.ELF",
    u"\\BOOT\\KERNEL",
    u"\\EFI\\KERNEL",
    u"\\KERNEL.ELF",
    u"\\System\\Library\\Kernels\\kernel"
};
#define KERNEL_PATH_COUNT (sizeof(gKernelPaths) / sizeof(gKernelPaths[0]))

#define BOOTINFO_ADDR     0x90000ULL
#define BOOTINFO_MAGIC    0x52564E4Bu   /* 'RVNK' little-endian */
#define BOOTINFO_VERSION  1u
#define BOOTKSTACK_SIZE   0x10000ULL    /* 64 KiB */

#define SIMPLE_FILE_SYSTEM_PROTOCOL_GUID \
    { 0x964e5b22, 0x6459, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }
#define EFI_FILE_PROTOCOL_GUID \
    { 0x0964e5b2, 0x64da, 0x11d3, { 0x9a, 0x35, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } }

typedef struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM;
typedef struct EFI_FILE_PROTOCOL               EFI_FILE;

struct EFI_FILE_PROTOCOL {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *Open)(EFI_FILE *This, EFI_FILE **OutFile, void *FileName,
                              UINT64 OpenMode, UINT64 Attributes);
    EFI_STATUS (EFIAPI *Close)(EFI_FILE *This);
    EFI_STATUS (EFIAPI *Delete)(EFI_FILE *This);
    EFI_STATUS (EFIAPI *Read)(EFI_FILE *This, UINTN *BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *Write)(EFI_FILE *This, UINTN *BufferSize, const void *Buffer);
    EFI_STATUS (EFIAPI *GetPosition)(EFI_FILE *This, UINT64 *Position);
    EFI_STATUS (EFIAPI *SetPosition)(EFI_FILE *This, UINT64 Position);
    EFI_STATUS (EFIAPI *GetInfo)(EFI_FILE *This, const EFI_GUID *InformationType,
                                 UINTN *BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *SetInfo)(EFI_FILE *This, const EFI_GUID *InformationType,
                                 UINTN BufferSize, void *Buffer);
    EFI_STATUS (EFIAPI *Flush)(EFI_FILE *This);
};

struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *OpenVolume)(EFI_SIMPLE_FILE_SYSTEM *This, EFI_FILE **Root);
};

typedef struct {
    UINT16 Year; UINT8 Month; UINT8 Day; UINT8 Hour; UINT8 Minute;
    UINT8 Second; UINT8 Pad1; UINT32 Nanosecond; UINT16 TimeZone;
    UINT8 Daylight; UINT8 Pad2;
} EFI_TIME;

_Static_assert(sizeof(EFI_TIME) == 16, "EFI_TIME must be 16 bytes");

typedef struct {
    UINT64 Size;
    UINT64 FileSize;
    UINT64 PhysicalSize;
    EFI_TIME CreateTime;
    EFI_TIME LastAccessTime;
    EFI_TIME ModificationTime;
    UINT64 Attribute;
    CHAR16 FileName[1];
} EFI_FILE_INFO;

_Static_assert(__builtin_offsetof(EFI_FILE_INFO, FileName) == 80,
               "EFI_FILE_INFO.FileName offset must match UEFI spec");

#define EFI_FILE_DIRECTORY 0x0000000000000010ULL

/* UEFI spec 13.5.1 EFI_FILE_PROTOCOL.Open() modes.  Source: EDK2
 * MdePkg/Include/Protocol/SimpleFileSystem.h (UEFI 2.x). */
#define EFI_FILE_MODE_READ   0x0000000000000001ULL
#define EFI_FILE_MODE_WRITE  0x0000000000000002ULL
#define EFI_FILE_MODE_CREATE 0x8000000000000000ULL

#pragma pack(push, 1)
typedef struct { UINT8  Ident[16]; UINT16 Type, Machine; UINT32 Version;
                 UINT64 Entry; UINT64 PhOff; UINT64 ShOff; UINT64 Flags;
                 UINT16 EhSize, PhEntSize, PhNum, ShEntSize, ShNum, ShStrIdx;
               } Elf64_Ehdr;
typedef struct { UINT32 Type; UINT32 Pad; UINT64 Offset; UINT64 Vaddr;
                 UINT64 Paddr; UINT64 FileSiz; UINT64 MemSiz; UINT64 Flags;
                 UINT64 Align; } Elf64_Phdr;
#pragma pack(pop)

#define ET_EXEC      2
#define EM_X86_64    62
#define PT_LOAD      1

/* ---------------------------------------------------------------------- */
/* Mach-O 64 payload support (D4)                                          */
/* ---------------------------------------------------------------------- */
#define MH_MAGIC_64       0xFEEDFACFu
#define MH_EXECUTE        2
#define MH_FILESET        12
#define LC_SEGMENT_64     0x19u
#define LC_UNIXTHREAD     0x05u
#define LC_MAIN           0x80000028u
#define CPU_TYPE_X86_64   0x01000007u

#pragma pack(push, 1)
typedef struct {
    UINT32 magic;
    UINT32 cputype;
    UINT32 cpusubtype;
    UINT32 filetype;
    UINT32 ncmds;
    UINT32 sizeofcmds;
    UINT32 flags;
    UINT32 reserved;
} mach_header_64_t;

typedef struct {
    UINT32 cmd;
    UINT32 cmdsize;
} load_command_t;

typedef struct {
    UINT32 cmd;
    UINT32 cmdsize;
    char   segname[16];
    UINT64 vmaddr;
    UINT64 vmsize;
    UINT64 fileoff;
    UINT64 filesize;
    UINT32 maxprot;
    UINT32 initprot;
    UINT32 nsects;
    UINT32 flags;
} segment_command_64_t;
#pragma pack(pop)

#define VM_MIN_KERNEL_ADDRESS 0xFFFFFF8000000000ULL

/* Where a kernel payload may be linked: above the firmware's low memory and
 * inside the identity-mapped first 4 GiB (Docs/KernelHandoff.md risk notes). */
#define KERNEL_MIN_ADDR 0x100000ULL
#define KERNEL_MAX_END  0x100000000ULL

/* XNU's pmap_lowmem_finalize() (osfmk/x86_64/pmap.c:1143) calls
 * ml_static_mfree(eHIB, stext - eHIB) on [0x19e000, 0x200000), so boot data
 * cannot live in that 2M-alignment gap.  Place a 256 KiB boot-data window
 * immediately above the highest Mach-O segment (round_page(kphys_base +
 * kphys_size)), stage it in high EfiLoaderData while boot services are alive,
 * copy it into place after ExitBootServices() alongside the kernel segments,
 * and include it in boot_args->ksize so Idle_PTs_init() / i386_vm_init()
 * (osfmk/i386/i386_init.c:369,603; i386_vm_init.c:588-605) keep it mapped and
 * reserved below first_avail. */
#define XNU_BOOT_DATA_SIZE     0x40000ULL /* 256 KiB total */
#define XNU_BD_DT_OFF          0x00000ULL /* 64 KiB device tree */
#define XNU_BD_DT_CAP          0x10000ULL
#define XNU_BD_BA_OFF          0x10000ULL /* 4 KiB boot_args_t */
#define XNU_BD_EFISTUB_OFF     0x11000ULL /* 4 KiB zeroed EFI_SYSTEM_TABLE_64 */
#define XNU_BD_MEMMAP_OFF      0x12000ULL /* 184 KiB EFI memory map */
#define XNU_BD_MEMMAP_CAP      (XNU_BOOT_DATA_SIZE - XNU_BD_MEMMAP_OFF)
#define XNU_EARLY_ALLOC_SIZE   0x01000000ULL
#define XNU_BOOT_DATA_MAX_END  0x3C000000ULL /* < NKPT*2M (1000M, i386_init.c:369) */

typedef struct { UINT64 base; UINT64 pages; } kern_memdesc_t;
typedef struct {
    UINT32 magic;
    UINT32 version;
    UINT64 memmap_size;
    UINT32 entry_count;
    UINT32 reserved;
    kern_memdesc_t entries[64];
} bootinfo_t;

static EFI_SIMPLE_FILE_SYSTEM *gFs = 0;
UINT32 gDTPhys = 0;
UINT32 gDTSize = 0;
UINT64 gHandoffEntry = 0;
UINT64 gHandoffBootArgs = 0;
UINT64 gHandoffRsp = 0;
static UINT8 *gBootDataStage = 0;
static UINT64 gBootDataPhys = 0;
static UINT64 gPostKernelEnd = 0;
static UINT64 gLoaderImageBase = 0;
static UINT64 gLoaderImageSize = 0;
static edenboot_display_info_t gDisplayInfo;
static edenboot_state_t gEdenState;
static edenboot_decision_t gEdenDecision;
static int gEdenHasPlist = 0;

/* /chosen/memory-map "Driver-<hex>" value layout
 * (Kernel/xnu/libsa/bootstrap.cpp:582-589, 663-695). */
typedef struct {
    UINT32 paddr;
    UINT32 length;
} dt_memmap_entry_t;

/* Size/offset checks for this struct now come from the Apple-header probe
 * (tools/bootloader/handoff_layout.h, generated by tools/tests/E6-layout.sh). */

/* Header at the start of each booter-staged kext buffer
 * (Kernel/xnu/libkern/c++/OSKext.cpp:1759-1766). */
typedef struct {
    UINT32 infoDictPhysAddr;
    UINT32 infoDictLength;
    UINT32 executablePhysAddr;
    UINT32 executableLength;
    UINT32 bundlePathPhysAddr;
    UINT32 bundlePathLength;
} booter_kext_file_info_t;

/* Checked against Apple's open-source _BooterKextFileInfo by the generated
 * tools/bootloader/handoff_layout.h. */

#define MAX_BOOTER_KEXTS 64u
typedef struct {
    UINT8 *stage;
    UINTN  stage_pages;
    UINT64 dest_phys;
    UINT32 blob_size;
    UINT32 plist_off;
    UINT32 plist_len;
    UINT32 path_off;
    UINT32 path_len;
    UINT32 exec_off;
    UINT32 exec_len;
} staged_kext_t;

static staged_kext_t gStagedKexts[MAX_BOOTER_KEXTS];
static UINTN gStagedKextCount = 0;

/* Mach-O segments are recorded, not copied, while boot services are alive:
 * part of the kernel's physical span is firmware EfiBootServicesCode, which
 * cannot be reserved until ExitBootServices.  xnu_copy_kernel() replays these
 * from the payload on the boot stack after boot services are gone. */
#define MAX_KERNEL_SEGS 32
typedef struct {
    UINT64 phys;
    UINT64 fileoff;
    UINT64 filesize;
    UINT64 vmsize;
} kernel_seg_t;
static kernel_seg_t gKernelSegs[MAX_KERNEL_SEGS];
static UINTN gKernelSegCount;
static const UINT8 *gKernelPayload;
static UINTN gKernelPayloadSize;
static UINT64 gBootStackBase;

/* The real XNU kernel is ~20 MiB with its __LINKEDIT, so the reader must
 * accept more than the old 8 MiB cap while still refusing an absurd file
 * that would exhaust memory. */
#define MAX_KERNEL_PAYLOAD (64u << 20)

/* Stage the payload at the top of the firmware's identity-mapped range.
 * An ~20 MiB pool allocation lands at 2 MiB, which is exactly where the
 * kernel's __TEXT segment wants to be, so it cannot stay in low pool. */
#define KERNEL_PAYLOAD_MAX_ADDR 0xFFFFFFFFULL

/* Read the whole file at `rel_path` relative to `base_dir` into pages below
 * KERNEL_PAYLOAD_MAX_ADDR. */
static EFI_STATUS efi_read_rel_file(EFI_BOOT_SERVICES *bs, EFI_FILE *base_dir,
                                    const CHAR16 *rel_path, void **out_buf,
                                    UINTN *out_size, UINTN *out_pages)
{
    EFI_FILE *f = 0;
    EFI_STATUS stt;
    UINTN sz;
    UINT8 *buf = 0;
    UINTN cap = 0;
    UINTN total = 0;

    *out_buf = 0;
    *out_size = 0;
    *out_pages = 0;

    stt = base_dir->Open(base_dir, &f, (void *)rel_path, 1 /*READ*/, 0);
    if (EFI_ERROR(stt)) {
        return stt;
    }
    /* Chunked read until EOF.  EFI_FILE_PROTOCOL.Read shrinks *BufferSize to
     * the number of bytes actually transferred and returns 0 bytes at end of
     * file, which is the exit condition. */
    for (;;) {
        if (total == cap) {
            UINTN newcap = cap ? cap * 2 : (16u << 10);
            EFI_PHYSICAL_ADDRESS addr = KERNEL_PAYLOAD_MAX_ADDR;
            if (newcap > MAX_KERNEL_PAYLOAD) {
                loader_log(LOG_ERROR, "payload larger than 64 MiB, refusing");
                if (buf) {
                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf,
                                  cap >> EFI_PAGE_SHIFT);
                }
                f->Close(f);
                return EFI_UNSUPPORTED;
            }
            if (EFI_ERROR(bs->AllocatePages(AllocateMaxAddress,
                                            EfiLoaderData,
                                            newcap >> EFI_PAGE_SHIFT,
                                            &addr))) {
                if (buf) {
                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf,
                                  cap >> EFI_PAGE_SHIFT);
                }
                f->Close(f);
                return EFI_UNSUPPORTED;
            }
            if (buf) {
                bs->CopyMem((void *)(UINTN)addr, buf, total);
                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf,
                              cap >> EFI_PAGE_SHIFT);
            }
            buf = (UINT8 *)(UINTN)addr;
            cap = newcap;
        }
        sz = cap - total;
        stt = f->Read(f, &sz, buf + total);
        if (EFI_ERROR(stt)) {
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf,
                          cap >> EFI_PAGE_SHIFT);
            f->Close(f);
            return stt;
        }
        if (sz == 0) {
            break;                       /* end of file */
        }
        total += sz;
    }
    f->Close(f);
    if (total == 0) {
        if (buf) {
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)buf,
                          cap >> EFI_PAGE_SHIFT);
        }
        return EFI_UNSUPPORTED;
    }
    *out_buf = buf;
    *out_size = total;
    *out_pages = cap >> EFI_PAGE_SHIFT;
    return EFI_SUCCESS;
}

/* Booter RAM disk (laptop profile: root file system loaded by the firmware
 * from a USB stick, so the kernel needs no storage driver).
 *
 * IOFindBSDRoot() (IOKitBSDInit.cpp:489-499) turns the /chosen/memory-map
 * "RAMDisk" property, two uintptr_t {physical base, byte size}, into
 * /dev/md0 and `rd=md0` roots on it.  It maps the base with
 * ml_static_ptovirt() (machine_routines.c:128-132: paddr | VM_MIN_KERNEL_
 * ADDRESS), which is only valid inside the booter region [kaddr,
 * kaddr+ksize) that Idle_PTs_init() maps, the same region the kexts and boot
 * data live in.  So \eden\root.img is read here into a high staging buffer
 * and placed in that region by stage_boot_data_window(); xnu_copy_kernel()
 * copies it after ExitBootServices, exactly like the booter kexts. */
#define EDEN_RAMDISK_PATH    L"eden\\root.img"
/* USB sticks written by older image tools keep the RAM disk here. */
#define EDEN_RAMDISK_PATH_OLD L"ravyn\\root.img"
#define EDEN_RAMDISK_CHUNK   (32u << 20)

static UINT8 *gRamdiskStage = 0;
static UINT64 gRamdiskSize = 0;
static UINT64 gRamdiskPhys = 0;          /* destination in the booter region */

/* Staging buffer above the booter-region ceiling, so it can never collide
 * with the window stage_boot_data_window() searches.  Falls back to any
 * pages; the window search also steps over the buffer. */
static EFI_PHYSICAL_ADDRESS alloc_high_stage(EFI_BOOT_SERVICES *bs, UINTN pages);

static void stage_ramdisk(EFI_BOOT_SERVICES *bs, EFI_HANDLE dev_handle)
{
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    EFI_FILE *root = 0, *f = 0;
    void *iface = 0;
    UINT64 size = 0, done = 0, next_report = 0;
    UINTN pages;
    EFI_PHYSICAL_ADDRESS addr = 0;
    EFI_STATUS stt;

    gRamdiskStage = 0;
    gRamdiskSize = 0;
    gRamdiskPhys = 0;
    if (!dev_handle ||
        EFI_ERROR(bs->HandleProtocol(dev_handle, &sfs_guid, &iface))) {
        return;
    }
    fs = (EFI_SIMPLE_FILE_SYSTEM *)iface;
    if (EFI_ERROR(fs->OpenVolume(fs, &root))) {
        return;
    }
    if (EFI_ERROR(root->Open(root, &f, (void *)EDEN_RAMDISK_PATH, 1 /*READ*/, 0)) &&
        EFI_ERROR(root->Open(root, &f, (void *)EDEN_RAMDISK_PATH_OLD, 1 /*READ*/, 0))) {
        root->Close(root);
        return;                          /* no RAM disk: normal disk boot */
    }
    /* SetPosition(0xFFFF...) moves to end of file (spec 13.5). */
    if (EFI_ERROR(f->SetPosition(f, ~0ULL)) || EFI_ERROR(f->GetPosition(f, &size)) ||
        EFI_ERROR(f->SetPosition(f, 0)) || size == 0 || (size & (EFI_PAGE_SIZE - 1)) != 0) {
        loader_log(LOG_ERROR, "ramdisk: cannot size \\eden\\root.img (%llu bytes)", size);
        goto out;
    }
    if (size >= XNU_BOOT_DATA_MAX_END) {
        loader_log(LOG_ERROR, "ramdisk: %llu MiB cannot fit below the %llu MiB booter-region ceiling",
                   size >> 20, (UINT64)XNU_BOOT_DATA_MAX_END >> 20);
        goto out;
    }
    pages = (UINTN)(size >> EFI_PAGE_SHIFT);
    addr = alloc_high_stage(bs, pages);
    if (!addr) {
        loader_log(LOG_ERROR, "ramdisk: cannot allocate %llu MiB staging buffer", size >> 20);
        goto out;
    }
    loader_log(LOG_INFO, "ramdisk: reading %llu MiB to stage 0x%016llx", size >> 20, (UINT64)addr);
    while (done < size) {
        UINTN want = (size - done) > EDEN_RAMDISK_CHUNK ?
                     EDEN_RAMDISK_CHUNK : (UINTN)(size - done);
        UINTN got = want;
        stt = f->Read(f, &got, (void *)(UINTN)(addr + done));
        if (EFI_ERROR(stt) || got == 0) {
            loader_log(LOG_ERROR, "ramdisk: read failed at %llu (status 0x%llx)",
                       done, (UINT64)stt);
            bs->FreePages(addr, pages);
            goto out;
        }
        done += got;
        if (done >= next_report) {
            loader_log(LOG_INFO, "ramdisk: %llu/%llu MiB", done >> 20, size >> 20);
            next_report += 128ULL << 20;
        }
    }
    gRamdiskStage = (UINT8 *)(UINTN)addr;
    gRamdiskSize = size;
    loader_log(LOG_INFO, "ramdisk: staged %llu MiB", size >> 20);
out:
    f->Close(f);
    root->Close(root);
}

static EFI_PHYSICAL_ADDRESS alloc_high_stage(EFI_BOOT_SERVICES *bs, UINTN pages)
{
    UINTN mapsize = 0, descsize = 0, key = 0, off;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    EFI_PHYSICAL_ADDRESS best = 0;
    UINT64 need = (UINT64)pages << EFI_PAGE_SHIFT;

    bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 4 * descsize;
    if (!EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map)) &&
        !EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
        for (off = 0; off < mapsize; off += descsize) {
            EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
            UINT64 s0 = d->PhysicalStart, e0 = s0 + d->NumberOfPages * EFI_PAGE_SIZE;
            if (d->Type != EfiConventionalMemory) {
                continue;
            }
            if (s0 < XNU_BOOT_DATA_MAX_END) {
                s0 = XNU_BOOT_DATA_MAX_END;
            }
            if (e0 > s0 && e0 - s0 >= need) {
                best = s0;
                break;
            }
        }
    }
    if (map) {
        bs->FreePool(map);
    }
    if (best && !EFI_ERROR(bs->AllocatePages(AllocateAddress, EfiLoaderData, pages, &best))) {
        return best;
    }
    best = 0;
    if (!EFI_ERROR(bs->AllocatePages(AllocateAnyPages, EfiLoaderData, pages, &best))) {
        return best;
    }
    return 0;
}

/* Read the whole file at `path` (relative to volume root) into pages below
 * KERNEL_PAYLOAD_MAX_ADDR.  On EFI_SUCCESS, buf_out/size_out/pages_out
 * receive the data pointer, byte count and allocated page count. */
static EFI_STATUS esp_read_file(EFI_BOOT_SERVICES *bs, EFI_HANDLE dev_handle,
                                const CHAR16 *path, void **out_buf,
                                UINTN *out_size, UINTN *out_pages)
{
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    static EFI_GUID file_guid = EFI_FILE_PROTOCOL_GUID;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    EFI_FILE *root = 0;
    EFI_STATUS stt;
    void *iface = 0;

    (void)file_guid;
    *out_buf = 0;
    *out_size = 0;
    *out_pages = 0;

    if (!dev_handle) {
        return EFI_UNSUPPORTED;
    }
    stt = bs->HandleProtocol(dev_handle, &sfs_guid, &iface);
    if (EFI_ERROR(stt)) {
        return stt;
    }
    fs = (EFI_SIMPLE_FILE_SYSTEM *)iface;
    stt = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(stt)) {
        return stt;
    }
    stt = efi_read_rel_file(bs, root, path, out_buf, out_size, out_pages);
    root->Close(root);
    if (!EFI_ERROR(stt)) {
        gFs = fs;
    }
    return stt;
}

/* D3 black box: append the loader log we have accumulated to \eden\loader.log
 * on the very volume the payload came from.  Source: UEFI spec 13.5
 * (EFI_FILE_PROTOCOL Open with CREATE, SetPosition(~0) = end of file, Write),
 * cross-checked against EDK2 MdePkg Include/Protocol/SimpleFileSystem.h.
 * Must run before ExitBootServices: the SimpleFileSystem handle is a boot
 * service.  Exactly one flush per boot; later boots append their own section. */
static void blackbox_flush_to_esp(void)
{
    EFI_FILE *root = 0, *f = 0;
    EFI_STATUS stt;
    UINTN written;

    if (gBlackboxFlushed || !gFs) {
        return;
    }
    loader_log(LOG_INFO, "blackbox: appending %llu bytes to \\eden\\loader.log",
               (UINT64)gBlackboxLen);
    gBlackboxFlushed = 1;

    if (EFI_ERROR(gFs->OpenVolume(gFs, &root))) {
        loader_log(LOG_ERROR, "blackbox: OpenVolume failed");
        return;
    }
    stt = root->Open(root, &f, (void *)u"\\eden\\loader.log",
                     EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE |
                     EFI_FILE_MODE_CREATE, 0);
    if (EFI_ERROR(stt)) {
        /* A fat:rw: staging folder has no \eden yet; create it (UEFI
         * 13.5.1: CREATE + EFI_FILE_DIRECTORY makes a directory). */
        EFI_FILE *dir = 0;
        if (!EFI_ERROR(root->Open(root, &dir, (void *)u"\\eden",
                                  EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE |
                                  EFI_FILE_MODE_CREATE, EFI_FILE_DIRECTORY))) {
            dir->Close(dir);
            stt = root->Open(root, &f, (void *)u"\\eden\\loader.log",
                             EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE |
                             EFI_FILE_MODE_CREATE, 0);
        }
    }
    if (EFI_ERROR(stt)) {
        loader_log(LOG_ERROR, "blackbox: open \\eden\\loader.log failed (0x%llx)",
                   (UINT64)stt);
        root->Close(root);
        return;
    }
    if (EFI_ERROR(f->SetPosition(f, ~0ULL))) {
        loader_log(LOG_ERROR, "blackbox: SetPosition(end) failed");
        f->Close(f);
        root->Close(root);
        return;
    }
    written = gBlackboxLen;
    stt = f->Write(f, &written, gBlackboxLog);
    if (EFI_ERROR(stt) || written != gBlackboxLen) {
        loader_log(LOG_ERROR, "blackbox: write failed (0x%llx, %llu/%llu bytes)",
                   (UINT64)stt, (UINT64)written, (UINT64)gBlackboxLen);
    } else {
        loader_log(LOG_INFO, "blackbox: %llu bytes appended to the ESP",
                   (UINT64)written);
    }
    f->Close(f);
    root->Close(root);
}

/* Info.plist and bundle path helpers, shared with the other loader. */
#include "booter_kext.h"

static void free_staged_kexts(EFI_BOOT_SERVICES *bs)
{
    UINTN i;
    for (i = 0; i < gStagedKextCount; i++) {
        if (gStagedKexts[i].stage) {
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)gStagedKexts[i].stage,
                          gStagedKexts[i].stage_pages);
            gStagedKexts[i].stage = 0;
        }
    }
    gStagedKextCount = 0;
}

/* Stage a single .kext bundle (deep Contents/Info.plist or shallow Info.plist)
 * into its own 4 KiB-aligned EfiLoaderData buffer for OSKext::initWithBooterData
 * (Kernel/xnu/libkern/c++/OSKext.cpp:1768-1915). */
static int stage_one_kext(EFI_BOOT_SERVICES *bs, EFI_FILE *kext_dir,
                          const char *posix_path)
{
    void *plist_buf = 0, *exec_buf = 0;
    UINTN plist_sz = 0, plist_pages = 0;
    UINTN exec_sz = 0, exec_pages = 0;
    int deep = 1;
    char exec_name[64];
    int has_exec_key;
    UINT32 plist_off, plist_len, path_off, path_len, exec_off, exec_len;
    UINT32 raw_end, blob_size;
    UINTN stage_pages;
    EFI_PHYSICAL_ADDRESS stage_phys = KERNEL_PAYLOAD_MAX_ADDR;
    UINT8 *stage;
    staged_kext_t *slot;

    if (gStagedKextCount >= MAX_BOOTER_KEXTS) {
        return 0;
    }
    if (EFI_ERROR(efi_read_rel_file(bs, kext_dir, u"Contents\\Info.plist",
                                    &plist_buf, &plist_sz, &plist_pages))) {
        deep = 0;
        if (EFI_ERROR(efi_read_rel_file(bs, kext_dir, u"Info.plist",
                                        &plist_buf, &plist_sz, &plist_pages))) {
            return 0;
        }
    }

    has_exec_key = plist_find_executable((const char *)plist_buf, plist_sz,
                                         exec_name, sizeof(exec_name));
    if (has_exec_key) {
        CHAR16 rel1[160], rel2[160];
        const char *p1 = deep ? "Contents\\MacOS\\" : "";
        const char *p2 = deep ? "" : "Contents\\MacOS\\";
        EFI_STATUS est = EFI_NOT_FOUND;

        if (build_u16_exec_path(rel1, 160, p1, exec_name)) {
            est = efi_read_rel_file(bs, kext_dir, rel1, &exec_buf, &exec_sz,
                                    &exec_pages);
        }
        if (EFI_ERROR(est) && build_u16_exec_path(rel2, 160, p2, exec_name)) {
            est = efi_read_rel_file(bs, kext_dir, rel2, &exec_buf, &exec_sz,
                                    &exec_pages);
        }
        if (EFI_ERROR(est)) {
            /* e.g. System.kext/PlugIns/Kasan.kext on non-KASAN RELEASE builds
             * declares CFBundleExecutable=Kasan without installing a binary;
             * OSKext::loadExecutable (OSKext.cpp:5505) rejects declared-but-
             * missing executables, so skip incomplete bundles cleanly. */
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)plist_buf, plist_pages);
            return 0;
        }
    }

    plist_off = (UINT32)sizeof(booter_kext_file_info_t);
    plist_len = (UINT32)plist_sz + 1u; /* NUL-terminated for OSUnserializeXML */
    path_off  = plist_off + plist_len;
    path_len  = (UINT32)ascii_strlen(posix_path) + 1u;
    exec_off  = (path_off + path_len + 15u) & ~15u;
    exec_len  = (UINT32)exec_sz;
    raw_end   = exec_len ? (exec_off + exec_len) : (path_off + path_len);
    blob_size = (raw_end + (UINT32)(EFI_PAGE_SIZE - 1u)) &
                ~(UINT32)(EFI_PAGE_SIZE - 1u);
    stage_pages = (UINTN)(blob_size >> EFI_PAGE_SHIFT);

    if (EFI_ERROR(bs->AllocatePages(AllocateMaxAddress, EfiLoaderData,
                                    stage_pages, &stage_phys))) {
        if (exec_buf) {
            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)exec_buf, exec_pages);
        }
        bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)plist_buf, plist_pages);
        return 0;
    }

    stage = (UINT8 *)(UINTN)stage_phys;
    bs->SetMem(stage, (UINTN)blob_size, 0);
    bs->CopyMem(stage + plist_off, plist_buf, plist_sz);
    bs->CopyMem(stage + path_off, (void *)posix_path, path_len - 1u);
    if (exec_buf && exec_sz) {
        bs->CopyMem(stage + exec_off, exec_buf, exec_sz);
        bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)exec_buf, exec_pages);
    }
    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)plist_buf, plist_pages);

    slot = &gStagedKexts[gStagedKextCount++];
    slot->stage       = stage;
    slot->stage_pages = stage_pages;
    slot->dest_phys   = 0;
    slot->blob_size   = blob_size;
    slot->plist_off   = plist_off;
    slot->plist_len   = plist_len;
    slot->path_off    = path_off;
    slot->path_len    = path_len;
    slot->exec_off    = exec_off;
    slot->exec_len    = exec_len;
    return 1;
}

static void scan_kext_dir(EFI_BOOT_SERVICES *bs, EFI_FILE *dir,
                          const char *posix_dir, int depth)
{
    UINT8 info_stack[1024] __attribute__((aligned(8)));

    for (;;) {
        UINTN bsz = sizeof(info_stack);
        EFI_FILE_INFO *fi = (EFI_FILE_INFO *)(void *)info_stack;
        void *pool_info = 0;
        EFI_STATUS stt = dir->Read(dir, &bsz, fi);

        if (stt == EFI_BUFFER_TOO_SMALL) {
            if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, bsz, &pool_info))) {
                break;
            }
            fi = (EFI_FILE_INFO *)pool_info;
            stt = dir->Read(dir, &bsz, fi);
        }
        if (EFI_ERROR(stt) || bsz == 0) {
            if (pool_info) {
                bs->FreePool(pool_info);
            }
            break;
        }

        if ((fi->Attribute & EFI_FILE_DIRECTORY) != 0 &&
            !(fi->FileName[0] == '.' &&
              (fi->FileName[1] == 0 ||
               (fi->FileName[1] == '.' && fi->FileName[2] == 0))) &&
            ends_with_kext_u16(fi->FileName)) {
            EFI_FILE *sub = 0;
            char child_posix[256];
            if (join_posix_u16(child_posix, sizeof(child_posix), posix_dir,
                               fi->FileName) &&
                !EFI_ERROR(dir->Open(dir, &sub, fi->FileName, 1 /*READ*/, 0))) {
                (void)stage_one_kext(bs, sub, child_posix);
                if (depth == 0) {
                    EFI_FILE *plug = 0;
                    char plug_posix[256];
                    if (join_posix_u16(plug_posix, sizeof(plug_posix),
                                       child_posix, u"Contents/PlugIns") &&
                        !EFI_ERROR(sub->Open(sub, &plug, u"Contents\\PlugIns",
                                             1 /*READ*/, 0))) {
                        scan_kext_dir(bs, plug, plug_posix, 1);
                        plug->Close(plug);
                    }
                    if (join_posix_u16(plug_posix, sizeof(plug_posix),
                                       child_posix, u"PlugIns") &&
                        !EFI_ERROR(sub->Open(sub, &plug, u"PlugIns",
                                             1 /*READ*/, 0))) {
                        scan_kext_dir(bs, plug, plug_posix, 1);
                        plug->Close(plug);
                    }
                }
                sub->Close(sub);
            }
        }
        if (pool_info) {
            bs->FreePool(pool_info);
        }
    }
}

static void stage_booter_kexts(EFI_BOOT_SERVICES *bs, EFI_HANDLE dev_handle)
{
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    EFI_FILE *root = 0, *ext_dir = 0;
    void *iface = 0;
    UINT64 total_bytes = 0;
    UINTN i;

    gStagedKextCount = 0;
    if (!dev_handle ||
        EFI_ERROR(bs->HandleProtocol(dev_handle, &sfs_guid, &iface))) {
        return;
    }
    fs = (EFI_SIMPLE_FILE_SYSTEM *)iface;
    if (EFI_ERROR(fs->OpenVolume(fs, &root))) {
        return;
    }
    if (EFI_ERROR(root->Open(root, &ext_dir,
                             u"\\System\\Library\\Extensions", 1 /*READ*/, 0))) {
        root->Close(root);
        loader_log(LOG_WARN, "no \\System\\Library\\Extensions (0 kexts staged)");
        return;
    }
    scan_kext_dir(bs, ext_dir, "/System/Library/Extensions", 0);
    ext_dir->Close(ext_dir);
    root->Close(root);

    for (i = 0; i < gStagedKextCount; i++) {
        total_bytes += gStagedKexts[i].blob_size;
    }
    loader_log(LOG_INFO, "staged %llu kexts (%llu bytes)",
               (UINT64)gStagedKextCount, total_bytes);
}

/* ---------------------------------------------------------------------- */
/* boot_args (D3) -- byte-for-byte copy of Kernel/xnu/pexpert/pexpert/i386/boot.h */
/* ---------------------------------------------------------------------- */
#define BOOT_LINE_LENGTH 1024
#define kBootArgsRevision 0
#define kBootArgsVersion 2
#define kBootArgsEfiMode64 64
/* v_display value for a linear framebuffer (pexpert/i386/boot.h:108). */
#define GRAPHICS_MODE 1
#define FB_TEXT_MODE 2

typedef struct { UINT32 v_display, v_rowBytes, v_width, v_height, v_depth;
                 UINT8 v_rotate; UINT8 v_resv_byte[3]; UINT32 v_resv[6];
                 UINT64 v_baseAddr; } Boot_Video;
typedef struct { UINT32 v_baseAddr, v_display, v_rowBytes, v_width, v_height, v_depth; } Boot_VideoV1;

typedef struct boot_args {
    UINT16 Revision;
    UINT16 Version;
    UINT8  efiMode;
    UINT8  debugMode;
    UINT16 flags;
    char   CommandLine[BOOT_LINE_LENGTH];
    UINT32 MemoryMap;
    UINT32 MemoryMapSize;
    UINT32 MemoryMapDescriptorSize;
    UINT32 MemoryMapDescriptorVersion;
    Boot_VideoV1 VideoV1;
    UINT32 deviceTreeP;
    UINT32 deviceTreeLength;
    UINT32 kaddr;
    UINT32 ksize;
    UINT32 efiRuntimeServicesPageStart;
    UINT32 efiRuntimeServicesPageCount;
    UINT64 efiRuntimeServicesVirtualPageStart;
    UINT32 efiSystemTable;
    UINT32 kslide;
    UINT32 performanceDataStart;
    UINT32 performanceDataSize;
    UINT32 keyStoreDataStart;
    UINT32 keyStoreDataSize;
    UINT64 bootMemStart;
    UINT64 bootMemSize;
    UINT64 PhysicalMemorySize;
    UINT64 FSBFrequency;
    UINT64 pciConfigSpaceBaseAddress;
    UINT32 pciConfigSpaceStartBusNumber;
    UINT32 pciConfigSpaceEndBusNumber;
    UINT32 csrActiveConfig;
    UINT32 csrCapabilities;
    UINT32 boot_SMC_plimit;
    UINT16 bootProgressMeterStart;
    UINT16 bootProgressMeterEnd;
    Boot_Video Video;
    UINT32 apfsDataStart;
    UINT32 apfsDataSize;
    UINT32 __reserved4[710];
} boot_args_t;

/* Every loader->kernel structure (boot_args, both Boot_Video forms, the EFI
 * memory-range descriptor, the staged-kext header and the DT buffer) has its
 * size and field offsets checked against Apple's XNU 19.6.0 sources here.
 * Values are generated, never typed by hand:
 *   Apple: xnu-6153.141.1/pexpert/pexpert/i386/boot.h
 *   Apple: xnu-6153.141.1/libkern/c++/OSKext.cpp:1758-1765
 *   Apple: xnu-6153.141.1/libsa/bootstrap.cpp:582-589
 * Gate: tools/tests/legacy/E6-layout.sh. */
#include "handoff_layout.h"

/* Extra boot-args loaded from the ESP \boot-args file (ASCII, one argument
 * word per whitespace token, e.g. "-s" for single-user).  Mirrors how
 * com.apple.Boot.plist boot-args are appended to the default kernel flags on
 * macOS.  Empty by default; build_boot_args() appends it verbatim. */
static char gBootArgsFile[BOOT_LINE_LENGTH];
static UINTN gBootArgsFileLen = 0;
/* /chosen/boot-uuid for the GPT root partition (gRootUUID[0] is set when
 * present; the 37-byte UUID string including its NUL starts at [1]). */
static char gRootUUID[1 + 37];

/* On a failed fixed-address reservation, print every firmware memory-map
 * descriptor that overlaps [addr, addr+len) so the occupying type is visible
 * in the serial log instead of just the address. */
/* True when the ESP boot-args file contains the token `tok` exactly
 * (space separated).  Used for loader-only test switches. */
static int boot_args_file_has(const char *tok)
{
    UINTN i = 0, n = 0;

    while (tok[n]) {
        n++;
    }
    while (i + n <= gBootArgsFileLen) {
        UINTN k = 0;
        while (k < n && gBootArgsFile[i + k] == tok[k]) {
            k++;
        }
        if (k == n && (i == 0 || gBootArgsFile[i - 1] == ' ') &&
            (i + n == gBootArgsFileLen || gBootArgsFile[i + n] == ' ' ||
             gBootArgsFile[i + n] == '\n' || gBootArgsFile[i + n] == 0)) {
            return 1;
        }
        i++;
    }
    return 0;
}

static void say_memmap_covering(EFI_BOOT_SERVICES *bs, UINT64 addr, UINT64 len)
{
    UINTN mapsize = 0, descsize = 0, key = 0, off;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    UINT64 end = addr + len;

    (void)bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 2 * descsize;
    if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map))) {
        return;
    }
    if (EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize,
                                   &descver))) {
        bs->FreePool(map);
        return;
    }
    for (off = 0; off < mapsize; off += descsize) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
        UINT64 dend = d->PhysicalStart + d->NumberOfPages * EFI_PAGE_SIZE;
        if (d->PhysicalStart < end && addr < dend) {
            loader_log(LOG_DEBUG, "memmap type %u at 0x%016llx-0x%016llx",
                       (unsigned)d->Type, (UINT64)d->PhysicalStart, (UINT64)dend);
        }
    }
    bs->FreePool(map);
}

/* Parse + stage the kernel image.  On success returns entry point and
 * allocates a boot stack; rsp_out receives its top. */
static int load_kernel_image(EFI_BOOT_SERVICES *bs, void *file_data, UINTN size,
                             UINT64 *entry_out, UINT64 *rsp_out,
                             UINT64 *kphys_base_out, UINT64 *kphys_size_out)
{
    Elf64_Ehdr *eh = (Elf64_Ehdr *)file_data;
    Elf64_Phdr *ph;
    UINTN i;
    UINT64 entry = 0;
    UINT64 lo = ~0ULL, hi = 0;

    if (size < sizeof(Elf64_Ehdr) ||
        eh->Ident[0] != 0x7F || eh->Ident[1] != 'E' ||
        eh->Ident[2] != 'L'  || eh->Ident[3] != 'F' ||
        eh->Machine != EM_X86_64 || eh->Type != ET_EXEC) {
        loader_log(LOG_ERROR, "not a x86-64 ET_EXEC ELF64");
        return 0;
    }
    if (eh->PhEntSize < sizeof(Elf64_Phdr) ||
        eh->PhOff + (UINT64)eh->PhNum * eh->PhEntSize > size) {
        loader_log(LOG_ERROR, "ELF program headers out of bounds");
        return 0;
    }
    ph = (Elf64_Phdr *)((UINT8 *)file_data + eh->PhOff);
    for (i = 0; i < eh->PhNum; i++) {
        Elf64_Phdr *p = (Elf64_Phdr *)((UINT8 *)ph + i * eh->PhEntSize);
        if (p->Type != PT_LOAD) {
            continue;
        }
        if (p->FileSiz > size || p->Offset > size - p->FileSiz) {
            loader_log(LOG_ERROR, "PT_LOAD file extent past the end of the payload");
            return 0;
        }
        if (p->MemSiz < p->FileSiz) {
            loader_log(LOG_ERROR, "PT_LOAD has MemSiz < FileSiz");
            return 0;
        }
        /* The loader copies to the link address with the firmware's page
         * tables still active, so the image has to live in the identity-
         * mapped, firmware-usable window below 4 GiB and above the low
         * 1 MiB that the firmware itself uses.  A payload linked anywhere
         * else is a silent triple fault, so it is refused here. */
        if (p->Vaddr < KERNEL_MIN_ADDR) {
            loader_log(LOG_ERROR, "PT_LOAD below 1 MiB (0x%016llx), refusing",
                       (UINT64)p->Vaddr);
            return 0;
        }
        if (p->Vaddr + p->MemSiz > KERNEL_MAX_END || p->Vaddr + p->MemSiz < p->Vaddr) {
            loader_log(LOG_ERROR, "PT_LOAD above the 4 GiB identity map, refusing");
            return 0;
        }
        {
            UINTN j;
            for (j = 0; j < i; j++) {
                Elf64_Phdr *q = (Elf64_Phdr *)((UINT8 *)ph + j * eh->PhEntSize);
                if (q->Type != PT_LOAD) {
                    continue;
                }
                if (p->Vaddr < q->Vaddr + q->MemSiz &&
                    q->Vaddr < p->Vaddr + p->MemSiz) {
                    loader_log(LOG_ERROR, "overlapping PT_LOAD segments, refusing");
                    return 0;
                }
            }
        }
        if (p->Vaddr < lo) { lo = p->Vaddr; }
        if (p->Vaddr + p->MemSiz > hi) { hi = p->Vaddr + p->MemSiz; }
    }
    if (lo == ~0ULL) {
        loader_log(LOG_ERROR, "no PT_LOAD segments");
        return 0;
    }
    /* Jumping to an entry point outside the copied image is the failure mode
     * that presents as an invalid-opcode exception somewhere unrelated. */
    {
        int entry_ok = 0;
        for (i = 0; i < eh->PhNum; i++) {
            Elf64_Phdr *p = (Elf64_Phdr *)((UINT8 *)ph + i * eh->PhEntSize);
            if (p->Type == PT_LOAD && eh->Entry >= p->Vaddr &&
                eh->Entry < p->Vaddr + p->MemSiz) {
                entry_ok = 1;
                break;
            }
        }
        if (!entry_ok) {
            loader_log(LOG_ERROR, "e_entry 0x%016llx is outside every PT_LOAD, refusing",
                       (UINT64)eh->Entry);
            return 0;
        }
    }
    /* Reserve [lo, hi) at its fixed link address.  The stub links at
     * 0x100000 which OVMF maps as conventional RAM post-EBS.
     *
     * The range is rounded *down* to a page first.  AllocatePages with
     * AllocateAddress requires a page-aligned address and returns
     * EFI_INVALID_PARAMETER otherwise, and a kernel whose first PT_LOAD
     * starts at 0x1000b0 (the ELF headers sit in front of .text) is not
     * aligned -- which made every handoff fail with "cannot reserve link
     * range" while looking like a memory-map problem. */
    {
        UINT64 lo_page = lo & ~(EFI_PAGE_SIZE - 1);
        UINT64 hi_page = (hi + EFI_PAGE_SIZE - 1) & ~(EFI_PAGE_SIZE - 1);
        UINT64 pages = (hi_page - lo_page) >> EFI_PAGE_SHIFT;
        UINT64 addr = lo_page;
        EFI_STATUS stt = bs->AllocatePages(AllocateAddress, EfiLoaderCode,
                                           (UINTN)pages, &addr);
        if (EFI_ERROR(stt) || addr != lo_page) {
            loader_log(LOG_ERROR, "cannot reserve link range 0x%016llx (%llu pages)",
                       (UINT64)lo_page, (UINT64)pages);
            say_memmap_covering(bs, lo_page, hi_page - lo_page);
            return 0;
        }
    }
    for (i = 0; i < eh->PhNum; i++) {
        Elf64_Phdr *p = (Elf64_Phdr *)((UINT8 *)ph + i * eh->PhEntSize);
        if (p->Type != PT_LOAD) {
            continue;
        }
        bs->CopyMem((void *)(UINTN)p->Vaddr,
                    (UINT8 *)file_data + p->Offset, p->FileSiz);
        if (p->MemSiz > p->FileSiz) {
            bs->SetMem((void *)(UINTN)(p->Vaddr + p->FileSiz),
                      (UINTN)(p->MemSiz - p->FileSiz), 0);
        }
    }
    /* Boot stack: allocate ANY 16 pages, pass top in rsp. */
    {
        UINT64 stk = 0;
        if (EFI_ERROR(bs->AllocatePages(AllocateAnyPages, EfiLoaderData,
                                        BOOTKSTACK_SIZE / EFI_PAGE_SIZE, &stk))) {
            loader_log(LOG_ERROR, "boot stack allocation failed");
            return 0;
        }
        *rsp_out = stk + BOOTKSTACK_SIZE;
    }
    entry = eh->Entry;
    *entry_out = entry;
    if (kphys_base_out) { *kphys_base_out = lo; }
    if (kphys_size_out) { *kphys_size_out = hi - lo; }
    say("EDENOS-KERNEL-LOAD ");
    say_dec(size);
    say(" bytes, image 0x");
    say_hex(lo, 16);
    say("-0x");
    say_hex(hi, 16);
    say(", entry 0x");
    say_hex(entry, 16);
    say("\n");
    return 1;
}

/* Parse a Mach-O 64 kernel (XNU) and record its segments.  The actual copy
 * into the kernel's fixed physical addresses is deferred to
 * xnu_copy_kernel() after ExitBootServices, because OVMF keeps its own
 * boot-services code inside the kernel's span.  On success returns the
 * physical entry point and allocates a boot stack; also reports the physical
 * base and span of the image for boot_args. */
static int load_macho_kernel_image(EFI_BOOT_SERVICES *bs, void *file_data, UINTN size,
                                   UINT64 *entry_out, UINT64 *rsp_out,
                                   UINT64 *kphys_base_out, UINT64 *kphys_size_out)
{
    mach_header_64_t *mh = (mach_header_64_t *)file_data;
    UINT8 *base = (UINT8 *)file_data;
    UINT8 *lc = base + sizeof(mach_header_64_t);
    UINTN i;
    UINT64 entry_vm = 0;
    UINT64 have_entry = 0;
    UINT64 min_phys = ~0ULL, max_phys = 0;
    UINT64 ncmds = 0;

    gKernelSegCount = 0;
    gKernelPayload = 0;
    gKernelPayloadSize = 0;
    gBootStackBase = 0;
    gBootDataStage = 0;
    gBootDataPhys = 0;
    gPostKernelEnd = 0;

    if (size < sizeof(mach_header_64_t) || mh->magic != MH_MAGIC_64 ||
        mh->cputype != CPU_TYPE_X86_64) {
        loader_log(LOG_ERROR, "not a Mach-O 64 x86_64 image");
        return 0;
    }
    if (mh->filetype != MH_EXECUTE && mh->filetype != MH_FILESET) {
        loader_log(LOG_ERROR, "Mach-O filetype not executable/fileset");
        return 0;
    }
    ncmds = mh->ncmds;
    if (sizeof(mach_header_64_t) + mh->sizeofcmds > size) {
        loader_log(LOG_ERROR, "Mach-O load commands out of bounds");
        return 0;
    }

    /* First pass: load every LC_SEGMENT_64. */
    for (i = 0; i < ncmds; i++) {
        load_command_t *cmd = (load_command_t *)lc;
        if (lc + sizeof(load_command_t) > base + size) {
            break;
        }
        if (cmd->cmd == LC_SEGMENT_64) {
            segment_command_64_t *seg = (segment_command_64_t *)lc;
            UINT64 vmaddr, vmsize, fileoff, filesize;
            UINT64 phys;

            if (lc + sizeof(segment_command_64_t) > base + size) {
                loader_log(LOG_ERROR, "truncated LC_SEGMENT_64");
                return 0;
            }
            vmaddr = seg->vmaddr;
            vmsize = seg->vmsize;
            fileoff = seg->fileoff;
            filesize = seg->filesize;

            if (vmsize == 0) {
                lc += cmd->cmdsize;
                continue;
            }
            if (vmaddr < VM_MIN_KERNEL_ADDRESS) {
                loader_log(LOG_ERROR, "Mach-O segment below kernel base, refusing");
                return 0;
            }
            if (fileoff > size || filesize > size - fileoff) {
                loader_log(LOG_ERROR, "Mach-O segment file extent past EOF");
                return 0;
            }
            if (filesize > vmsize) {
                loader_log(LOG_ERROR, "Mach-O segment FileSiz > MemSiz");
                return 0;
            }

            phys = vmaddr - VM_MIN_KERNEL_ADDRESS;
            if (phys + vmsize < phys) {
                loader_log(LOG_ERROR, "Mach-O segment overflow");
                return 0;
            }
            if (gKernelSegCount >= MAX_KERNEL_SEGS) {
                loader_log(LOG_ERROR, "too many Mach-O segments");
                return 0;
            }
            gKernelSegs[gKernelSegCount].phys = phys;
            gKernelSegs[gKernelSegCount].fileoff = fileoff;
            gKernelSegs[gKernelSegCount].filesize = filesize;
            gKernelSegs[gKernelSegCount].vmsize = vmsize;
            gKernelSegCount++;

            if (phys < min_phys) { min_phys = phys; }
            if (phys + vmsize > max_phys) { max_phys = phys + vmsize; }
        }
        if (cmd->cmdsize == 0) {
            break;
        }
        lc += cmd->cmdsize;
    }

    /* Second pass: entry point. */
    lc = base + sizeof(mach_header_64_t);
    for (i = 0; i < ncmds; i++) {
        load_command_t *cmd = (load_command_t *)lc;
        if (cmd->cmdsize == 0) {
            break;
        }
        if (cmd->cmd == LC_UNIXTHREAD) {
            /* flavor, count, then x86_thread_state64_t; rip is field 16. */
            UINT32 *p = (UINT32 *)(lc + 8);
            UINT32 flavor = p[0];
            UINT32 count = p[1];
            UINT64 *state = (UINT64 *)(lc + 16);
            (void)flavor;
            (void)count;
            if (count >= 17 * 2) {
                entry_vm = state[16];
                have_entry = 1;
            }
        } else if (cmd->cmd == LC_MAIN) {
            /* entryoff is first field after cmd/cmdsize. */
            UINT64 *off = (UINT64 *)(lc + 8);
            entry_vm = *off + (min_phys + VM_MIN_KERNEL_ADDRESS); /* approx */
            /* LC_MAIN entryoff is relative to __TEXT; better not use. */
            have_entry = 0; /* prefer UNIXTHREAD */
        }
        lc += cmd->cmdsize;
    }

    if (!have_entry) {
        /* Fall back: try any LC_MAIN entryoff as absolute vm? Skip. */
        loader_log(LOG_ERROR, "no LC_UNIXTHREAD entry found");
        return 0;
    }
    if (entry_vm < VM_MIN_KERNEL_ADDRESS) {
        loader_log(LOG_ERROR, "Mach-O entry below kernel base");
        return 0;
    }

    /* Boot stack: high, because the copy after ExitBootServices must not run
     * on firmware stack memory that lies inside the kernel's span. */
    {
        EFI_PHYSICAL_ADDRESS stk = KERNEL_PAYLOAD_MAX_ADDR;
        if (EFI_ERROR(bs->AllocatePages(AllocateMaxAddress, EfiLoaderData,
                                        BOOTKSTACK_SIZE / EFI_PAGE_SIZE, &stk))) {
            loader_log(LOG_ERROR, "boot stack allocation failed");
            return 0;
        }
        gBootStackBase = (UINT64)stk;
        *rsp_out = (UINT64)stk + BOOTKSTACK_SIZE;
    }

    gKernelPayload = base;
    gKernelPayloadSize = size;
    *entry_out = entry_vm - VM_MIN_KERNEL_ADDRESS;
    if (kphys_base_out) { *kphys_base_out = min_phys; }
    if (kphys_size_out) { *kphys_size_out = max_phys - min_phys; }

    say("EDENOS-KERNEL-LOAD (macho) entry 0x");
    say_hex(*entry_out, 16);
    say(" (");
    say_dec(gKernelSegCount);
    say(" segments deferred)\n");
    return 1;
}

/* Called from xnu_handoff.S after ExitBootServices, already on the high boot
 * stack.  Boot services are gone, so this must use plain memory operations
 * only -- no CopyMem/SetMem. */
void xnu_copy_kernel(void)
{
    UINTN i;

    loader_log(LOG_INFO, "handoff: copying kernel segments");
    for (i = 0; i < gKernelSegCount; i++) {
        volatile UINT8 *dst = (volatile UINT8 *)(UINTN)gKernelSegs[i].phys;
        const volatile UINT8 *src =
            (const volatile UINT8 *)(gKernelPayload + gKernelSegs[i].fileoff);
        UINTN n = (UINTN)gKernelSegs[i].filesize;

        while (n--) {
            *dst++ = *src++;
        }
        n = (UINTN)(gKernelSegs[i].vmsize - gKernelSegs[i].filesize);
        while (n--) {
            *dst++ = 0;
        }
    }
    if (gBootDataStage) {
        volatile UINT64 *dst = (volatile UINT64 *)(UINTN)gBootDataPhys;
        const volatile UINT64 *src = (const volatile UINT64 *)(const void *)gBootDataStage;
        UINTN n = (UINTN)(XNU_BOOT_DATA_SIZE / sizeof(UINT64));
        while (n--) {
            *dst++ = *src++;
        }
    }
    for (i = 0; i < gStagedKextCount; i++) {
        volatile UINT64 *dst =
            (volatile UINT64 *)(UINTN)gStagedKexts[i].dest_phys;
        const volatile UINT64 *src =
            (const volatile UINT64 *)(const void *)gStagedKexts[i].stage;
        UINTN n = (UINTN)(gStagedKexts[i].blob_size / sizeof(UINT64));
        while (n--) {
            *dst++ = *src++;
        }
    }
    if (gRamdiskSize) {
        volatile UINT64 *dst = (volatile UINT64 *)(UINTN)gRamdiskPhys;
        const volatile UINT64 *src = (const volatile UINT64 *)(const void *)gRamdiskStage;
        UINTN n = (UINTN)(gRamdiskSize / sizeof(UINT64));
        while (n--) {
            *dst++ = *src++;
        }
    }
    loader_log(LOG_INFO, "handoff: kernel segments copied");
    fb_mark(10, FB_MARK_GREEN);   /* copied; jumping to the kernel next */
}

/* Harvest conventional memory into the bootinfo block at BOOTINFO_ADDR.
 *
 * The block lives at a fixed physical address because the kernel hands over
 * before it has a heap: writing to 0x90000 without reserving it is a write to
 * firmware-owned memory, and the firmware is free to reuse that page (or to
 * have it mapped read-only) until ExitBootServices.  Returns 0 when the block
 * could not be reserved, so the caller can refuse the handoff instead of
 * jumping to a kernel with a bootinfo pointer to somebody else's memory. */
static int write_bootinfo(EFI_BOOT_SERVICES *bs)
{
    UINTN mapsize = 0, descsize = 0, key = 0;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    bootinfo_t *bi = (bootinfo_t *)(UINTN)BOOTINFO_ADDR;
    UINTN off;
    UINT64 bi_addr = BOOTINFO_ADDR;

    if (EFI_ERROR(bs->AllocatePages(AllocateAddress, EfiLoaderData, 1, &bi_addr)) ||
        bi_addr != BOOTINFO_ADDR) {
        loader_log(LOG_ERROR, "bootinfo: cannot reserve page 0x%016llx",
                   (UINT64)BOOTINFO_ADDR);
        return 0;
    }

    bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 2 * descsize;
    if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map))) {
        return 0;
    }
    if (EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
        bs->FreePool(map);
        return 0;
    }
    bs->SetMem(bi, sizeof(*bi), 0);
    bi->magic = BOOTINFO_MAGIC;
    bi->version = BOOTINFO_VERSION;
    bi->memmap_size = descsize;
    for (off = 0; off < mapsize; off += descsize) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
        if (d->Type == EfiConventionalMemory && d->NumberOfPages &&
            bi->entry_count < 64) {
            bi->entries[bi->entry_count].base = d->PhysicalStart;
            bi->entries[bi->entry_count].pages = d->NumberOfPages;
            bi->entry_count++;
        }
    }
    bs->FreePool(map);
    (void)key; /* caller re-fetches key right before ExitBootServices */
    return 1;
}

/* ---------------------------------------------------------------------- */
/* Minimal flattened device tree (D5)                                       */
/* ---------------------------------------------------------------------- */
#define XNU_RANDOM_SEED_SIZE 64u

/* EFI_RNG_PROTOCOL (UEFI 2.4+), the source Apple's boot.efi uses.  OVMF backs
 * it with virtio-rng (host entropy) or RDRAND. */
static void fill_random_seed_cpu(UINT8 out[XNU_RANDOM_SEED_SIZE]);
typedef struct EFI_RNG_PROTOCOL EFI_RNG_PROTOCOL;
struct EFI_RNG_PROTOCOL {
    EFI_STATUS (EFIAPI *GetInfo)(EFI_RNG_PROTOCOL *This, UINTN *ListSize, EFI_GUID *List);
    EFI_STATUS (EFIAPI *GetRNG)(EFI_RNG_PROTOCOL *This, EFI_GUID *Algorithm,
                               UINTN Length, UINT8 *Value);
};
static EFI_GUID gRngProtocolGuid = {
    0x3152bca5, 0xeade, 0x433d, { 0x86, 0x2e, 0xc0, 0x1c, 0xdc, 0x29, 0x1f, 0x44 }
};

/* Populate 64 bytes for /chosen/random-seed (Kernel/xnu/osfmk/prng/prng_random.c:56-65,
 * Kernel/xnu/pexpert/gen/pe_gen.c:141-172).  Order: EFI_RNG_PROTOCOL, then
 * RDRAND when CPUID.1:ECX[30] advertises it, then a SplitMix64-mixed RDTSC
 * fallback.  The fallback is NOT entropy under QEMU TCG (the early TSC is the
 * same every boot), so the source used is printed. */
static void fill_random_seed(EFI_BOOT_SERVICES *bs, UINT8 out[XNU_RANDOM_SEED_SIZE])
{
    EFI_RNG_PROTOCOL *rng = 0;

    if (bs != 0 &&
        bs->LocateProtocol(&gRngProtocolGuid, 0, (void **)&rng) == EFI_SUCCESS &&
        rng != 0 &&
        rng->GetRNG(rng, 0, XNU_RANDOM_SEED_SIZE, out) == EFI_SUCCESS) {
        loader_log(LOG_INFO, "random-seed from EFI_RNG_PROTOCOL");
        return;
    }
    fill_random_seed_cpu(out);
}

static void fill_random_seed_cpu(UINT8 out[XNU_RANDOM_SEED_SIZE])
{
    UINT32 eax = 1, ebx = 0, ecx = 0, edx = 0;
    int have_rdrand;
    UINT64 state;
    UINT32 lo = 0, hi = 0;
    UINTN i;
    UINT8 nonzero = 0;

    __asm__ volatile("cpuid"
                     : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
    have_rdrand = (ecx & (1u << 30)) != 0;

    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    state = (((UINT64)hi << 32) | lo) ^ 0xA5A55A5AF0F00F0FULL;

    for (i = 0; i < XNU_RANDOM_SEED_SIZE / sizeof(UINT64); i++) {
        UINT64 v = 0;
        UINT8 ok = 0;
        if (have_rdrand) {
            UINTN tries;
            for (tries = 0; tries < 16 && !ok; tries++) {
                /* rdrand %rax */
                __asm__ volatile(".byte 0x48, 0x0f, 0xc7, 0xf0; setc %1"
                                 : "=a"(v), "=qm"(ok)
                                 :
                                 : "cc");
            }
        }
        if (!ok) {
            __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
            state ^= ((UINT64)hi << 32) | lo;
            state += 0x9E3779B97F4A7C15ULL;
            v = state;
            v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
            v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
            v ^= (v >> 31);
        }
        ((UINT64 *)(void *)out)[i] = v;
    }

    for (i = 0; i < XNU_RANDOM_SEED_SIZE; i++) {
        nonzero |= out[i];
    }
    if (have_rdrand) {
        loader_log(LOG_INFO, "random-seed from RDRAND");
    } else {
        loader_log(LOG_WARN, "random-seed from RDTSC only (no EFI_RNG/RDRAND)");
    }
    if (!nonzero) {
        out[0] = 1;
    }
}

/* ---------------------------------------------------------------------- */
/* EFI GOP framebuffer -> boot_args.Video (D14)                             */
/* ---------------------------------------------------------------------- */

/* Handoff progress marks for machines without a UART.  After
 * ExitBootServices the firmware console is gone (D2), so a hang between the
 * last loader line and the kernel's first console text is otherwise
 * invisible.  The loader still runs on the firmware's identity-mapped page
 * tables until the kernel loads its own CR3 (start.s L_pstart_common), so
 * plain stores to the GOP framebuffer are valid here.  Colours are chosen to
 * read the same in RGB and BGR pixel order: green, white, magenta. */
static UINT64 gFbBase = 0;
static UINT32 gFbPitchPx = 0, gFbWidth = 0, gFbHeight = 0;
static eden_splash_t gBootSplash;
static int gBootSplashEnabled = 0;
static int gBootDebugMode = 0;

/* Slot n is a 48x32 block on the bottom edge, 64 px apart. */
static void fb_mark(UINT32 slot, UINT32 color)
{
    volatile UINT32 *fb = (volatile UINT32 *)(UINTN)gFbBase;
    UINT32 x0 = 16 + slot * 64, y0, x, y;

    if (gBootSplash.active) {
        return;
    }

    if (!gFbBase || gFbHeight < 64 || x0 + 48 > gFbWidth) {
        return;
    }
    y0 = gFbHeight - 48;
    for (y = y0; y < y0 + 32; y++) {
        for (x = x0; x < x0 + 48; x++) {
            fb[(UINTN)y * gFbPitchPx + x] = color;
        }
    }
}
/* Minimal, self-contained subset of EFI_GRAPHICS_OUTPUT_PROTOCOL (UEFI 2.x).
 * Only QueryMode/SetMode/Blt and Mode are needed; Blt is never called, so a
 * generic function pointer keeps the layout correct without the BLT types. */
typedef struct EFI_GRAPHICS_OUTPUT_PROTOCOL EFI_GRAPHICS_OUTPUT_PROTOCOL;
typedef enum {
    PixelRedGreenBlueReserved8BitPerColor,
    PixelBlueGreenRedReserved8BitPerColor,
    PixelBitMask,
    PixelBltOnly,
    PixelFormatMax
} EFI_GRAPHICS_PIXEL_FORMAT;
typedef struct {
    UINT32 RedMask, GreenMask, BlueMask, ReservedMask;
} EFI_PIXEL_BITMASK;
typedef struct {
    UINT32 Version;
    UINT32 HorizontalResolution;
    UINT32 VerticalResolution;
    EFI_GRAPHICS_PIXEL_FORMAT PixelFormat;
    EFI_PIXEL_BITMASK PixelInformation;
    UINT32 PixelsPerScanLine;
} EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;
typedef struct {
    UINT32 MaxMode;
    UINT32 Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info;
    UINTN SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    UINTN FrameBufferSize;
} EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;
struct EFI_GRAPHICS_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *QueryMode)(EFI_GRAPHICS_OUTPUT_PROTOCOL *This,
                                   UINT32 ModeNumber, UINTN *SizeOfInfo,
                                   EFI_GRAPHICS_OUTPUT_MODE_INFORMATION **Info);
    EFI_STATUS (EFIAPI *SetMode)(EFI_GRAPHICS_OUTPUT_PROTOCOL *This,
                                 UINT32 ModeNumber);
    EFI_STATUS (EFIAPI *Blt)(void);   /* unused; placeholder for layout */
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *Mode;
};
typedef struct {
    UINT32 SizeOfEdid;
    UINT8 *Edid;
} EFI_EDID_PROTOCOL;

static EFI_GUID gGopProtocolGuid = {
    0x9042a9de, 0x23dc, 0x4a38, { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a }
};
static EFI_GUID gEdidActiveGuid = EDENBOOT_EDID_ACTIVE_GUID_INIT;
static EFI_GUID gEdidDiscoveredGuid = EDENBOOT_EDID_DISCOVERED_GUID_INIT;
static EFI_GRAPHICS_OUTPUT_PROTOCOL *gGopProto = 0;

/* Fill boot_args.Video from EFI GOP with UEFI 2.10 QueryMode/SetMode and
 * optional EDID 1.x preferred resolution selection.  Populates gDisplayInfo
 * for /chosen/eden-display.  If GOP is missing or PixelBltOnly, leave Video
 * zeroed so the old no-framebuffer behavior stands. */
static void fill_video_from_gop(EFI_BOOT_SERVICES *bs, Boot_Video *video)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = 0;
    EFI_HANDLE gop_handle = 0;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info;
    EFI_PHYSICAL_ADDRESS base;
    UINTN fb_size;
    UINT32 width, height, pitch;
    UINT32 edid_w = 0, edid_h = 0;
    int has_edid = 0;

    if (bs != 0) {
        EFI_HANDLE *hv = 0;
        UINTN nh = 0, i;

        if (!EFI_ERROR(bs->LocateHandleBuffer(2 /* ByProtocol */,
                &gGopProtocolGuid, 0, &nh, &hv)) && hv != 0) {
            for (i = 0; i < nh; i++) {
                EFI_GRAPHICS_OUTPUT_PROTOCOL *g = 0;

                if (EFI_ERROR(bs->HandleProtocol(hv[i], &gGopProtocolGuid,
                                                 (void **)&g)) ||
                    g == 0 || g->Mode == 0 || g->Mode->Info == 0)
                    continue;
                if (g->Mode->FrameBufferBase != 0 &&
                    g->Mode->Info->PixelFormat != PixelBltOnly) {
                    gop = g;
                    gop_handle = hv[i];
                    break;
                }
            }
            bs->FreePool(hv);
        }
    }
    if (gop == 0) {
        loader_log(LOG_WARN, "GOP has no linear framebuffer; boot_args.Video left zeroed");
        return;
    }

    /* Probe EDID (Active first, then Discovered) on the GOP handle. */
    if (bs != 0 && gop_handle != 0) {
        EFI_EDID_PROTOCOL *edid = 0;
        if (EFI_ERROR(bs->HandleProtocol(gop_handle, &gEdidActiveGuid, (void **)&edid)) ||
            !edid || !edid->Edid || edid->SizeOfEdid < 128) {
            edid = 0;
            if (EFI_ERROR(bs->HandleProtocol(gop_handle, &gEdidDiscoveredGuid, (void **)&edid)) ||
                !edid || !edid->Edid || edid->SizeOfEdid < 128) {
                edid = 0;
            }
        }
        if (edid && edenboot_parse_edid_preferred(edid->Edid, edid->SizeOfEdid,
                                                  &edid_w, &edid_h)) {
            UINT32 copy_len = edid->SizeOfEdid > sizeof(gDisplayInfo.edid) ?
                              (UINT32)sizeof(gDisplayInfo.edid) : edid->SizeOfEdid;
            has_edid = 1;
            gDisplayInfo.edid_len = copy_len;
            bs->CopyMem(gDisplayInfo.edid, edid->Edid, copy_len);
            loader_log(LOG_INFO, "EDID preferred mode %ux%u",
                       (unsigned)edid_w, (unsigned)edid_h);
        }
    }

    /* Enumerate GOP modes via QueryMode and select highest-scoring linear mode
     * (preferring EDID native resolution when available). */
    if (gop->QueryMode && gop->SetMode && gop->Mode->MaxMode > 1 && gop->Mode->MaxMode <= 256) {
        UINT32 best_mode = gop->Mode->Mode;
        UINT64 best_score = 0;
        UINT32 m;

        if (gop->Mode->Info) {
            best_score = edenboot_score_gop_mode(
                gop->Mode->Info->HorizontalResolution,
                gop->Mode->Info->VerticalResolution,
                (eb_u32)gop->Mode->Info->PixelFormat,
                gop->Mode->Info->PixelInformation.RedMask,
                gop->Mode->Info->PixelInformation.GreenMask,
                gop->Mode->Info->PixelInformation.BlueMask,
                edid_w, edid_h, 1);
        }
        for (m = 0; m < gop->Mode->MaxMode; m++) {
            EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *mi = 0;
            UINTN mi_sz = 0;
            if (!EFI_ERROR(gop->QueryMode(gop, m, &mi_sz, &mi)) && mi != 0) {
                UINT64 sc = edenboot_score_gop_mode(
                    mi->HorizontalResolution, mi->VerticalResolution,
                    (eb_u32)mi->PixelFormat,
                    mi->PixelInformation.RedMask,
                    mi->PixelInformation.GreenMask,
                    mi->PixelInformation.BlueMask,
                    edid_w, edid_h, (m == gop->Mode->Mode) ? 1 : 0);
                if (sc > best_score) {
                    best_score = sc;
                    best_mode = m;
                }
                bs->FreePool(mi);
            }
        }
        if (best_mode != gop->Mode->Mode) {
            EFI_STATUS sm = gop->SetMode(gop, best_mode);
            if (!EFI_ERROR(sm)) {
                loader_log(LOG_INFO, "GOP SetMode(%u) -> %ux%u",
                           (unsigned)best_mode,
                           (unsigned)gop->Mode->Info->HorizontalResolution,
                           (unsigned)gop->Mode->Info->VerticalResolution);
            }
        }
    }

    info = gop->Mode->Info;
    base = gop->Mode->FrameBufferBase;
    fb_size = gop->Mode->FrameBufferSize;
    width = info->HorizontalResolution;
    height = info->VerticalResolution;
    pitch = info->PixelsPerScanLine;

    if (width == 0 || height == 0 || pitch == 0) {
        loader_log(LOG_WARN, "GOP mode is empty; boot_args.Video left zeroed");
        return;
    }

    /* Populate /chosen/eden-display metadata. */
    gDisplayInfo.valid = 1;
    gDisplayInfo.fb_base = (UINT64)base;
    gDisplayInfo.fb_size = (UINT64)fb_size;
    gDisplayInfo.width = width;
    gDisplayInfo.height = height;
    gDisplayInfo.pitch = pitch;
    gDisplayInfo.row_bytes = pitch * 4;
    gDisplayInfo.bpp = 32;
    gDisplayInfo.pixel_format = (UINT32)info->PixelFormat;
    edenboot_fill_pixel_format(&gDisplayInfo, (UINT32)info->PixelFormat,
                               info->PixelInformation.RedMask,
                               info->PixelInformation.GreenMask,
                               info->PixelInformation.BlueMask,
                               info->PixelInformation.ReservedMask);
    if (has_edid) {
        gDisplayInfo.edid_pref_w = edid_w;
        gDisplayInfo.edid_pref_h = edid_h;
    }

    /* XNU expects a 32-bpp RGBX linear framebuffer (v_depth=32,
     * v_rowBytes = pixels-per-scanline * 4). */
    video->v_display  = GRAPHICS_MODE;
    video->v_baseAddr = (UINT64)base;
    video->v_rowBytes = pitch * 4;
    video->v_width    = width;
    video->v_height   = height;
    video->v_depth    = 32;
    video->v_rotate   = 0;
    gFbBase = (UINT64)base;
    gFbPitchPx = pitch;
    gFbWidth = width;
    gFbHeight = height;
    gGopProto = gop;

    loader_log(LOG_INFO, "GOP framebuffer base=0x%016llx size=%llu geometry=%ux%u pitch=%u fmt=%u",
               (UINT64)base, (UINT64)fb_size, (unsigned)width, (unsigned)height,
               (unsigned)pitch, (unsigned)info->PixelFormat);
}

static int ranges_overlap(UINT64 a0, UINT64 alen, UINT64 b0, UINT64 blen)
{
    return (a0 < b0 + blen) && (b0 < a0 + alen);
}

static int guid_eq(const EFI_GUID *a, const EFI_GUID *b)
{
    UINTN i;
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 || a->Data3 != b->Data3) {
        return 0;
    }
    for (i = 0; i < 8; i++) {
        if (a->Data4[i] != b->Data4[i]) {
            return 0;
        }
    }
    return 1;
}

/* Locate ACPI RSDP in EFI_SYSTEM_TABLE.ConfigurationTable, preferring
 * EFI_ACPI_20_TABLE_GUID so ACPIPlatformExpert::parseACPI()
 * (Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp:259) sees a non-zero
 * rsdp->xsdtAddress. */
static UINT64 find_acpi_rsdp(EFI_SYSTEM_TABLE *st)
{
    static const EFI_GUID acpi20_guid = EFI_ACPI_20_TABLE_GUID;
    static const EFI_GUID acpi10_guid = EFI_ACPI_TABLE_GUID;
    const EFI_CONFIGURATION_TABLE *ct;
    UINT64 fallback = 0;
    UINTN i;

    if (!st || !st->ConfigurationTable || !st->NumberOfTableEntries) {
        return 0;
    }
    ct = (const EFI_CONFIGURATION_TABLE *)st->ConfigurationTable;
    for (i = 0; i < st->NumberOfTableEntries; i++) {
        if (guid_eq(&ct[i].VendorGuid, &acpi20_guid) && ct[i].VendorTable) {
            return (UINT64)(UINTN)ct[i].VendorTable;
        }
        if (!fallback && guid_eq(&ct[i].VendorGuid, &acpi10_guid) &&
            ct[i].VendorTable) {
            fallback = (UINT64)(UINTN)ct[i].VendorTable;
        }
    }
    return fallback;
}

/* EFI configuration-table GUID as the canonical lowercase text name of the
 * DT child node. */
static void format_guid_name(char out[37], const EFI_GUID *g)
{
    static const char hex[] = "0123456789abcdef";
    const UINT8 *b = (const UINT8 *)g;
    UINTN i = 0, j;
    for (j = 0; j < 4; j++) { out[i++] = hex[b[j] >> 4]; out[i++] = hex[b[j] & 15]; }
    out[i++] = '-';
    for (j = 4; j < 6; j++) { out[i++] = hex[b[j] >> 4]; out[i++] = hex[b[j] & 15]; }
    out[i++] = '-';
    for (j = 6; j < 8; j++) { out[i++] = hex[b[j] >> 4]; out[i++] = hex[b[j] & 15]; }
    out[i++] = '-';
    for (j = 8; j < 10; j++) { out[i++] = hex[b[j] >> 4]; out[i++] = hex[b[j] & 15]; }
    out[i++] = '-';
    for (j = 10; j < 16; j++) { out[i++] = hex[b[j] >> 4]; out[i++] = hex[b[j] & 15]; }
    out[i] = 0;
}

/* Format an on-disk GPT unique partition GUID (EFI mixed-endian fields) as
 * the uppercase UUID string IOGUIDPartitionScheme.cpp publishes as the
 * IOMedia "UUID" property (uuid_unparse defaults to upper case). */
static void format_gpt_guid_upper(const UINT8 *g, char out[37])
{
    static const char hex[] = "0123456789ABCDEF";
    UINTN i = 0;
    int b;

    for (b = 3; b >= 0; b--) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i++] = '-';
    out[i++] = hex[g[5] >> 4];
    out[i++] = hex[g[5] & 15];
    out[i++] = hex[g[4] >> 4];
    out[i++] = hex[g[4] & 15];
    out[i++] = '-';
    out[i++] = hex[g[7] >> 4];
    out[i++] = hex[g[7] & 15];
    out[i++] = hex[g[6] >> 4];
    out[i++] = hex[g[6] & 15];
    out[i++] = '-';
    out[i++] = hex[g[8] >> 4];
    out[i++] = hex[g[8] & 15];
    out[i++] = hex[g[9] >> 4];
    out[i++] = hex[g[9] & 15];
    out[i++] = '-';
    for (b = 10; b < 16; b++) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i] = 0;
}

static UINTN dp_size_until_end(EFI_DEVICE_PATH_HEADER *dp)
{
    EFI_DEVICE_PATH_HEADER *n = dp;
    UINTN len = 0;

    if (!n) {
        return 0;
    }
    while (!(n->Type == 0x7F && n->SubType == 0xFF)) {
        UINTN nlen = (UINTN)n->Length;
        if (nlen < 4) {
            break;
        }
        len += nlen;
        n = (EFI_DEVICE_PATH_HEADER *)((UINT8 *)n + nlen);
    }
    return len;
}

/* True when cand handle's device path is a proper prefix of the boot volume's
 * device path, i.e. cand is the whole disk holding the ESP we loaded from. */
static int dp_is_parent_disk(EFI_BOOT_SERVICES *bs, EFI_DEVICE_PATH_HEADER *boot_dp,
                             EFI_HANDLE cand)
{
    static EFI_GUID dp_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
    EFI_DEVICE_PATH_HEADER *cand_dp = 0;
    UINTN boot_len = dp_size_until_end(boot_dp);
    UINTN cand_len;

    if (EFI_ERROR(bs->HandleProtocol(cand, &dp_guid, (void **)&cand_dp)) ||
        !cand_dp) {
        return 0;
    }
    cand_len = dp_size_until_end(cand_dp);
    if (cand_len == 0 || cand_len >= boot_len) {
        return 0;
    }
    for (UINTN i = 0; i < cand_len; i++) {
        if (((UINT8 *)cand_dp)[i] != ((UINT8 *)boot_dp)[i]) {
            return 0;
        }
    }
    return 1;
}

static UINT32 rd32le(const UINT8 *p)
{
    return (UINT32)p[0] | ((UINT32)p[1] << 8) |
           ((UINT32)p[2] << 16) | ((UINT32)p[3] << 24);
}

static UINT64 rd64le(const UINT8 *p)
{
    return (UINT64)rd32le(p) | ((UINT64)rd32le(p + 4) << 32);
}

static int mem_eq(const void *a, const void *b, UINTN n)
{
    const UINT8 *pa = (const UINT8 *)a;
    const UINT8 *pb = (const UINT8 *)b;
    for (UINTN i = 0; i < n; i++) {
        if (pa[i] != pb[i]) {
            return 0;
        }
    }
    return 1;
}

typedef enum {
    ROOT_SELECT_REFUSE = 0,
    ROOT_SELECT_UUID = 1,
    ROOT_SELECT_MBR = 2
} root_select_t;

static int root_read_block(EFI_BLOCK_IO_PROTOCOL *bio, UINT64 lba, UINT8 *buf)
{
    return !EFI_ERROR(bio->ReadBlocks(bio, bio->Media->MediaId, lba,
                                      (UINTN)bio->Media->BlockSize, buf));
}

/* GPT partition names are 36 UTF-16LE units at offset 56 of the entry. */
static int gpt_name_is(const UINT8 *ent, const char *name)
{
    for (UINTN j = 0;; j++) {
        UINT8 want = (UINT8)name[j];
        if (ent[56 + j * 2 + 1] != 0 || ent[56 + j * 2] != want) {
            return 0;
        }
        if (want == 0) {
            return 1;
        }
    }
}

/* Find the Apple_HFS GPT partition named EDENROOT on the disk we booted
 * from and return its unique GPT partition UUID.  The kernel's
 * AppleFileSystemDriver publishes that IOMedia as boot-uuid-media when
 * /chosen/boot-uuid names this UUID, so the root is selected by a stable
 * identifier and never as "the first HFS disk found".
 *
 * ROOT_SELECT_MBR is the only non-UUID success result: the boot disk was
 * read successfully and has a real (non-protective) MBR.  Every other error
 * must refuse handoff instead of leaving /chosen/boot-uuid unset, which would
 * let the kernel pick any Apple_HFS disk including an internal one. */
static root_select_t find_root_partition_uuid(EFI_BOOT_SERVICES *bs,
                                              EFI_HANDLE dev_handle,
                                              char out[37])
{
    static EFI_GUID dp_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
    static EFI_GUID block_io_guid = EFI_BLOCK_IO_PROTOCOL_GUID;
    static const UINT8 apple_hfs_guid[16] = {
        0x00,0x53,0x46,0x48,0x00,0x00,0xAA,0x11,
        0xAA,0x11,0x00,0x30,0x65,0x43,0xEC,0xAC
    };
    EFI_DEVICE_PATH_HEADER *boot_dp = 0;
    EFI_HANDLE *handles = 0;
    EFI_BLOCK_IO_PROTOCOL *bio = 0;
    UINTN count = 0;
    UINTN alloc_align = 1;
    UINT32 block_size = 0;
    void *raw = 0;
    UINT8 *block = 0;
    int matched_parent = 0;
    root_select_t result = ROOT_SELECT_REFUSE;

    out[0] = 0;
    if (!dev_handle ||
        EFI_ERROR(bs->HandleProtocol(dev_handle, &dp_guid, (void **)&boot_dp)) ||
        !boot_dp) {
        loader_log(LOG_ERROR, "root: boot device path missing; refusing to fall back to another disk");
        goto done;
    }
    if (EFI_ERROR(bs->LocateHandleBuffer(2 /* ByProtocol */, &block_io_guid, 0,
                                         &count, &handles)) ||
        !handles || count == 0) {
        loader_log(LOG_ERROR, "root: cannot enumerate block devices; refusing to fall back to another disk");
        goto done;
    }
    for (UINTN h = 0; h < count; h++) {
        if (!dp_is_parent_disk(bs, boot_dp, handles[h])) {
            continue;
        }
        if (matched_parent) {
            loader_log(LOG_ERROR, "root: multiple whole-disk candidates for boot disk; refusing to fall back to another disk");
            goto done;
        }
        if (EFI_ERROR(bs->HandleProtocol(handles[h], &block_io_guid,
                                         (void **)&bio)) ||
            !bio || !bio->Media || bio->Media->LogicalPartition) {
            loader_log(LOG_ERROR, "root: boot disk has no usable whole-disk Block I/O protocol; refusing to fall back to another disk");
            goto done;
        }
        matched_parent = 1;
    }
    if (!matched_parent || !bio) {
        loader_log(LOG_ERROR, "root: boot disk not found among block devices; refusing to fall back to another disk");
        goto done;
    }
    block_size = bio->Media->BlockSize;
    if (block_size < 512 || block_size > 65536u) {
        loader_log(LOG_ERROR, "root: unsupported boot disk block size %u; refusing to fall back to another disk",
                   (unsigned)block_size);
        goto done;
    }
    if (bio->Media->IoAlign) {
        if ((bio->Media->IoAlign & (bio->Media->IoAlign - 1u)) != 0) {
            loader_log(LOG_ERROR, "root: invalid boot disk I/O alignment %u; refusing to fall back to another disk",
                       (unsigned)bio->Media->IoAlign);
            goto done;
        }
        alloc_align = (UINTN)bio->Media->IoAlign;
    }
    {
        UINTN total = (UINTN)block_size + alloc_align;
        if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, total, &raw)) || !raw) {
            loader_log(LOG_ERROR, "root: cannot allocate boot disk read buffer; refusing to fall back to another disk");
            raw = 0;
            goto done;
        }
        block = (UINT8 *)(((UINTN)raw + alloc_align - 1) &
                          ~(alloc_align - 1));
    }

    if (!root_read_block(bio, 1, block)) {
        loader_log(LOG_ERROR, "root: cannot read GPT header from boot disk; refusing to fall back to another disk");
        goto done;
    }
    if (mem_eq(block, "EFI PART", 8)) {
        UINT64 entries_lba = rd64le(block + 72);
        UINT32 entry_count = rd32le(block + 80);
        UINT32 entry_size = rd32le(block + 84);
        UINT64 total_bytes;
        UINT64 total_blocks;
        UINT64 cached_lba = ~(UINT64)0;

        if (rd32le(block + 12) < 92 || entry_size < 128 ||
            entry_size > 512 || entry_size > block_size ||
            entry_count == 0 || entry_count > 128) {
            loader_log(LOG_ERROR, "root: invalid GPT header on boot disk; refusing to fall back to another disk");
            goto done;
        }
        total_bytes = (UINT64)entry_count * entry_size;
        total_blocks = (total_bytes + block_size - 1) / block_size;
        if (entries_lba == 0 || entries_lba > bio->Media->LastBlock ||
            total_blocks > bio->Media->LastBlock - entries_lba + 1) {
            loader_log(LOG_ERROR, "root: GPT partition table outside boot disk; refusing to fall back to another disk");
            goto done;
        }
        for (UINT32 idx = 0; idx < entry_count; idx++) {
            UINT64 ent_byte = (UINT64)idx * entry_size;
            UINT64 lba = entries_lba + ent_byte / block_size;
            UINTN off = (UINTN)(ent_byte % block_size);
            UINT8 ent_copy[512];
            UINT8 *ent;

            if (off + entry_size <= block_size) {
                if (cached_lba != lba) {
                    if (!root_read_block(bio, lba, block)) {
                        loader_log(LOG_ERROR, "root: cannot read GPT partition entries from boot disk; refusing to fall back to another disk");
                        goto done;
                    }
                    cached_lba = lba;
                }
                ent = block + off;
            } else {
                UINTN first = (UINTN)block_size - off;
                if (cached_lba != lba) {
                    if (!root_read_block(bio, lba, block)) {
                        loader_log(LOG_ERROR, "root: cannot read GPT partition entries from boot disk; refusing to fall back to another disk");
                        goto done;
                    }
                    cached_lba = lba;
                }
                for (UINTN k = 0; k < first; k++) {
                    ent_copy[k] = block[off + k];
                }
                if (!root_read_block(bio, lba + 1, block)) {
                    loader_log(LOG_ERROR, "root: cannot read GPT partition entries from boot disk; refusing to fall back to another disk");
                    goto done;
                }
                cached_lba = lba + 1;
                for (UINTN k = first; k < entry_size; k++) {
                    ent_copy[k] = block[k - first];
                }
                ent = ent_copy;
            }
            if (!mem_eq(ent, apple_hfs_guid, 16)) {
                continue;
            }
            const char *found_name =
                gpt_name_is(ent, ROOT_PART_NAME) ? ROOT_PART_NAME :
                gpt_name_is(ent, ROOT_PART_NAME_OLD) ? ROOT_PART_NAME_OLD : 0;
            if (!found_name) {
                continue;
            }
            {
                UINT8 zero[16];
                bs->SetMem(zero, sizeof(zero), 0);
                if (mem_eq(ent + 16, zero, 16)) {
                    continue;
                }
            }
            format_gpt_guid_upper(ent + 16, out);
            loader_log(LOG_INFO, "root: boot-uuid %s (%s GPT partition at LBA %llu)",
                       out, found_name, rd64le(ent + 32));
            result = ROOT_SELECT_UUID;
            goto done;
        }
        loader_log(LOG_ERROR, "root: no Apple_HFS partition named %s on the boot disk; refusing to fall back to another disk", ROOT_PART_NAME);
        goto done;
    }

    if (!root_read_block(bio, 0, block)) {
        loader_log(LOG_ERROR, "root: cannot read MBR from boot disk; refusing to fall back to another disk");
        goto done;
    }
    if (block[510] != 0x55 || block[511] != 0xAA) {
        loader_log(LOG_ERROR, "root: boot disk is neither GPT nor a valid MBR; refusing to fall back to another disk");
        goto done;
    }
    {
        int has_partition = 0;
        for (UINTN p = 0; p < 4; p++) {
            UINT8 ptype = block[446 + p * 16 + 4];
            if (ptype == 0xEE) {
                loader_log(LOG_ERROR, "root: boot disk has a GPT protective MBR without a valid GPT; refusing to fall back to another disk");
                goto done;
            }
            if (ptype != 0) {
                has_partition = 1;
            }
        }
        if (!has_partition) {
            loader_log(LOG_ERROR, "root: boot disk MBR has no partitions; refusing to fall back to another disk");
            goto done;
        }
    }
    loader_log(LOG_INFO, "root: legacy MBR boot disk (no boot-uuid; using Apple_HFS fallback)");
    result = ROOT_SELECT_MBR;

done:
    if (raw) {
        bs->FreePool(raw);
    }
    if (handles) {
        bs->FreePool(handles);
    }
    return result;
}

static void format_driver_prop_name(char out[16], UINT32 phys)
{
    static const char hex[] = "0123456789ABCDEF";
    int i;
    out[0] = 'D'; out[1] = 'r'; out[2] = 'i'; out[3] = 'v';
    out[4] = 'e'; out[5] = 'r'; out[6] = '-';
    for (i = 7; i >= 0; i--) {
        out[7 + i] = hex[phys & 0xFu];
        phys >>= 4;
    }
    out[15] = 0;
}

/* Allocate the 256 KiB staging buffer in high EfiLoaderData and choose a
 * reclaimable contiguous physical destination immediately above the kernel's
 * Mach-O span for both the 256 KiB boot-data window and all staged kexts. */
static int stage_boot_data_window(EFI_BOOT_SERVICES *bs, UINT64 kphys_base,
                                  UINT64 kphys_size)
{
    EFI_PHYSICAL_ADDRESS stage_phys = KERNEL_PAYLOAD_MAX_ADDR;
    UINTN stage_pages = (UINTN)(XNU_BOOT_DATA_SIZE >> EFI_PAGE_SHIFT);
    UINTN mapsize = 0, descsize = 0, key = 0;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    UINT64 cand = (kphys_base + kphys_size + (EFI_PAGE_SIZE - 1)) &
                  ~(UINT64)(EFI_PAGE_SIZE - 1);
    UINT64 payload_base = (UINT64)(UINTN)gKernelPayload;
    UINT64 total_window = XNU_BOOT_DATA_SIZE;
    UINTN i;

    for (i = 0; i < gStagedKextCount; i++) {
        total_window += gStagedKexts[i].blob_size;
    }
    total_window += gRamdiskSize;        /* page multiple (stage_ramdisk) */
    total_window += XNU_EARLY_ALLOC_SIZE;

    if (EFI_ERROR(bs->AllocatePages(AllocateMaxAddress, EfiLoaderData,
                                    stage_pages, &stage_phys))) {
        loader_log(LOG_ERROR, "cannot stage boot-data buffer");
        return 0;
    }
    if (ranges_overlap((UINT64)stage_phys, XNU_BOOT_DATA_SIZE,
                       kphys_base, kphys_size)) {
        bs->FreePages(stage_phys, stage_pages);
        loader_log(LOG_ERROR, "boot-data stage overlaps kernel span");
        return 0;
    }
    bs->SetMem((void *)(UINTN)stage_phys, (UINTN)XNU_BOOT_DATA_SIZE, 0);

    bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 2 * descsize;
    if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map)) ||
        EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
        if (map) { bs->FreePool(map); }
        bs->FreePages(stage_phys, stage_pages);
        loader_log(LOG_ERROR, "cannot inspect memory map for boot-data placement");
        return 0;
    }

    /* The window is written with plain stores after ExitBootServices, while
     * the CPU still runs on the firmware's page tables, GDT and IDT, which
     * live in EfiBootServicesData/Code (UEFI 2.x, ExitBootServices: boot
     * services memory becomes the OS's, but nothing moves the structures in
     * use).  Pass 0 accepts only EfiConventionalMemory and reserves the
     * window with AllocatePages(AllocateAddress) before ExitBootServices, so
     * no allocation can land in it later.  Pass 1 is the previous rule
     * (boot-services and loader memory reclaimed), kept only as a fallback
     * and logged. */
    {
    UINT64 cand0 = cand;
    int pass;
    for (pass = 0; pass < 2; pass++) {
    cand = cand0;
    while (cand + total_window <= XNU_BOOT_DATA_MAX_END) {
        UINT64 next_cand = 0;
        UINT64 pa, win_end;
        int ok = 1;
        int bumped = 0;

        if (ranges_overlap(cand, total_window,
                           (UINT64)stage_phys, XNU_BOOT_DATA_SIZE)) {
            cand = ((UINT64)stage_phys + XNU_BOOT_DATA_SIZE +
                    (EFI_PAGE_SIZE - 1)) & ~(UINT64)(EFI_PAGE_SIZE - 1);
            continue;
        }
        if (gKernelPayloadSize &&
            ranges_overlap(cand, total_window,
                           payload_base, (UINT64)gKernelPayloadSize)) {
            cand = (payload_base + (UINT64)gKernelPayloadSize +
                    (EFI_PAGE_SIZE - 1)) & ~(UINT64)(EFI_PAGE_SIZE - 1);
            continue;
        }
        if (gBootStackBase &&
            ranges_overlap(cand, total_window,
                           gBootStackBase, BOOTKSTACK_SIZE)) {
            cand = (gBootStackBase + BOOTKSTACK_SIZE +
                    (EFI_PAGE_SIZE - 1)) & ~(UINT64)(EFI_PAGE_SIZE - 1);
            continue;
        }
        if (gRamdiskStage &&
            ranges_overlap(cand, total_window, (UINT64)(UINTN)gRamdiskStage,
                           gRamdiskSize)) {
            cand = ((UINT64)(UINTN)gRamdiskStage + gRamdiskSize +
                    (EFI_PAGE_SIZE - 1)) & ~(UINT64)(EFI_PAGE_SIZE - 1);
            continue;
        }
        if (gLoaderImageSize &&
            ranges_overlap(cand, total_window,
                           gLoaderImageBase, gLoaderImageSize)) {
            cand = (gLoaderImageBase + gLoaderImageSize +
                    (EFI_PAGE_SIZE - 1)) & ~(UINT64)(EFI_PAGE_SIZE - 1);
            continue;
        }
        for (i = 0; i < gStagedKextCount; i++) {
            UINT64 ks = (UINT64)(UINTN)gStagedKexts[i].stage;
            UINT64 kl = gStagedKexts[i].blob_size;
            if (ranges_overlap(cand, total_window, ks, kl)) {
                cand = (ks + kl + (EFI_PAGE_SIZE - 1)) &
                       ~(UINT64)(EFI_PAGE_SIZE - 1);
                bumped = 1;
                break;
            }
        }
        if (bumped) {
            continue;
        }

        pa = cand;
        win_end = cand + total_window;
        while (pa < win_end) {
            UINTN off;
            int covered = 0;

            for (off = 0; off < mapsize; off += descsize) {
                EFI_MEMORY_DESCRIPTOR *d =
                    (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
                UINT64 dend = d->PhysicalStart +
                              d->NumberOfPages * EFI_PAGE_SIZE;
                if (pa >= d->PhysicalStart && pa < dend) {
                    if ((d->Attribute & EFI_MEMORY_RUNTIME) == 0 &&
                        (d->Type == EfiConventionalMemory ||
                         (pass == 1 &&
                          (d->Type == EfiBootServicesCode ||
                           d->Type == EfiBootServicesData ||
                           d->Type == EfiLoaderCode ||
                           d->Type == EfiLoaderData)))) {
                        pa = (dend < win_end) ? dend : win_end;
                        covered = 1;
                    } else {
                        next_cand = (dend + (EFI_PAGE_SIZE - 1)) &
                                    ~(UINT64)(EFI_PAGE_SIZE - 1);
                    }
                    break;
                }
            }
            if (!covered) {
                ok = 0;
                if (next_cand <= cand) {
                    next_cand = pa + EFI_PAGE_SIZE;
                }
                break;
            }
        }
        if (ok && pass == 0) {
            EFI_PHYSICAL_ADDRESS r = cand;
            UINTN wpages = (UINTN)((total_window + (EFI_PAGE_SIZE - 1)) >>
                                   EFI_PAGE_SHIFT);
            if (EFI_ERROR(bs->AllocatePages(AllocateAddress, EfiLoaderData,
                                            wpages, &r)) || r != cand) {
                cand += EFI_PAGE_SIZE;
                continue;
            }
            loader_log(LOG_INFO, "boot-data window 0x%016llx-0x%016llx reserved (free RAM only)",
                       (UINT64)cand, (UINT64)(cand + total_window));
        } else if (ok) {
            loader_log(LOG_WARN, "boot-data window 0x%016llx-0x%016llx NOT reserved: "
                       "no free-RAM window below 0x%llx; reclaiming boot-services memory",
                       (UINT64)cand, (UINT64)(cand + total_window),
                       (UINT64)XNU_BOOT_DATA_MAX_END);
        }
        if (ok) {
            UINT64 kcur = cand + XNU_BOOT_DATA_SIZE;
            bs->FreePool(map);
            gBootDataStage = (UINT8 *)(UINTN)stage_phys;
            gBootDataPhys = cand;
            for (i = 0; i < gStagedKextCount; i++) {
                booter_kext_file_info_t *hdr =
                    (booter_kext_file_info_t *)(void *)gStagedKexts[i].stage;
                gStagedKexts[i].dest_phys = kcur;
                hdr->infoDictPhysAddr =
                    (UINT32)(kcur + gStagedKexts[i].plist_off);
                hdr->infoDictLength = gStagedKexts[i].plist_len;
                hdr->executablePhysAddr = gStagedKexts[i].exec_len
                    ? (UINT32)(kcur + gStagedKexts[i].exec_off) : 0u;
                hdr->executableLength = gStagedKexts[i].exec_len;
                hdr->bundlePathPhysAddr =
                    (UINT32)(kcur + gStagedKexts[i].path_off);
                hdr->bundlePathLength = gStagedKexts[i].path_len;
                kcur += gStagedKexts[i].blob_size;
            }
            if (gRamdiskSize) {
                gRamdiskPhys = kcur;
                kcur += gRamdiskSize;
                loader_log(LOG_INFO, "ramdisk: booter region 0x%016llx-0x%016llx",
                           gRamdiskPhys, kcur);
            }
            gPostKernelEnd = kcur;
            return 1;
        }
        cand = next_cand;
    }
    }
    }

    bs->FreePool(map);
    bs->FreePages(stage_phys, stage_pages);
    loader_log(LOG_ERROR, "no reclaimable RAM window above kernel for boot data (%llu MiB)",
               total_window >> 20);
    return 0;
}

static UINT64 find_smbios_table(EFI_SYSTEM_TABLE *st, UINT32 *out_ver)
{
    static const EFI_GUID smbios3_guid = EDENBOOT_SMBIOS3_TABLE_GUID_INIT;
    static const EFI_GUID smbios2_guid = EDENBOOT_SMBIOS_TABLE_GUID_INIT;
    const EFI_CONFIGURATION_TABLE *ct;
    UINT64 fallback = 0;
    UINTN i;

    if (out_ver) {
        *out_ver = 0;
    }
    if (!st || !st->ConfigurationTable || !st->NumberOfTableEntries) {
        return 0;
    }
    ct = (const EFI_CONFIGURATION_TABLE *)st->ConfigurationTable;
    for (i = 0; i < st->NumberOfTableEntries; i++) {
        if (guid_eq(&ct[i].VendorGuid, &smbios3_guid) && ct[i].VendorTable) {
            if (out_ver) *out_ver = 3;
            return (UINT64)(UINTN)ct[i].VendorTable;
        }
        if (!fallback && guid_eq(&ct[i].VendorGuid, &smbios2_guid) && ct[i].VendorTable) {
            fallback = (UINT64)(UINTN)ct[i].VendorTable;
        }
    }
    if (fallback && out_ver) {
        *out_ver = 2;
    }
    return fallback;
}

static int write_esp_plist_x64(EFI_BOOT_SERVICES *bs, EFI_HANDLE dev_handle,
                               const edenboot_state_t *state)
{
    static EFI_GUID sfs_guid = SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_SIMPLE_FILE_SYSTEM *fs = 0;
    EFI_FILE *root = 0, *dir = 0, *f = 0;
    static char xml[EDENBOOT_PLIST_MAX_BYTES];
    eb_usize xml_len;
    UINTN wlen;
    EFI_STATUS stt;

    if (!bs || !dev_handle || !state) return 0;
    xml_len = edenboot_plist_serialize(state, xml, sizeof(xml));
    if (xml_len == 0) return 0;

    if (EFI_ERROR(bs->HandleProtocol(dev_handle, &sfs_guid, (void **)&fs)) || !fs) {
        return 0;
    }
    if (EFI_ERROR(fs->OpenVolume(fs, &root)) || !root) {
        return 0;
    }
    /* Ensure \EFI and \EFI\EDEN exist */
    if (!EFI_ERROR(root->Open(root, &dir, (void *)u"\\EFI",
                              EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                              EFI_FILE_DIRECTORY)) && dir) {
        dir->Close(dir);
        dir = 0;
    }
    if (!EFI_ERROR(root->Open(root, &dir, (void *)u"\\EFI\\EDEN",
                              EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                              EFI_FILE_DIRECTORY)) && dir) {
        dir->Close(dir);
        dir = 0;
    }
    /* Remove existing plist first so shorter writes never leave trailing garbage */
    if (!EFI_ERROR(root->Open(root, &f, (void *)u"\\EFI\\EDEN\\EdenBoot.plist",
                              EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0)) && f) {
        f->Delete(f);
        f = 0;
    }
    stt = root->Open(root, &f, (void *)u"\\EFI\\EDEN\\EdenBoot.plist",
                     EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (EFI_ERROR(stt) || !f) {
        root->Close(root);
        return 0;
    }
    wlen = (UINTN)xml_len;
    stt = f->Write(f, &wlen, xml);
    if (!EFI_ERROR(stt) && f->Flush) {
        f->Flush(f);
    }
    f->Close(f);
    root->Close(root);
    return (!EFI_ERROR(stt) && wlen == (UINTN)xml_len) ? 1 : 0;
}

static void mirror_nvram_state_x64(EFI_SYSTEM_TABLE *st, const edenboot_state_t *state)
{
    static const EFI_GUID eden_guid = EDENBOOT_STATE_GUID_INIT;
    static const CHAR16 var_name[] = u"EdenBootState";
    static char xml[EDENBOOT_PLIST_MAX_BYTES];
    eb_usize xml_len;

    if (!st || !st->RuntimeServices || !st->RuntimeServices->SetVariable || !state) {
        return;
    }
    xml_len = edenboot_plist_serialize(state, xml, sizeof(xml));
    if (xml_len == 0) return;
    (void)st->RuntimeServices->SetVariable(
        var_name, &eden_guid,
        EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
        (UINTN)xml_len, xml);
}

static void run_boot_picker_x64(EFI_SYSTEM_TABLE *st, edenboot_state_t *state,
                                edenboot_decision_t *dec)
{
    EFI_INPUT_KEY key;
    int open_menu = state->boot_menu_once ? 1 : 0;

    if (!st || !st->ConIn || !st->ConIn->ReadKeyStroke) {
        return;
    }
    while (!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
        if (key.ScanCode == 0x17 /* SCAN_ESC */ || key.UnicodeChar == L' ') {
            open_menu = 1;
        }
    }
    if (!open_menu) {
        return;
    }

    say("\n=== EdenBoot Boot Picker ===\n");
    say("  [1] Boot Slot A\n");
    say("  [2] Boot Slot B\n");
    say("  [3] Boot Recovery / Single-User (-s)\n");
    say("  [Enter] Continue default\n");
    say("Select: ");

    for (;;) {
        if (!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            if (key.UnicodeChar == L'1') {
                edenboot_apply_picker_choice(state, 'A', 0, dec);
                state->boot_menu_once = 0;
                dec->dirty = 1;
                say("1 (Slot A)\n");
                break;
            } else if (key.UnicodeChar == L'2') {
                edenboot_apply_picker_choice(state, 'B', 0, dec);
                state->boot_menu_once = 0;
                dec->dirty = 1;
                say("2 (Slot B)\n");
                break;
            } else if (key.UnicodeChar == L'3') {
                edenboot_apply_picker_choice(state, state->active_slot[0] ? state->active_slot[0] : 'A', 1, dec);
                state->boot_menu_once = 0;
                dec->dirty = 1;
                say("3 (Recovery -s)\n");
                break;
            } else if (key.UnicodeChar == L'\r' || key.UnicodeChar == L'\n' ||
                       key.ScanCode == 0x17) {
                state->boot_menu_once = 0;
                dec->dirty = 1;
                say("default\n");
                break;
            }
        }
        if (st->BootServices && st->BootServices->Stall) {
            st->BootServices->Stall(10000);
        }
    }
}

static void strip_verbose_arg(char *cmdline)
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

static void init_boot_splash_and_menu(EFI_BOOT_SERVICES *bs, EFI_SYSTEM_TABLE *st)
{
    Boot_Video early_video;
    EFI_INPUT_KEY key;
    int is_ci = boot_args_file_has("eden_ci_probe=1") || boot_args_file_has("eden_ebs_test=1");
    int opened = 0;
    int step;

    if (!bs || !st || is_ci) {
        if (!gSerial) gMirrorConOut = 1;
        return;
    }

    bs->SetMem(&early_video, sizeof(early_video), 0);
    fill_video_from_gop(bs, &early_video);
    if (!gFbBase || gFbWidth < 320 || gFbHeight < 240) {
        if (!gSerial) gMirrorConOut = 1;
        return;
    }

    /* Silence UEFI console text over the framebuffer; serial + memlog stay active. */
    gMirrorConOut = 0;
    gBootSplashEnabled = 1;
    gBootDebugMode = 0;
    eden_splash_set_gop(&gBootSplash, gGopProto,
                        gGopProto ? (EDEN_GOP_BLT_FN)gGopProto->Blt : 0);
    eden_splash_begin(&gBootSplash, gFbBase, gFbPitchPx, gFbWidth, gFbHeight, 1);

    /* Drain any stale buffered keystrokes before starting the 1-second window. */
    if (st->ConIn && st->ConIn->ReadKeyStroke) {
        while (!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            opened = 1;
        }
    }

    /* 1-second non-blocking boot options window (40 x 25 ms). */
    for (step = 0; !opened && step < 40; step++) {
        if (st->ConIn && st->ConIn->ReadKeyStroke &&
            !EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
            opened = 1;
            break;
        }
        if ((step % 5) == 0) {
            eden_splash_progress(&gBootSplash, (UINT32)(4 + (step * 14) / 40));
        }
        if (bs->Stall) {
            bs->Stall(25000);
        }
    }

    if (!opened) {
        strip_verbose_arg(gBootArgsFile);
        gBootArgsFileLen = ascii_strlen(gBootArgsFile);
        eden_splash_clear_hint(&gBootSplash);
        eden_splash_progress(&gBootSplash, 20);
        return;
    }

    /* Interactive minimal boot options picker. */
    {
        int selected = 0; /* 0 = Normal Boot, 1 = Debug Mode (Verbose) */
        eden_splash_draw_menu(&gBootSplash, selected);
        for (;;) {
            if (st->ConIn && st->ConIn->ReadKeyStroke &&
                !EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn, &key))) {
                if (key.ScanCode == 0x01 /* UP */ || key.ScanCode == 0x02 /* DOWN */ ||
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
                } else if (key.ScanCode == 0x17 /* ESC */) {
                    selected = 0;
                    break;
                }
            }
            if (bs->Stall) {
                bs->Stall(15000);
            }
        }
        gBootDebugMode = selected;
        if (gBootDebugMode) {
            eden_splash_fill_rect(&gBootSplash, 0, 0, gFbWidth, gFbHeight, 0x00);
            gBootSplash.active = 0;
            gMirrorConOut = 1;
            loader_log(LOG_INFO, "Boot Options: Debug Mode (Verbose) selected");
        } else {
            strip_verbose_arg(gBootArgsFile);
            gBootArgsFileLen = ascii_strlen(gBootArgsFile);
            eden_splash_restore_bar(&gBootSplash, 20);
            loader_log(LOG_INFO, "Boot Options: Normal Boot selected");
        }
    }
}

static UINT32 build_device_tree(EFI_BOOT_SERVICES *bs, EFI_SYSTEM_TABLE *st,
                                EFI_HANDLE dev_handle,
                                UINT64 kphys_base, UINT64 kphys_size)
{
    UINT8 *buf, *p;
    UINT8 seed[XNU_RANDOM_SEED_SIZE];
    UINT64 rsdp_phys = find_acpi_rsdp(st);
    UINT32 smbios_ver = 0;
    UINT64 smbios_phys = find_smbios_table(st, &smbios_ver);
    const EFI_CONFIGURATION_TABLE *ct = 0;
    UINTN nct = 0, i;
    if (st && st->ConfigurationTable && st->NumberOfTableEntries) {
        ct = (const EFI_CONFIGURATION_TABLE *)st->ConfigurationTable;
        nct = st->NumberOfTableEntries;
    }

    if (rsdp_phys) {
        loader_log(LOG_INFO, "ACPI RSDP 0x%016llx", rsdp_phys);
    } else {
        loader_log(LOG_WARN, "no ACPI RSDP in EFI ConfigurationTable");
    }
    if (smbios_phys) {
        loader_log(LOG_INFO, "SMBIOS v%u 0x%016llx", (unsigned)smbios_ver, smbios_phys);
    }

    if (!stage_boot_data_window(bs, kphys_base, kphys_size)) {
        return 0;
    }
    {
        char root_uuid[37];
        root_uuid[0] = 0;
        if (boot_args_file_has("rd=md0")) {
            loader_log(LOG_INFO, "root: RAM disk mode (rd=md0), no root partition UUID");
        } else {
            root_select_t root_res = find_root_partition_uuid(bs, dev_handle, root_uuid);
            if (root_res == ROOT_SELECT_UUID) {
                gRootUUID[0] = 1;
                for (UINTN k = 0; k <= 36; k++) {
                    gRootUUID[1 + k] = root_uuid[k];
                }
            } else if (root_res == ROOT_SELECT_MBR) {
                loader_log(LOG_INFO, "root: legacy MBR boot disk allowed (no boot-uuid)");
            } else {
                loader_log(LOG_ERROR, "root: cannot identify a safe root disk; refusing to boot");
                return 0;
            }
        }
    }
    buf = gBootDataStage + XNU_BD_DT_OFF;
    bs->SetMem(buf, (UINTN)XNU_BD_DT_CAP, 0);
    fill_random_seed(bs, seed);
    p = buf;

#define WU32(x) do { *(UINT32 *)p = (x); p += 4; } while (0)
#define WNAME(nm) do {         bs->SetMem(p, 32, 0);         { UINTN _i = 0; while ((nm)[_i] && _i < 31) { p[_i] = (UINT8)(nm)[_i]; _i++; } }         p += 32;     } while (0)
#define WPROP_NAME(nm) do { WNAME(nm); } while (0)
#define WPROP_STR(pname, sval) do {         WNAME(pname);         *(UINT32 *)p = (UINT32)(sizeof(sval)); p += 4;         bs->CopyMem(p, (sval), sizeof(sval));         p += ((sizeof(sval) + 3) & ~3u);     } while (0)
#define WPROP_U64(pname, val) do {         WNAME(pname);         *(UINT32 *)p = 8; p += 4;         *(UINT64 *)p = (val); p += 8;     } while (0)
#define WPROP_U32(pname, val) do {         WNAME(pname);         *(UINT32 *)p = 4; p += 4;         *(UINT32 *)p = (UINT32)(val); p += 4; } while (0)
#define WPROP_BYTES(pname, ptr, len) do {         WNAME(pname);         *(UINT32 *)p = (UINT32)(len); p += 4;         bs->CopyMem(p, (ptr), (len));         p += (((UINTN)(len) + 3u) & ~3u);     } while (0)

    /* root: 2 props (name, compatible="ACPI" for IODeviceTreeSupport.cpp:194
     * and IOACPIFamily/Info.plist:34); 4 children: chosen, efi, ACPI and
     * options (IOPlatformExpert.cpp:1062).  /defaults is deliberately NOT
     * published: its presence makes Apple's IOPMrootDomain require a PM gate
     * that EdenOS's power-management glue does not implement yet
     * (observed panic "RootDomain: not inside PM gate", out/E6-dt). */
    WU32(2); WU32(4);
    WPROP_STR("name", "");
    WPROP_STR("compatible", "ACPI");

    /* chosen: PE_get_random_seed (pexpert/gen/pe_gen.c:147-170) reads
     * /chosen/random-seed and zeroes its bytes in place.  boot-args is the
     * ESP \boot-args string, i.e. this loader's NVRAM boot-args analogue. */
    {
        UINT32 chosen_props = 3u;
        if (smbios_phys) chosen_props++;
        if (rsdp_phys) chosen_props++;
        if (gRootUUID[0]) chosen_props++;
        WU32(chosen_props); WU32(2); /* children: memory-map, eden-display */
        WPROP_STR("name", "chosen");
        WPROP_BYTES("random-seed", seed, sizeof(seed));
        WPROP_BYTES("boot-args", gBootArgsFile, ascii_strlen(gBootArgsFile) + 1u);
        if (gRootUUID[0]) {
            WPROP_BYTES("boot-uuid", gRootUUID + 1, ascii_strlen(gRootUUID + 1) + 1u);
        }
        if (smbios_phys) {
            WPROP_U64("smbios-table", smbios_phys);
        }
        if (rsdp_phys) {
            WPROP_U64("acpi-rsdp", rsdp_phys);
        }
    }
    /* memory-map: KLDBootstrap::readBooterExtensions (libsa/bootstrap.cpp:607)
     * reads "Driver-<hex>" _DeviceTreeBuffer entries here. */
    WU32(1u + (UINT32)gStagedKextCount + (gRamdiskSize ? 1u : 0u)); WU32(0);
    WPROP_STR("name", "memory-map");
    if (gRamdiskSize) {
        /* IOKitBSDInit.cpp:493-497 reads two uintptr_t: base, size. */
        UINT64 rd[2];
        rd[0] = gRamdiskPhys;
        rd[1] = gRamdiskSize;
        WPROP_BYTES("RAMDisk", rd, sizeof(rd));
    }
    for (i = 0; i < gStagedKextCount; i++) {
        char drv_name[16];
        dt_memmap_entry_t dte;
        dte.paddr = (UINT32)gStagedKexts[i].dest_phys;
        dte.length = gStagedKexts[i].blob_size;
        format_driver_prop_name(drv_name, dte.paddr);
        WPROP_BYTES(drv_name, &dte, sizeof(dte));
        if (i == 0) {
            loader_log(LOG_INFO, "E6-DRIVER count=%u first=%s",
                       (unsigned)gStagedKextCount, drv_name);
        }
    }
    /* eden-display: GOP + EDID 1.x metadata for WindowServer / display drivers */
    {
        UINT32 dp = 8u + (gDisplayInfo.edid_len ? 3u : 0u);
        WU32(dp); WU32(0);
        WPROP_STR("name", "eden-display");
        WPROP_U64("framebuffer-base", gDisplayInfo.fb_base);
        WPROP_U64("framebuffer-size", gDisplayInfo.fb_size);
        WPROP_U32("width", gDisplayInfo.width);
        WPROP_U32("height", gDisplayInfo.height);
        WPROP_U32("pixels-per-scanline", gDisplayInfo.pitch);
        WPROP_U32("pixel-format", gDisplayInfo.pixel_format);
        WPROP_U32("bits-per-pixel", gDisplayInfo.bpp);
        if (gDisplayInfo.edid_len) {
            WPROP_U32("edid-pref-width", gDisplayInfo.edid_pref_w);
            WPROP_U32("edid-pref-height", gDisplayInfo.edid_pref_h);
            WPROP_BYTES("edid", gDisplayInfo.edid, gDisplayInfo.edid_len);
        }
    }

    /* efi: boot.efi publishes the firmware identity here.  Vendor is a
     * NUL-terminated UCS-2 string from EFI_SYSTEM_TABLE.FirmwareVendor;
     * revision is the UINT32 FirmwareRevision.  Four children: platform,
     * runtime-services, kernel-compatibility, configuration-table. */
    {
        UINTN vlen = 0;
        void *vendor = (void *)L"";
        if (st && st->FirmwareVendor) {
            vendor = (void *)st->FirmwareVendor;
            while (vlen < 256 && st->FirmwareVendor[vlen]) {
                vlen++;
            }
        }
        WU32(4); WU32(4);
        WPROP_STR("name", "efi");
        WPROP_BYTES("firmware-vendor", vendor, (vlen + 1u) * 2u);
        WPROP_U32("firmware-revision", st ? st->FirmwareRevision : 0u);
        WPROP_STR("firmware-abi", "EFI64");
    }
    /* platform: tsc.c:105,113,234 reads InitialTSC and FSBFrequency as two
     * 64-bit values.  InitialTSC is the register observed at handoff; we do
     * not invent a TSC frequency (XNU 19.6.0 never reads TSCFrequency). */
    WU32(3); WU32(0);
    WPROP_STR("name", "platform");
    WPROP_U64("FSBFrequency", 100000000ULL);
    WPROP_U64("InitialTSC", __rdtsc());
    /* runtime-services: the firmware's own RuntimeServices physical address.
     * This loader does not yet copy the table into conventional memory;
     * publishing the real address is a firmware fact, not a fabricated
     * table. */
    WU32(2); WU32(0);
    WPROP_STR("name", "runtime-services");
    WPROP_U64("table", st ? (UINT64)(UINTN)st->RuntimeServices : 0ULL);
    /* kernel-compatibility: x86_64 marker. */
    WU32(2); WU32(0);
    WPROP_STR("name", "kernel-compatibility");
    WPROP_U32("x86_64", 1);
    /* configuration-table: boot.efi creates one child per EFI config-table
     * entry with a canonical GUID name, "guid" (16 bytes), "table" (8 bytes)
     * and an "alias" for ACPI and SMBIOS entries. */
    WU32(1); WU32((UINT32)nct);
    WPROP_STR("name", "configuration-table");
    for (i = 0; i < nct; i++) {
        char guid_name[37];
        UINT64 table = (UINT64)(UINTN)ct[i].VendorTable;
        int alias = 0;
        static const EFI_GUID acpi20_guid = EFI_ACPI_20_TABLE_GUID;
        static const EFI_GUID acpi10_guid = EFI_ACPI_TABLE_GUID;
        static const EFI_GUID smbios3_guid = EDENBOOT_SMBIOS3_TABLE_GUID_INIT;
        static const EFI_GUID smbios2_guid = EDENBOOT_SMBIOS_TABLE_GUID_INIT;
        format_guid_name(guid_name, &ct[i].VendorGuid);
        if (guid_eq(&ct[i].VendorGuid, &acpi20_guid)) {
            alias = 1;
        } else if (guid_eq(&ct[i].VendorGuid, &acpi10_guid)) {
            alias = 2;
        } else if (guid_eq(&ct[i].VendorGuid, &smbios3_guid)) {
            alias = 3;
        } else if (guid_eq(&ct[i].VendorGuid, &smbios2_guid)) {
            alias = 4;
        }
        WU32(alias ? 4u : 3u); WU32(0);
        WPROP_STR("name", guid_name);
        WPROP_BYTES("guid", (void *)&ct[i].VendorGuid, sizeof(EFI_GUID));
        WPROP_U64("table", table);
        if (alias == 1) {
            WPROP_STR("alias", "ACPI_20");
        } else if (alias == 2) {
            WPROP_STR("alias", "ACPI");
        } else if (alias == 3) {
            WPROP_STR("alias", "SMBIOS3");
        } else if (alias == 4) {
            WPROP_STR("alias", "SMBIOS");
        }
    }
    if (nct) {
        loader_log(LOG_INFO, "E6-CFG count=%u", (unsigned)nct);
    }

    /* ACPI: ACPIPlatformExpert::parseACPI (ACPIPlatformExpert.cpp:227-269)
     * resolves /ACPI in gIODTPlane and reads an 8-byte RSDP physical address. */
    WU32(rsdp_phys ? 2u : 1u); WU32(0);
    WPROP_STR("name", "ACPI");
    if (rsdp_phys) {
        WPROP_U64("RSDP", rsdp_phys);
    }

    /* /options: the NVRAM/platform-uuid fallback node
     * (IOPlatformExpert.cpp:1062,1398).  E5 owns UUID publication. */
    WU32(1); WU32(0);
    WPROP_STR("name", "options");

#undef WU32
#undef WNAME
#undef WPROP_STR
#undef WPROP_U64
#undef WPROP_U32
#undef WPROP_BYTES

    gDTPhys = (UINT32)(gBootDataPhys + XNU_BD_DT_OFF);
    gDTSize = (UINT32)(p - buf);
    return gDTPhys;
}

static UINT32 build_boot_args(EFI_BOOT_SERVICES *bs, EFI_SYSTEM_TABLE *st,
                              UINT64 kphys_base, UINT64 kphys_size)
{
    UINT64 ba_phys = gBootDataPhys + XNU_BD_BA_OFF;

    /* D2: guest-written boot-args probe marker, gated behind eden_ci_probe=1
     * so bare-metal hardware never writes blindly to physical address 0x6000. */
    if (boot_args_file_has("eden_ci_probe=1")) {
        *(volatile UINT64 *)0x6000ULL = ba_phys;
    }

    UINT64 efistub_phys = gBootDataPhys + XNU_BD_EFISTUB_OFF;
    UINT64 map_phys = gBootDataPhys + XNU_BD_MEMMAP_OFF;
    boot_args_t *ba;
    UINTN mapsize = 0, descsize = 0, key = 0;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    UINT64 total_mem = 0;
    UINTN off, ndesc = 0;
    UINT64 rt_min_page = ~0ULL;
    UINT64 rt_max_page = 0;
    int preserve_efi_rt = !boot_args_file_has("eden_efi_rt=0");

    (void)kphys_size;

    if (!gBootDataStage || !gBootDataPhys) {
        return 0;
    }

    ba = (boot_args_t *)(void *)(gBootDataStage + XNU_BD_BA_OFF);
    bs->SetMem(ba, sizeof(*ba), 0);
    /* Stage EFI_SYSTEM_TABLE_64 inside [kaddr, kaddr+ksize).  Unless
     * eden_efi_rt=0 is set, copy the firmware's EFI_SYSTEM_TABLE with
     * RuntimeServices cleared (no SetVirtualAddressMap) and a valid CRC32
     * so XNU sees real firmware revision/vendor/config-table metadata without
     * dereferencing unmapped runtime virtual pointers. */
    bs->SetMem(gBootDataStage + XNU_BD_EFISTUB_OFF, EFI_PAGE_SIZE, 0);
    if (preserve_efi_rt && st && st->Hdr.HeaderSize >= sizeof(EFI_SYSTEM_TABLE) &&
        st->Hdr.HeaderSize <= EFI_PAGE_SIZE) {
        EFI_SYSTEM_TABLE *st_copy = (EFI_SYSTEM_TABLE *)(void *)(gBootDataStage + XNU_BD_EFISTUB_OFF);
        bs->CopyMem(st_copy, st, sizeof(EFI_SYSTEM_TABLE));
        st_copy->RuntimeServices = 0;
        st_copy->BootServices = 0;
        st_copy->Hdr.HeaderSize = (UINT32)sizeof(EFI_SYSTEM_TABLE);
        st_copy->Hdr.CRC32 = 0;
        if (bs->CalculateCrc32) {
            UINT32 crc = 0;
            if (!EFI_ERROR(bs->CalculateCrc32(st_copy, sizeof(EFI_SYSTEM_TABLE), &crc))) {
                st_copy->Hdr.CRC32 = crc;
            }
        }
    }

    /* D14: hand the EFI GOP linear framebuffer to the kernel via boot_args.
     * Reuse the already-probed GOP state from the splash screen to avoid a
     * redundant LocateHandleBuffer/QueryMode scan. */
    if (gDisplayInfo.valid && gDisplayInfo.fb_base) {
        ba->Video.v_display  = GRAPHICS_MODE;
        ba->Video.v_baseAddr = gDisplayInfo.fb_base;
        ba->Video.v_rowBytes = gDisplayInfo.row_bytes;
        ba->Video.v_width    = gDisplayInfo.width;
        ba->Video.v_height   = gDisplayInfo.height;
        ba->Video.v_depth    = 32;
        ba->Video.v_rotate   = 0;
    } else {
        fill_video_from_gop(bs, &ba->Video);
    }

    /* E6 boot probe: pexpert/i386/pe_init.c:201-227 reads the extended
     * Boot_Video when Video.v_baseAddr != 0 and only then falls back to the
     * legacy Boot_VideoV1 at boot_args+1048.  Print both so a serial log
     * proves which handoff form this boot actually supplied. */
    loader_log(LOG_INFO, "E6-VIDEO extended=%u legacy=%u base=0x%016llx",
               (unsigned)(ba->Video.v_baseAddr != 0),
               (unsigned)(ba->VideoV1.v_baseAddr != 0),
               (UINT64)ba->Video.v_baseAddr);

    map = (EFI_MEMORY_DESCRIPTOR *)(void *)(gBootDataStage + XNU_BD_MEMMAP_OFF);
    mapsize = (UINTN)XNU_BD_MEMMAP_CAP;
    if (EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
        loader_log(LOG_ERROR, "EFI memory map does not fit the boot-data window");
        return 0;
    }

    ba->Revision = kBootArgsRevision;
    ba->Version = kBootArgsVersion;
    ba->efiMode = kBootArgsEfiMode64;
    /* CommandLine: built-in default plus any extra args staged from the
     * ESP \boot-args file (Apple's NVRAM boot-args analogue).
     * atm_diagnostic_config=0x20000000 sets ATM_ENABLE_LEGACY_LOGGING so
     * /dev/klog serves msgbuf (kernel printf), not the ASL-only buffer. */
    {
        /* D2: serial=3 asks XNU for a serial console (SERIALMODE_OUTPUT |
         * INPUT, osfmk/i386/i386_init.c:752-770).  A laptop has no COM1:
         * pexpert/i386/pe_serial.c:581 serial_init() probes no UART and
         * returns 0, so kernel printf would go to a console that is never
         * there.  Keep the CI serial default only when the firmware really
         * installed EFI Serial I/O (gSerial), i.e. when a UART exists. */
        const char *cmd = gSerial ?
            "debug=0x8 serial=3 keepsyms=1 atm_diagnostic_config=0x20000000" :
            "debug=0x8 keepsyms=1 atm_diagnostic_config=0x20000000";
        UINTN i = 0;
        while (cmd[i] && i < BOOT_LINE_LENGTH - 1) {
            ba->CommandLine[i] = cmd[i];
            i++;
        }
        if (gBootArgsFileLen) {
            UINTN j = 0;
            if (i && ba->CommandLine[i - 1] != ' ' && i < BOOT_LINE_LENGTH - 1) {
                ba->CommandLine[i++] = ' ';
            }
            while (j < gBootArgsFileLen && i < BOOT_LINE_LENGTH - 1) {
                ba->CommandLine[i++] = gBootArgsFile[j++];
            }
        }
        ba->CommandLine[i] = 0;
        if (gEdenDecision.extra_boot_args[0]) {
            edenboot_append_args(ba->CommandLine, BOOT_LINE_LENGTH,
                                 gEdenDecision.extra_boot_args);
        }
        if (gBootSplashEnabled) {
            if (gBootDebugMode) {
                edenboot_append_args(ba->CommandLine, BOOT_LINE_LENGTH, "-v");
            } else {
                strip_verbose_arg(ba->CommandLine);
            }
        }
        loader_log(LOG_INFO, "kernel command line: %s", ba->CommandLine);
        for (i = 0; ba->CommandLine[i]; i++) {
            if ((i == 0 || ba->CommandLine[i - 1] == ' ') &&
                ba->CommandLine[i] == '-' && ba->CommandLine[i + 1] == 'v' &&
                (ba->CommandLine[i + 2] == ' ' || ba->CommandLine[i + 2] == 0)) {
                ba->Video.v_display = FB_TEXT_MODE;
            }
        }
    }
    ba->MemoryMap = (UINT32)map_phys;
    ba->MemoryMapSize = (UINT32)mapsize;
    ba->MemoryMapDescriptorSize = (UINT32)descsize;
    ba->MemoryMapDescriptorVersion = descver;
    ba->deviceTreeP = gDTPhys;
    ba->deviceTreeLength = gDTSize;
    ba->kaddr = (UINT32)kphys_base;
    ba->ksize = (UINT32)(gPostKernelEnd - kphys_base);
    ba->efiSystemTable = (UINT32)efistub_phys;
    ba->PhysicalMemorySize = 0; /* filled below */
    ba->FSBFrequency = 100000000ULL;

    for (off = 0; off < mapsize; off += descsize) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)map + off);
        /* Firmware's own values, before the runtime rewrite below. */
        loader_note("mm %llu type=%u phys=0x%016llx pages=%llu attr=0x%016llx",
                    (UINT64)ndesc, (unsigned)d->Type, (UINT64)d->PhysicalStart,
                    (UINT64)d->NumberOfPages, (UINT64)d->Attribute);
        ndesc++;
        if ((d->Attribute & EFI_MEMORY_RUNTIME) == 0) {
            /* XNU's i386_vm_init() treats all five of these types as usable
             * conventional RAM (see its switch on pmap_type).  Report the
             * same total in PhysicalMemorySize so max_mem covers every page
             * pmap_startup() will mark free; otherwise vm_page_wire_count
             * underflows and prints a negative wired-page count. */
            switch (d->Type) {
            case EfiConventionalMemory:
            case EfiLoaderCode:
            case EfiLoaderData:
            case EfiBootServicesCode:
            case EfiBootServicesData:
                total_mem += d->NumberOfPages * EFI_PAGE_SIZE;
                break;
            default:
                break;
            }
        }
        if (d->Attribute & EFI_MEMORY_RUNTIME) {
            if (preserve_efi_rt &&
                (d->Type == EfiRuntimeServicesCode || d->Type == EfiRuntimeServicesData) &&
                d->NumberOfPages > 0) {
                UINT64 p0 = d->PhysicalStart >> EFI_PAGE_SHIFT;
                UINT64 p1 = p0 + d->NumberOfPages;
                if (p0 < rt_min_page) rt_min_page = p0;
                if (p1 > rt_max_page) rt_max_page = p1;
            }
            /* Without SetVirtualAddressMap(), VirtualStart == 0 makes
             * efi_init() (model_dep.c:529-545) map runtime pages over
             * VM_MIN_KERNEL_ADDRESS (0xffffff8000000000), clobbering __HIB
             * and the boot stack.  Preserve non-conventional memory types so
             * i386_vm_init() (i386_vm_init.c:460-470,529-532) still excludes
             * firmware runtime physical pages from usable RAM. */
            if (d->Type == EfiLoaderCode || d->Type == EfiLoaderData ||
                d->Type == EfiBootServicesCode ||
                d->Type == EfiBootServicesData ||
                d->Type == EfiConventionalMemory) {
                d->Type = EfiReservedMemoryType;
            }
            d->Attribute &= ~EFI_MEMORY_RUNTIME;
        }
    }
    if (preserve_efi_rt && rt_max_page > rt_min_page && rt_min_page < 0x100000000ULL) {
        ba->efiRuntimeServicesPageStart = (UINT32)rt_min_page;
        ba->efiRuntimeServicesPageCount = (UINT32)(rt_max_page - rt_min_page);
    }
    ba->PhysicalMemorySize = total_mem;
    loader_log(LOG_INFO, "memmap: %llu descriptors, %llu bytes/descriptor, "
               "%llu MiB usable RAM", (UINT64)ndesc, (UINT64)descsize,
               (UINT64)(total_mem >> 20));

    (void)key;
    return (UINT32)ba_phys;
}

/* Final handoff: fresh map key -> ExitBootServices -> jump.  Never returns
 * on success. */
static void handoff_to_kernel(EFI_BOOT_SERVICES *bs, EFI_HANDLE image_handle,
                              UINT64 entry, UINT64 rsp)
{
    UINTN mapsize = 0, descsize = 0, key = 0;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    EFI_STATUS stt;

    /* D2: see handoff_to_xnu -- no console writes across ExitBootServices. */
    gMirrorConOut = 0;

    /* D3: SimpleFileSystem is a boot service; the black box must be written
     * before the last GetMemoryMap/ExitBootServices below. */
    blackbox_flush_to_esp();

    /* Spec rule: the LAST GetMemoryMap before EBS supplies the valid key. */
    bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
    mapsize += 2 * descsize;
    bs->AllocatePool(EfiLoaderData, mapsize, (void **)&map);
    stt = bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver);
    if (EFI_ERROR(stt)) {
        loader_log(LOG_ERROR, "handoff: final GetMemoryMap failed");
        return;
    }
    loader_log(LOG_INFO, "handoff: ExitBootServices...");
    stt = bs->ExitBootServices(image_handle, key);
    if (EFI_ERROR(stt)) {
        loader_log(LOG_ERROR, "handoff: ExitBootServices refused (stale key?)");
        return;
    }
    /* No boot services may be touched from here on. */
    gBootServicesGone = 1;
    __asm__ volatile("cli");
    __asm__ volatile(
        "mov %0, %%rsp\n\t"
        "mov %1, %%rdi\n\t"
        "jmp *%2\n"
        :
        : "r"(rsp), "r"((UINT64)BOOTINFO_ADDR), "r"(entry)
        : "memory");
    for (;;) { __asm__ volatile("hlt"); }
}

/* ---------------------------------------------------------------------- */
/* A note on the legacy "jump to 0xB0000" path -- removed                  */
/*                                                                         */
/* An earlier revision carried a rescue entry here that assumed OVMF's     */
/* UEFI Misc Device fallback maps the first disk sectors at 0xB0000 and    */
/* jumps to them, and tried to recover an EFI_SYSTEM_TABLE by scanning the */
/* firmware stack after the resulting #UD.  It could never have run: the   */
/* firmware's exception handler reports the fault and parks the CPU, so no */
/* code of ours is entered on that path -- and the CI logs show the        */
/* firmware never loading this image at all.  The block was unreachable    */
/* code that made the boot log harder to interpret, so it is gone.  The    */
/* real diagnosis is in PROGRESS.md (rev 17): the boot option BDS starts   */
/* has no file node, i.e. firmware never mounted the volume, which is an   */
/* image-layout problem on our side, not a payload problem.                */
/* ---------------------------------------------------------------------- */

/* ---------------------------------------------------------------------- */
/* Chain-load /EFI/SHELL.EFI from the volume this image was started from   */
/*                                                                         */
/* We rebuild the file device path from our own LoadedImage protocol:      */
/*   [parent path up to (but excluding) any FilePath node] +               */
/*   MEDIA_HARDDRIVE(partition info copied from our own path, when we were */
/*   loaded from a disk partition) or nothing (loaded from a CD-ROM/volume */
/*   already named by the remaining nodes) +                               */
/*   FILEPATH("\\EFI\\SHELL.EFI") + END                                     */
/* Then BootServices->LoadImage(BootPolicy=TRUE, parent=us, that path) and  */
/* StartImage.  No filesystem parsing here: the firmware's FAT driver does  */
/* all of it -- that is exactly what this step is meant to prove.           */
/* ---------------------------------------------------------------------- */

#define SHELL_PATH u"\\EFI\\SHELL.EFI"

static UINTN dp_text_len(const CHAR16 *s)
{
    UINTN n = 0;
    while (s[n]) {
        n++;
    }
    return n;
}

/* Copy our harddrive-node partition info into the shell path, if present. */
static int find_harddrive_node(EFI_DEVICE_PATH_HEADER *dp,
                               HARDDRIVE_DEVICE_PATH **out)
{
    EFI_DEVICE_PATH_HEADER *h = dp;
    while (h && !(h->Type == 127 && h->SubType == 0xFF)) {
        if (h->Type == MEDIA_DEVICE_PATH && h->SubType == MEDIA_HARDDRIVE_DP) {
            *out = (HARDDRIVE_DEVICE_PATH *)h;
            return 1;
        }
        h = (EFI_DEVICE_PATH_HEADER *)((UINT8 *)h +
                                       ((UINT32)h->Length));
    }
    return 0;
}

static EFI_STATUS build_shell_path(EFI_BOOT_SERVICES *bs,
                                   EFI_LOADED_IMAGE_PROTOCOL *li,
                                   EFI_DEVICE_PATH_HEADER **result)
{
    EFI_DEVICE_PATH_HEADER *h;
    HARDDRIVE_DEVICE_PATH *hd = 0;
    const CHAR16 *name = SHELL_PATH;
    UINTN name_chars = dp_text_len(name);
    UINTN tail_len;
    UINTN head_len = 0;
    UINT8 *buf;
    UINTN off = 0;

    /* Tail = optional harddrive node + file path node + end node. */
    tail_len = 4 + (name_chars + 1) * 2;
    if (find_harddrive_node(li->FilePath, &hd)) {
        tail_len += sizeof(HARDDRIVE_DEVICE_PATH);
    } else {
        hd = 0;   /* find_harddrive_node may have written a stale pointer */
    }

    /* Head = everything before any harddrive/file path node of our own path
     * (the controller/pci/cdrom part).  For the fallback path (\EFI\BOOT\
     * BOOTX64.EFI under a volume node) the head already names the volume,
     * so appending just the file node is correct. */
    for (h = li->FilePath;
         h && !(h->Type == 127 && h->SubType == 0xFF);
         h = (EFI_DEVICE_PATH_HEADER *)((UINT8 *)h + h->Length)) {
        if (h->Type == MEDIA_DEVICE_PATH &&
            (h->SubType == MEDIA_HARDDRIVE_DP || h->SubType == 0x04 /*FILE*/)) {
            break;
        }
        head_len += h->Length;
    }

    if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, head_len + tail_len + 4,
                                   (void **)&buf))) {
        return EFI_UNSUPPORTED;
    }

    /* copy head */
    {
        EFI_DEVICE_PATH_HEADER *s = li->FilePath;
        UINTN copied = 0;
        while (copied < head_len) {
            bs->CopyMem(buf + copied, s, s->Length);
            copied += s->Length;
            s = (EFI_DEVICE_PATH_HEADER *)((UINT8 *)s + s->Length);
        }
    }
    off = head_len;

    /* harddrive node, if we booted from a GPT partition */
    if (hd) {
        HARDDRIVE_DEVICE_PATH *n = (HARDDRIVE_DEVICE_PATH *)(buf + off);
        bs->CopyMem(n, hd, sizeof(*hd));
        off += sizeof(*hd);
    }

    /* file path node */
    {
        FILEPATH_DEVICE_PATH *fp = (FILEPATH_DEVICE_PATH *)(buf + off);
        UINTN i;
        fp->Hdr.Type = MEDIA_DEVICE_PATH;
        fp->Hdr.SubType = 0x04;                 /* MEDIA_FILEPATH_DP */
        fp->Hdr.Length = (UINT16)(4 + (name_chars + 1) * 2);
        for (i = 0; i <= name_chars; i++) {
            fp->FileName[i] = name[i];
        }
        off += fp->Hdr.Length;
    }

    /* end node */
    buf[off + 0] = 0xFF;
    buf[off + 1] = 0xFF;
    buf[off + 2] = 0;
    buf[off + 3] = 0;

    *result = (EFI_DEVICE_PATH_HEADER *)buf;
    return EFI_SUCCESS;
}

static void try_start_shell(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st)
{
    EFI_BOOT_SERVICES *bs = st->BootServices;
    static EFI_GUID lifo_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_LOADED_IMAGE_PROTOCOL *li = 0;
    EFI_DEVICE_PATH_HEADER *path = 0;
    EFI_HANDLE shell_handle = 0;
    EFI_STATUS status;

    if (!bs) {
        loader_log(LOG_WARN, "shell: no boot services (legacy rescue), staying in loader");
        return;
    }
    status = bs->HandleProtocol(image_handle, &lifo_guid, (void **)&li);
    if (EFI_ERROR(status) || !li) {
        loader_log(LOG_ERROR, "shell: no LoadedImage protocol, cannot locate volume");
        return;
    }
    status = build_shell_path(bs, li, &path);
    if (EFI_ERROR(status)) {
        loader_log(LOG_ERROR, "shell: device-path build failed");
        return;
    }
    status = bs->LoadImage(1 /*BootPolicy*/, image_handle, path, 0, 0,
                           &shell_handle);
    if (EFI_ERROR(status)) {
        loader_log(LOG_ERROR, "shell: LoadImage(/EFI/SHELL.EFI) failed -- not on ESP?");
        return;
    }
    say("EDENOS-SHELL-LOADED\n");
    status = bs->StartImage(shell_handle, 0, 0);
    if (EFI_ERROR(status)) {
        loader_log(LOG_ERROR, "shell: StartImage failed");
    } else {
        loader_log(LOG_INFO, "shell: exited cleanly");
    }
}

extern void xnu_handoff(void);

static void handoff_to_xnu(EFI_BOOT_SERVICES *bs, EFI_HANDLE image_handle,
                           UINT64 entry, UINT32 boot_args_phys, UINT64 rsp)
{
    UINTN mapsize = 0, descsize = 0, key = 0;
    UINT32 descver = 0;
    EFI_MEMORY_DESCRIPTOR *map = 0;
    EFI_STATUS stt;

    /* D2: a laptop has no COM1, so the firmware installs no Serial I/O
     * protocol and ConOut is its graphics console.  Mirroring the loader log
     * to that console immediately before ExitBootServices leaves OVMF with
     * pending console work and ExitBootServices never returns (observed with
     * --laptop --no-serial: RIP stayed in firmware after the "handoff:
     * ExitBootServices..." log).  The UART is the primary channel and needs
     * no firmware protocol, so stop mirroring before the handoff; earlier
     * ConOut text stays on screen for the user. */
    gMirrorConOut = 0;

    /* D3: last boot-services window for the on-stick black box. */
    blackbox_flush_to_esp();

    /* UEFI 2.x, EFI_BOOT_SERVICES.ExitBootServices(): if MapKey is stale the
     * call returns EFI_INVALID_PARAMETER and the caller must call
     * GetMemoryMap() again and retry; the firmware may already have shut
     * down part of boot services, so between attempts only GetMemoryMap()
     * and ExitBootServices() may be called -- no allocation.  The buffer is
     * therefore allocated once, with slack for descriptors the firmware adds
     * meanwhile.  QEMU/OVMF accepts the first key; real firmware with timer
     * events need not. */
    {
        UINTN cap, attempt;
        int stale_test = boot_args_file_has("eden_ebs_test=1") ||
                         boot_args_file_has("eden_ebs_test=1");

        bs->GetMemoryMap(&mapsize, 0, &key, &descsize, &descver);
        cap = mapsize + 64 * descsize;
        if (EFI_ERROR(bs->AllocatePool(EfiLoaderData, cap, (void **)&map))) {
            loader_log(LOG_ERROR, "handoff: cannot allocate the final memory-map buffer");
            return;
        }
        loader_log(LOG_INFO, "handoff: ExitBootServices... (%llu kernel segments copied after it)",
                   (UINT64)gKernelSegCount);
        stt = EFI_INVALID_PARAMETER;
        for (attempt = 1; attempt <= 8; attempt++) {
            mapsize = cap;
            if (EFI_ERROR(bs->GetMemoryMap(&mapsize, map, &key, &descsize, &descver))) {
                break;
            }
            stt = bs->ExitBootServices(image_handle,
                                       (stale_test && attempt == 1) ? key + 1 : key);
            if (!EFI_ERROR(stt)) {
                break;
            }
            /* No firmware console from here: UART (if any) and screen marks. */
            gBootServicesGone = 1;
            serial_puts("[loader] WARN: handoff: ExitBootServices refused, retrying\n");
            fb_mark((UINT32)attempt, FB_MARK_WHITE);
        }
        if (EFI_ERROR(stt)) {
            /* Boot services may be half shut down: returning to the shell
             * fallback would hang invisibly.  Halt with a visible mark. */
            gBootServicesGone = 1;
            serial_puts("[loader] FATAL: handoff: ExitBootServices failed after retries\n");
            fb_mark(0, FB_MARK_MAGENTA);
            __asm__ volatile("cli");
            for (;;) { __asm__ volatile("hlt"); }
        }
        loader_log(LOG_INFO, "handoff: ExitBootServices OK on attempt %llu", (UINT64)attempt);
    }
    gBootServicesGone = 1;
    fb_mark(0, FB_MARK_GREEN);
    __asm__ volatile("cli");
    gHandoffEntry = entry;
    gHandoffBootArgs = (UINT64)boot_args_phys;
    gHandoffRsp = rsp;
    xnu_handoff();
    for (;;) { __asm__ volatile("hlt"); }
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st)
{
    /*
     * Proof of execution, first, with nothing between the entry point and the
     * UART: no firmware call, no protocol lookup, no shared state.  Every
     * earlier version of this file discovered the console first and printed
     * afterwards, so a crash in that discovery was indistinguishable from the
     * firmware never running the image at all -- which is exactly the
     * ambiguity that cost several CI runs.  Keep this first.
     */
    uart_init();
    serial_puts("EDENOS-ENTRY\n");

    find_console(st);
    /* Suppress ConOut text mirroring until splash discovery finishes so no
     * raw UEFI text flashes over the display before the boot logo appears. */
    gMirrorConOut = 0;

    /* From here on the UART is driven directly, so these lines appear even
     * when the firmware installs no Serial I/O protocol. */
    say("EdenOS UEFI loader\n");
    if (!gUartPresent) {
        loader_log(LOG_INFO, "console: no COM1 UART (scratch probe failed); ConOut only");
    } else if (gSerial) {
        loader_log(LOG_INFO, "console: COM1 115200 8N1 (EFI Serial I/O present; "
                   "ConOut is the same terminal)");
    } else {
        loader_log(LOG_INFO, "console: COM1 115200 8N1 (no EFI Serial I/O; ConOut mirrored)");
    }
    say("EDENOS-LOADER-OK\n");

    /*
     * K2/K3 (Docs/KernelHandoff.md): try to load /EFI/KERNEL.ELF off the
     * ESP via SimpleFileSystem.  On success we never return: bootinfo is
     * written, ExitBootServices() runs and control jumps to the ELF entry.
     * On any failure we drop back to the shell chain-load (design decision
     * 4: "no kernel" -> eden> prompt), keeping SHELL-OK behavior intact.
     */
    {
        EFI_BOOT_SERVICES *bs = st->BootServices;
        static EFI_GUID lifo_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
        EFI_LOADED_IMAGE_PROTOCOL *li = 0;
        int tried = 0;

        if (bs &&
            !EFI_ERROR(bs->HandleProtocol(image_handle, &lifo_guid,
                                          (void **)&li)) && li) {
            UINTN k;
            void *data = 0;
            UINTN size = 0, data_pages = 0;
            int loaded_from_ab = 0;

            gLoaderImageBase = li->ImageBase;
            gLoaderImageSize = li->ImageSize;
            loader_log(LOG_INFO, "image base 0x%016llx size %llu",
                       (UINT64)li->ImageBase, (UINT64)li->ImageSize);

            /* Load optional \boot-args early so eden_ebs_test=1 / eden_ci_probe=1
             * and custom args are available for A/B resolution and handoff. */
            {
                void *args_buf = 0;
                UINTN args_size = 0, args_pages = 0;
                if (!EFI_ERROR(esp_read_file(bs, li->DeviceHandle,
                                             L"boot-args", &args_buf,
                                             &args_size, &args_pages)) &&
                    args_buf && args_size) {
                    UINTN n = args_size < sizeof(gBootArgsFile) - 1 ?
                              args_size : sizeof(gBootArgsFile) - 1;
                    UINTN i;
                    for (i = 0; i < n; i++) {
                        char c = ((char *)args_buf)[i];
                        if (c == '\n' || c == '\r') {
                            c = ' ';
                        }
                        gBootArgsFile[i] = c;
                    }
                    while (n > 0 && gBootArgsFile[n - 1] == ' ') {
                        n--;
                    }
                    gBootArgsFile[n] = 0;
                    gBootArgsFileLen = n;
                    if (n) {
                        loader_log(LOG_INFO, "ESP boot-args: %s", gBootArgsFile);
                    }
                }
                if (args_buf && args_pages) {
                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)args_buf, args_pages);
                }
            }

            /* Show minimal Apple-style EdenOS boot splash & optional boot menu. */
            init_boot_splash_and_menu(bs, st);

            /* P8-HW-1: Load \EFI\EDEN\EdenBoot.plist and resolve A/B slot. */
            edenboot_state_init(&gEdenState);
            bs->SetMem(&gEdenDecision, sizeof(gEdenDecision), 0);
            {
                void *plist_buf = 0;
                UINTN plist_size = 0, plist_pages = 0;
                if (!EFI_ERROR(esp_read_file(bs, li->DeviceHandle,
                                             L"\\EFI\\EDEN\\EdenBoot.plist",
                                             &plist_buf, &plist_size, &plist_pages)) &&
                    plist_buf && plist_size > 0) {
                    if (edenboot_plist_parse((const char *)plist_buf, (eb_usize)plist_size,
                                             &gEdenState)) {
                        gEdenHasPlist = 1;
                        loader_log(LOG_INFO, "EdenBoot.plist: active=%s pending=%s tries=%u",
                                   gEdenState.active_slot,
                                   gEdenState.pending_slot[0] ? gEdenState.pending_slot : "-",
                                   (unsigned)gEdenState.tries_remaining);
                    } else {
                        loader_log(LOG_WARN, "EdenBoot.plist parse failed; using defaults");
                    }
                }
                if (plist_buf && plist_pages) {
                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)plist_buf, plist_pages);
                }
            }

            if (gEdenHasPlist) {
                edenboot_resolve_boot(&gEdenState, &gEdenDecision);
                run_boot_picker_x64(st, &gEdenState, &gEdenDecision);
                if (gEdenDecision.dirty) {
                    if (write_esp_plist_x64(bs, li->DeviceHandle, &gEdenState)) {
                        loader_log(LOG_INFO, "EdenBoot.plist updated on ESP");
                    } else {
                        loader_log(LOG_WARN, "EdenBoot.plist write failed on ESP");
                    }
                    mirror_nvram_state_x64(st, &gEdenState);
                }
                loader_log(LOG_INFO, "EdenBoot A/B: slot=%c path=%s args=[%s]",
                           gEdenDecision.selected_slot ? gEdenDecision.selected_slot : '-',
                           gEdenDecision.kernel_path_ascii,
                           gEdenDecision.extra_boot_args);
            }

            /* Try A/B slot kernel first (with automatic rollback on missing or
             * corrupt pending kernelcache). */
            if (gEdenHasPlist && gEdenDecision.use_slot_path) {
                int ab_attempt;
                for (ab_attempt = 0; ab_attempt < 2; ab_attempt++) {
                    CHAR16 wpath[128];
                    UINTN wi = 0;
                    UINT64 entry = 0, rsp = 0, kphys_base = 0, kphys_size = 0;
                    int ok = 0, is_macho = 0;

                    while (gEdenDecision.kernel_path_ascii[wi] && wi + 1 < 128) {
                        wpath[wi] = (CHAR16)(unsigned char)gEdenDecision.kernel_path_ascii[wi];
                        wi++;
                    }
                    wpath[wi] = 0;

                    data = 0; size = 0; data_pages = 0;
                    if (!EFI_ERROR(esp_read_file(bs, li->DeviceHandle, wpath,
                                                 &data, &size, &data_pages)) &&
                        data && size >= 4) {
                        tried = 1;
                        loader_log(LOG_INFO, "found %s (%llu bytes at 0x%016llx)",
                                   gEdenDecision.kernel_path_ascii, (UINT64)size,
                                   (UINT64)(UINTN)data);
                        is_macho = (*(UINT32 *)data == MH_MAGIC_64);
                        if (is_macho) {
                            ok = load_macho_kernel_image(bs, data, size, &entry, &rsp,
                                                         &kphys_base, &kphys_size);
                        } else {
                            ok = load_kernel_image(bs, data, size, &entry, &rsp,
                                                   &kphys_base, &kphys_size);
                        }
                        if (ok) {
                            loaded_from_ab = 1;
                            eden_splash_progress(&gBootSplash, 40);
                            if (is_macho) {
                                stage_booter_kexts(bs, li->DeviceHandle);
                                stage_ramdisk(bs, li->DeviceHandle);
                                eden_splash_progress(&gBootSplash, 70);
                                if (!build_device_tree(bs, st, li->DeviceHandle, kphys_base, kphys_size)) {
                                    loader_log(LOG_ERROR, "no device tree, not handing off");
                                    free_staged_kexts(bs);
                                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data, data_pages);
                                    break;
                                }
                                eden_splash_progress(&gBootSplash, 85);
                                UINT32 bargs = build_boot_args(bs, st, kphys_base, kphys_size);
                                if (!bargs) {
                                    loader_log(LOG_ERROR, "no boot_args, not handing off");
                                    if (gBootDataStage) {
                                        bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)gBootDataStage,
                                                      (UINTN)(XNU_BOOT_DATA_SIZE >> EFI_PAGE_SHIFT));
                                        gBootDataStage = 0;
                                    }
                                    free_staged_kexts(bs);
                                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data, data_pages);
                                    break;
                                }
                                eden_splash_progress(&gBootSplash, 95);
                                handoff_to_xnu(bs, image_handle, entry, bargs, rsp);
                                if (gBootDataStage) {
                                    bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)gBootDataStage,
                                                  (UINTN)(XNU_BOOT_DATA_SIZE >> EFI_PAGE_SHIFT));
                                    gBootDataStage = 0;
                                }
                                free_staged_kexts(bs);
                                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data, data_pages);
                            } else {
                                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data, data_pages);
                                if (write_bootinfo(bs)) {
                                    handoff_to_kernel(bs, image_handle, entry, rsp);
                                }
                            }
                            loader_log(LOG_ERROR, "handoff failed, falling back to shell");
                            break;
                        }
                        bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data, data_pages);
                        data = 0;
                    }

                    /* Missing or invalid kernelcache: roll back if we were trying pending. */
                    if (edenboot_rollback_on_load_failure(&gEdenState, &gEdenDecision)) {
                        loader_log(LOG_WARN, "EdenBoot A/B: slot %c load failed, rolling back to slot %c (%s)",
                                   gEdenDecision.rollback_from, gEdenDecision.selected_slot,
                                   gEdenDecision.kernel_path_ascii);
                        if (write_esp_plist_x64(bs, li->DeviceHandle, &gEdenState)) {
                            loader_log(LOG_INFO, "EdenBoot.plist rollback persisted on ESP");
                        }
                        mirror_nvram_state_x64(st, &gEdenState);
                        continue;
                    }
                    loader_log(LOG_WARN, "EdenBoot A/B: slot %c kernel unavailable; trying legacy paths",
                               gEdenDecision.selected_slot);
                    break;
                }
            }

            /* Legacy kernel path fallback when no EdenBoot.plist or A/B path absent. */
            for (k = 0; !loaded_from_ab && k < KERNEL_PATH_COUNT; k++) {
                UINT64 entry = 0, rsp = 0;
                data = 0; size = 0; data_pages = 0;

                if (EFI_ERROR(esp_read_file(bs, li->DeviceHandle,
                                            gKernelPaths[k], &data, &size,
                                            &data_pages))) {
                    continue;
                }
                tried = 1;
                {
                    char name[64];
                    UINTN n = 0;
                    while (gKernelPaths[k][n] && n + 1 < sizeof(name)) {
                        name[n] = (char)gKernelPaths[k][n];
                        n++;
                    }
                    name[n] = 0;
                    loader_log(LOG_INFO, "found %s (%llu bytes at 0x%016llx)",
                               name, (UINT64)size, (UINT64)(UINTN)data);
                }
                {
                    UINT64 kphys_base = 0, kphys_size = 0;
                    int is_macho = (size >= 4 && *(UINT32 *)data == MH_MAGIC_64);
                    int ok = 0;
                    if (is_macho) {
                        ok = load_macho_kernel_image(bs, data, size, &entry, &rsp,
                                                     &kphys_base, &kphys_size);
                    } else {
                        ok = load_kernel_image(bs, data, size, &entry, &rsp,
                                              &kphys_base, &kphys_size);
                    }
                    if (ok) {
                        eden_splash_progress(&gBootSplash, 40);
                        if (is_macho) {
                            stage_booter_kexts(bs, li->DeviceHandle);
                            stage_ramdisk(bs, li->DeviceHandle);
                            eden_splash_progress(&gBootSplash, 70);
                            if (!build_device_tree(bs, st, li->DeviceHandle, kphys_base, kphys_size)) {
                                loader_log(LOG_ERROR, "no device tree, not handing off");
                                free_staged_kexts(bs);
                                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data,
                                              data_pages);
                                break;
                            }
                            eden_splash_progress(&gBootSplash, 85);
                            UINT32 bargs = build_boot_args(bs, st, kphys_base, kphys_size);
                            if (!bargs) {
                                loader_log(LOG_ERROR, "no boot_args, not handing off");
                                if (gBootDataStage) {
                                    bs->FreePages(
                                        (EFI_PHYSICAL_ADDRESS)(UINTN)gBootDataStage,
                                        (UINTN)(XNU_BOOT_DATA_SIZE >> EFI_PAGE_SHIFT));
                                    gBootDataStage = 0;
                                }
                                free_staged_kexts(bs);
                                bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data,
                                              data_pages);
                                break;
                            }
                            eden_splash_progress(&gBootSplash, 95);
                            handoff_to_xnu(bs, image_handle, entry, bargs, rsp);
                            if (gBootDataStage) {
                                bs->FreePages(
                                    (EFI_PHYSICAL_ADDRESS)(UINTN)gBootDataStage,
                                    (UINTN)(XNU_BOOT_DATA_SIZE >> EFI_PAGE_SHIFT));
                                gBootDataStage = 0;
                            }
                            free_staged_kexts(bs);
                            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data,
                                          data_pages);
                        } else {
                            bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data,
                                          data_pages);
                            if (!write_bootinfo(bs)) {
                                loader_log(LOG_ERROR, "no bootinfo block, not handing off");
                                break;
                            }
                            handoff_to_kernel(bs, image_handle, entry, rsp);
                        }
                        /* only reached if ExitBootServices refused */
                        loader_log(LOG_ERROR, "handoff failed, falling back to shell");
                    } else {
                        bs->FreePages((EFI_PHYSICAL_ADDRESS)(UINTN)data,
                                      data_pages);
                        loader_log(LOG_ERROR, "kernel payload rejected, falling back to shell");
                    }
                }
                break;
            }
        }
        if (!tried) {
            loader_log(LOG_WARN, "no kernel payload on this volume -- shell only");
        }
    }

    /* D3: also leave a black box when there is no kernel payload; every boot
     * of the stick, not just a successful handoff, is diagnosable. */
    blackbox_flush_to_esp();
    try_start_shell(image_handle, st);

    /* Nothing to hand off to yet; return to the firmware cleanly so the
     * firmware's own messages stay readable in the serial log. */
    loader_log(LOG_INFO, "returning to firmware");
    return EFI_SUCCESS;
}
