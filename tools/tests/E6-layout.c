/*
 * E6-layout.c -- host probe for every loader -> kernel handoff structure.
 *
 * This is a HOST-ONLY probe.  It is compiled against Apple's published XNU
 * 19.6.0 header (Apple: xnu-6153.141.1/pexpert/pexpert/i386/boot.h), never
 * against ravynOS's copy: ravynOS's header shows what ravynOS declares today,
 * not what is right.  The two happen to be byte-identical today (verified by
 * `diff`); this probe is what keeps them that way.
 *
 * Output is a stable list of `E6 <kind> <name> <size|offset>` records.  The
 * committed tools/tests/E6-layout.host.txt is the expected-values file, and
 * tools/bootloader/handoff_layout.h is generated from it, so no assert value
 * in the loader is typed by hand.
 *
 * The _BooterKextFileInfo and _DeviceTreeBuffer records below are replicated
 * from Apple's open source because those types are file-local typedefs with
 * no public header.  Sources are cited on each record line.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>

/* Apple: xnu-6153.141.1/pexpert/pexpert/i386/boot.h */
#include <pexpert/i386/boot.h>

/* Apple: xnu-6153.141.1/libkern/c++/OSKext.cpp:1758-1765 */
typedef struct E6_BooterKextFileInfo {
    uint32_t infoDictPhysAddr;
    uint32_t infoDictLength;
    uint32_t executablePhysAddr;
    uint32_t executableLength;
    uint32_t bundlePathPhysAddr;
    uint32_t bundlePathLength;
} E6_BooterKextFileInfo;

/* Apple: xnu-6153.141.1/libsa/bootstrap.cpp:582-589 (_DeviceTreeBuffer) */
typedef struct E6_DeviceTreeBuffer {
    uint32_t paddr;
    uint32_t length;
} E6_DeviceTreeBuffer;

#define SIZE(t)  printf("E6 SIZE %s %zu\n", #t, sizeof(t))
#define FIELD(t, f) \
    printf("E6 FIELD %s.%s %zu %zu\n", #t, #f, offsetof(t, f), sizeof(((t *)0)->f))

int main(void)
{
    SIZE(boot_args);
    FIELD(boot_args, Revision);
    FIELD(boot_args, Version);
    FIELD(boot_args, efiMode);
    FIELD(boot_args, debugMode);
    FIELD(boot_args, flags);
    FIELD(boot_args, CommandLine);
    FIELD(boot_args, MemoryMap);
    FIELD(boot_args, MemoryMapSize);
    FIELD(boot_args, MemoryMapDescriptorSize);
    FIELD(boot_args, MemoryMapDescriptorVersion);
    FIELD(boot_args, VideoV1);
    FIELD(boot_args, deviceTreeP);
    FIELD(boot_args, deviceTreeLength);
    FIELD(boot_args, kaddr);
    FIELD(boot_args, ksize);
    FIELD(boot_args, efiRuntimeServicesPageStart);
    FIELD(boot_args, efiRuntimeServicesPageCount);
    FIELD(boot_args, efiRuntimeServicesVirtualPageStart);
    FIELD(boot_args, efiSystemTable);
    FIELD(boot_args, kslide);
    FIELD(boot_args, performanceDataStart);
    FIELD(boot_args, performanceDataSize);
    FIELD(boot_args, keyStoreDataStart);
    FIELD(boot_args, keyStoreDataSize);
    FIELD(boot_args, bootMemStart);
    FIELD(boot_args, bootMemSize);
    FIELD(boot_args, PhysicalMemorySize);
    FIELD(boot_args, FSBFrequency);
    FIELD(boot_args, pciConfigSpaceBaseAddress);
    FIELD(boot_args, pciConfigSpaceStartBusNumber);
    FIELD(boot_args, pciConfigSpaceEndBusNumber);
    FIELD(boot_args, csrActiveConfig);
    FIELD(boot_args, csrCapabilities);
    FIELD(boot_args, boot_SMC_plimit);
    FIELD(boot_args, bootProgressMeterStart);
    FIELD(boot_args, bootProgressMeterEnd);
    FIELD(boot_args, Video);
    FIELD(boot_args, apfsDataStart);
    FIELD(boot_args, apfsDataSize);

    SIZE(Boot_Video);
    FIELD(Boot_Video, v_display);
    FIELD(Boot_Video, v_rowBytes);
    FIELD(Boot_Video, v_width);
    FIELD(Boot_Video, v_height);
    FIELD(Boot_Video, v_depth);
    FIELD(Boot_Video, v_rotate);
    FIELD(Boot_Video, v_resv_byte);
    FIELD(Boot_Video, v_resv);
    FIELD(Boot_Video, v_baseAddr);

    SIZE(Boot_VideoV1);
    FIELD(Boot_VideoV1, v_baseAddr);
    FIELD(Boot_VideoV1, v_display);
    FIELD(Boot_VideoV1, v_rowBytes);
    FIELD(Boot_VideoV1, v_width);
    FIELD(Boot_VideoV1, v_height);
    FIELD(Boot_VideoV1, v_depth);

    SIZE(EfiMemoryRange);
    FIELD(EfiMemoryRange, Type);
    FIELD(EfiMemoryRange, Pad);
    FIELD(EfiMemoryRange, PhysicalStart);
    FIELD(EfiMemoryRange, VirtualStart);
    FIELD(EfiMemoryRange, NumberOfPages);
    FIELD(EfiMemoryRange, Attribute);

    SIZE(E6_BooterKextFileInfo);
    FIELD(E6_BooterKextFileInfo, infoDictPhysAddr);
    FIELD(E6_BooterKextFileInfo, infoDictLength);
    FIELD(E6_BooterKextFileInfo, executablePhysAddr);
    FIELD(E6_BooterKextFileInfo, executableLength);
    FIELD(E6_BooterKextFileInfo, bundlePathPhysAddr);
    FIELD(E6_BooterKextFileInfo, bundlePathLength);

    SIZE(E6_DeviceTreeBuffer);
    FIELD(E6_DeviceTreeBuffer, paddr);
    FIELD(E6_DeviceTreeBuffer, length);

    printf("E6 CONST BOOT_LINE_LENGTH %d\n", BOOT_LINE_LENGTH);
    printf("E6 CONST kBootArgsRevision %d\n", kBootArgsRevision);
    printf("E6 CONST kBootArgsVersion %d\n", kBootArgsVersion);
    printf("E6 CONST kBootArgsEfiMode64 %d\n", kBootArgsEfiMode64);
    printf("E6 CONST GRAPHICS_MODE %d\n", GRAPHICS_MODE);
    return 0;
}
