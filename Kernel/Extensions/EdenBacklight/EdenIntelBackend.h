/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenIntelBackend.h - read-only native PWM probe and safe duty writes for
 * Intel display devices using the rules ported from OpenBSD's i915
 * (MIT, commit 856edbca5f7bed896a9209757efa0ad078091b80).
 */

#ifndef _EDEN_INTEL_BACKEND_H
#define _EDEN_INTEL_BACKEND_H

#include <IOKit/IOTypes.h>

#include "EdenBacklightLogic.h"

class IOPCIDevice;
class IOMemoryMap;

class EdenIntelBackend
{
public:
    EdenIntelBackend();
    ~EdenIntelBackend();

    /* Read-only probe.  Returns true only when native PWM is safe to use. */
    bool probe(IOPCIDevice *pci);
    /* Map MMIO and revalidate the same read-only state for writes. */
    bool start(IOPCIDevice *pci);
    void stop();

    const eb_intel_info_t *info() const { return &fInfo; }
    const eb_intel_regs_t *regs() const { return &fRegs; }
    const eb_vbt_info_t *vbt() const { return &fVbt; }
    eb_platform_t platform() const { return fPlatform; }
    eb_intel_pch_t pch() const { return fPch; }
    eb_reason_t reason() const { return fReason; }
    bool isStarted() const { return fStarted; }
    bool needsFloorWrite() const;
    bool getLevel(UInt32 *level);
    bool setLevel(UInt32 level);

private:
    bool inspect(IOPCIDevice *pci, IOMemoryMap **outMap);
    bool readVbt(IOPCIDevice *pci);
    eb_intel_pch_t detectPch(IOPCIDevice *pci);
    void readFamilyRegs(volatile UInt8 *mmio, IOPCIDevice *pci,
                        eb_intel_family_t family, eb_intel_pch_t pch,
                        const eb_vbt_info_t *vbt, eb_intel_regs_t *regs);
    UInt32 requiredBarLength(eb_intel_family_t family) const;
    UInt32 dutyRegister(const eb_intel_info_t *info) const;
    UInt32 readRegAt(volatile UInt8 *mmio, UInt32 offset) const;
    void writeRegAt(volatile UInt8 *mmio, UInt32 offset, UInt32 value);
    UInt32 readReg(UInt32 offset) const;
    void writeReg(UInt32 offset, UInt32 value);

    IOPCIDevice *fProvider;
    IOMemoryMap *fMap;
    volatile UInt8 *fMmio;
    eb_platform_t fPlatform;
    eb_intel_pch_t fPch;
    eb_vbt_info_t fVbt;
    eb_intel_regs_t fRegs;
    eb_intel_info_t fInfo;
    eb_reason_t fReason;
    bool fStarted;
};

#endif /* _EDEN_INTEL_BACKEND_H */
