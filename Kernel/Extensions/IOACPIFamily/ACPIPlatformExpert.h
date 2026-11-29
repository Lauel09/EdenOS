/*
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * Portions Copyright (c) 1999-2003 Apple Computer, Inc. All Rights
 * Reserved.
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * This file was modified by William Kent in 2017 to support the PureDarwin
 * project, and extensively modified by Zoe Knox in 2026 to support ravynOS.
 * This notice is included in support of clause 2.2(b) of the License.
 */

#ifndef _IOKIT_APPLEI386PLATFORM_H
#define _IOKIT_APPLEI386PLATFORM_H

#include <IOKit/acpi/IOACPIPlatformExpert.h>   // Apple abstract base (SDK)
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/acpi/IOACPITypes.h>

#include "ACPICPU.h"
#include "ACPIPCIBridge.h"
#include "PICShared.h"
#include "AppleAPIC.h"

#define PE_VERBOSE 1

struct RSDP
{
    uint8_t signature[8];
    uint8_t checksum;
    char OEMID[6];
    uint8_t revision;
    uint32_t rsdtAddress;

    // v.2
    uint32_t length;
    uint64_t xsdtAddress;
    uint8_t extChecksum;
    uint8_t reserved[3];
} __attribute__((packed));

struct XSDT
{
    uint8_t signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char OEMID[6];
    char OEMTableID[8];
    uint32_t OEMRevision;
    uint32_t creatorID;
    uint32_t creatorRevision;
    uint64_t tables[0];
} __attribute__((packed));

typedef struct {
    uint8_t type;
    uint8_t length;
} __attribute__((packed)) MADT_Record;

struct MADT
{
    uint8_t signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char OEMID[6];
    char OEMTableID[8];
    uint32_t OEMRevision;
    uint32_t creatorID;
    uint32_t creatorRevision;
    uint32_t lapicAddress;
    uint32_t flags;
    MADT_Record records[1];
} __attribute__((packed));


enum {
	kIRQAvailable   = 0,
	kIRQExclusive   = 1,
	kIRQSharable    = 2,
	kSystemIRQCount = 128
};

class ACPIPlatformExpert : public IOACPIPlatformExpert {
    OSDeclareDefaultStructors(ACPIPlatformExpert)
    /* Preserve Apple's vtable shape (SDK IOACPIPlatformExpert.h:144-175). */
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  0);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  1);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  2);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  3);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  4);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  5);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  6);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  7);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  8);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert,  9);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 10);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 11);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 12);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 13);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 14);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 15);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 16);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 17);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 18);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 19);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 20);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 21);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 22);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 23);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 24);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 25);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 26);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 27);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 28);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 29);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 30);
    OSMetaClassDeclareReservedUnused(ACPIPlatformExpert, 31);
    friend class IOACPIPlatformDevice;

 private:
    const char *RSDP_SIGNATURE = "RSD PTR";
    
    const OSSymbol *_interruptControllerName;
    OSArray * cpuArray = NULL;
    AppleAPIC * _apic = NULL;
    /* Raw tables from the XSDT, keyed by the four-byte ACPI signature.
     * getACPITableData() is the public accessor used by IOACPIPlatformDevice
     * (SDK: IOKit/acpi/IOACPIPlatformExpert.h); ravyn previously returned
     * NULL for every request. */
    OSDictionary * _acpiTables = NULL;

    /* E5: FADT event blocks (spec: ACPI 6.x section 4.8, FADT fields at
     * 0x2e/0x30/0x34/0x38/0x50/0x58/0x5c) and the map from an ACPI event to
     * the interrupt event source index returned to leaf kexts. */
    struct E5FADT {
        UInt16 sciInt;
        UInt32 smiCmd;
        UInt8  acpiEnable;
        UInt32 pm1aEvtBlk;
        UInt32 pm1aCntBlk;
        UInt8  pm1EvtLen;
        UInt32 gpe0Blk;
        UInt8  gpe0BlkLen;
        IOPhysicalAddress facsAddr;
        volatile UInt32 *globalLock;
        IOMemoryDescriptor *facsDesc;
        IOMemoryMap *facsMap;
        UInt32 lockSeq;
        bool   valid;
    } _e5FADT = {};
    bool _e5Verbose = false;
    enum { kE5MaxEventSources = 32 };
    struct E5EventSource {
        IOService *device;
        UInt32      number;
        bool        isGPE;
        bool        inUse;
    } _e5EventSources[kE5MaxEventSources] = {};
    unsigned _e5EventCount = 0;
    IOService * _e5SCINub = NULL;
    bool _e5SCIEnabled = false;
    UInt32 _e5SCICount = 0;
    /* SDK IOACPIPlatformExpert.h:108-119: address-space handlers registered
     * by leaf kexts; a NULL device key matches every caller of the platform
     * wide read/write methods (which carry no device argument). */
    struct E5SpaceHandler {
        IOACPIPlatformDevice *device;
        IOACPIAddressSpaceID  spaceID;
        IOACPIAddressSpaceHandler handler;
        void *context;
    } _e5SpaceHandlers[kE5MaxEventSources] = {};
    unsigned _e5SpaceHandlerCount = 0;

    void PE_Log(const char *fmt, ...);
    bool parseACPI(IOService *provider);
    bool cacheACPITable(const char *name, const void *bytes, UInt32 length);
    /* E5 test path: boot-arg "e5addr=1" exercises readAddressSpace/
     * writeAddressSpace against FADT PM_TMR_BLK, CMOS RTC and RSDP RAM. */
    void runAddressSpaceSelfTest(void);
    void runAddressSpaceHandlerSelfTest(void);
    void runGlobalLockSelfTest(void);
    bool e5CacheFADT(void);
    bool e5EnableSCI(void);
    void e5SetEventEnable(bool isGPE, UInt32 number, bool enable);
    void e5DispatchEvents(bool verbose);
    static void e5SCIHandler(OSObject *target, void *refCon,
                             IOService *nub, int source);
    void runGPESelfTest(void);
    /* Publish the SMBIOS type 1 UUID through XNU's IOPlatformUUID contract
     * (Apple: xnu-10.15.6/iokit/Kernel/IOPlatformExpert.cpp:1410-1414). */
    void publishPlatformUUID(void);
    void parseAPIC(void * table, IOService * nub);
    void parseFADT(void * table, IOService * nub);
    void parseMCFG(void * table, IOService * nub);
    static int handlePEHaltRestart(unsigned int type);
    IOService * createNub(OSDictionary *dict);
    bool compareNubName( const IOService * nub, OSString * name, OSString ** matched ) const;

