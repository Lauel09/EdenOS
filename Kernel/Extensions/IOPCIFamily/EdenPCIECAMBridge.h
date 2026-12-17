/*
 * EdenOS — derived from ravynOS (2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenPCIECAMBridge: ravyn ECAM PCIe host bridge for QEMU virt (arm64).
 *
 * Copyright (C) 2026 ravynOS Project. MIT-style licence as in
 * Kernel/Extensions/EdenAHCIPort/EdenAHCIPort.h.
 *
 * Separate ravyn file (Kernel/AGENTS.md: no ravyn hooks in Apple files).
 * Subclasses IOPCIBridge like AppleI386PCI does on x86; config space is
 * reached through the PCIe ECAM window the loader publishes in the DT
 * "pci" node (reg/mmio32-reg/mmio64-reg/pio-reg/interrupt-map, u64-pair
 * cells per Docs/arm64/BOOT-CONTRACT.md §6; exact ask in
 * Docs/arm64/A7.md). Absent DT props fall back to the QEMU virt static
 * memmap constants cited in A7.md. All ECAM MMIO is plain single-register
 * ldr/str (HVF ISV rule, Docs/arm64/A2c.md).
 */
#ifndef _RAVYN_PCI_ECAM_BRIDGE_H
#define _RAVYN_PCI_ECAM_BRIDGE_H

#include <IOKit/pci/IOPCIBridge.h>
#include <IOKit/IOMemoryDescriptor.h>

#define RAVYN_PCI_INT_MAP_MAX 128

class EdenPCIECAMBridge : public IOPCIBridge
{
    OSDeclareDefaultStructors(EdenPCIECAMBridge)

private:
    IOSimpleLock * fLock;
    IOMemoryMap *  fEcamMap;
    UInt64         fEcamBase;
    UInt64         fEcamSize;
    UInt64         fEcamVirt;
    UInt64         fMmio32Base;
    UInt64         fMmio32Size;
    UInt64         fMmio64Base;
    UInt64         fMmio64Size;
    UInt64         fPioBase;
    UInt64         fPioSize;
    /* DT interrupt-map entries: bus, dev, fn, pin, GIC INTID (A7.md ask) */
    UInt64         fIntMap[RAVYN_PCI_INT_MAP_MAX][5];
    UInt32         fIntMapCount;
    char           fIntControllerName[64];

    void ecamRead32Locked(UInt32 fullOffset, UInt32 *value);
    UInt32 cfgRead32(IOPCIAddressSpace space, UInt8 offset);
    void   cfgWrite32(IOPCIAddressSpace space, UInt8 offset, UInt32 data);
    bool   readU64Pair(IOService *provider, const char *prop,
                       UInt64 *addr, UInt64 *size);
    bool   lookupIntid(UInt32 bus, UInt32 dev, UInt32 fn, UInt32 pin,
                       UInt64 *intid);

public:
    virtual bool start(IOService *provider);
    virtual bool configure(IOService *provider);
    virtual void free();

    virtual void probeBus(IOService *provider, UInt8 busNum);
    virtual UInt8 firstBusNum(void);
    virtual UInt8 lastBusNum(void);
    virtual IOPCIAddressSpace getBridgeSpace(void);
    virtual IODeviceMemory *ioDeviceMemory(void);

    virtual UInt32 configRead32(IOPCIAddressSpace space, UInt8 offset);
    virtual void   configWrite32(IOPCIAddressSpace space, UInt8 offset, UInt32 data);
    virtual UInt16 configRead16(IOPCIAddressSpace space, UInt8 offset);
    virtual void   configWrite16(IOPCIAddressSpace space, UInt8 offset, UInt16 data);
    virtual UInt8  configRead8(IOPCIAddressSpace space, UInt8 offset);
    virtual void   configWrite8(IOPCIAddressSpace space, UInt8 offset, UInt8 data);
};

#endif /* _RAVYN_PCI_ECAM_BRIDGE_H */