protected:
    virtual SInt32 installDeviceInterruptForFixedEvent(IOService *device,
                                                       UInt32 fixedEvent);
    virtual SInt32 installDeviceInterruptForGPE(IOService *device,
                                                UInt32 gpeNumber,
                                                void *gpeBlockDevice,
                                                IOOptionBits options);

    virtual IOReturn acquireGlobalLock(IOService *client,
                                       UInt32 *lockToken,
                                       const mach_timespec_t *timeout);
    virtual void releaseGlobalLock(IOService *client,
                                   UInt32 lockToken);

    virtual IOReturn validateObject(IOACPIPlatformDevice *device,
                                    const OSSymbol *objectName);
    virtual IOReturn validateObject(IOACPIPlatformDevice *device,
                                    const char *objectName);

    virtual IOReturn evaluateObject(IOACPIPlatformDevice *device,
                                    const OSSymbol *objectName,
                                    OSObject **result,
                                    OSObject *params[],
                                    IOItemCount paramCount,
                                    IOOptionBits options);
    virtual IOReturn evaluateObject(IOACPIPlatformDevice *device,
                                    const char *objectName,
                                    OSObject **result,
                                    OSObject *params[],
                                    IOItemCount paramCount,
                                    IOOptionBits options);

    virtual const OSData *getACPITableData(const char *tableName,
                                           UInt32 tableInstance);

    virtual IOReturn registerAddressSpaceHandler(IOACPIPlatformDevice *device,
                                                 IOACPIAddressSpaceID spaceID,
                                                 IOACPIAddressSpaceHandler handler,
                                                 void *context,
                                                 IOOptionBits options);

    virtual void unregisterAddressSpaceHandler(IOACPIPlatformDevice *device,
                                               IOACPIAddressSpaceID spaceID,
                                               IOACPIAddressSpaceHandler handler,
                                               IOOptionBits options);

    virtual IOReturn readAddressSpace(UInt64 *value,
                                      IOACPIAddressSpaceID spaceID,
                                      IOACPIAddress address,
                                      UInt32 bitWidth,
                                      UInt32 bitOffset,
                                      IOOptionBits options);

    virtual IOReturn writeAddressSpace(UInt64 value,
                                       IOACPIAddressSpaceID spaceID,
                                       IOACPIAddress address,
                                       UInt32 bitWidth,
                                       UInt32 bitOffset,
                                       IOOptionBits options);

    virtual IOReturn setDevicePowerState(IOACPIPlatformDevice *device,
                                         UInt32 powerState);
    virtual IOReturn getDevicePowerState(IOACPIPlatformDevice *device,
                                         UInt32 *powerState);
    virtual IOReturn setDeviceWakeEnable(IOACPIPlatformDevice *device,
                                         bool enable);

    virtual const char * deleteList( void );

    /* The calendar clock: XNU's IOKitInitializeTime() reads it through the
     * platform expert, whose default returns 0 (boots started in 1970). */
    virtual long getGMTTimeOfDay( void ) APPLE_KEXT_OVERRIDE;
    virtual void setGMTTimeOfDay( long secs ) APPLE_KEXT_OVERRIDE;
    virtual const char * excludeList( void );

public:
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual bool init(OSDictionary *properties) APPLE_KEXT_OVERRIDE;
    virtual IOService *probe(IOService *provider, SInt32 *score) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual bool configure(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual bool matchNubWithPropertyTable(IOService *nub, OSDictionary *table);
    virtual bool setNubInterruptVectors(IOService *nub, const UInt32 vectors[], UInt32 vectorCount);
    virtual bool setNubInterruptVector(IOService *nub, UInt32 vector);
    virtual IOReturn callPlatformFunction(const OSSymbol *functionName, bool waitForFunction, void *param1, void *param2, void *param3, void *param4) APPLE_KEXT_OVERRIDE;
    virtual bool getModelName(char *name, int maxLengh) APPLE_KEXT_OVERRIDE;
    virtual bool getMachineName(char *name, int maxLength) APPLE_KEXT_OVERRIDE;
    virtual void setupAPIC(IOService *nub);
    IOReturn handleInterrupt(void *refCon, IOService *nub, int source);
};

#endif /* ! _IOKIT_APPLEI386PLATFORM_H */
