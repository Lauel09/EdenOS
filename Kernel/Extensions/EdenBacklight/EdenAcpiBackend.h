/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenAcpiBackend.h - vendor-independent ACPI video backlight back end.
 * Rules ported from OpenBSD acpivout.c rev 1.26 (ISC, Paul Irofti) and
 * FreeBSD acpi_video.c (BSD-2-Clause, Taku Yamamoto), with stricter Windows 8+
 * _BQC proof and readback/restore.  No x86-specific code.
 */

#ifndef _EDEN_ACPI_BACKEND_H
#define _EDEN_ACPI_BACKEND_H

#include <IOKit/IOTypes.h>

#include "EdenBacklightLogic.h"

class IOACPIPlatformDevice;

class EdenAcpiBackend
{
public:
    EdenAcpiBackend();
    ~EdenAcpiBackend();

    /* Read-only discovery and _BCL/_BQC evaluation. */
    bool probe();
    void stop();

    bool isReady() const { return fDevice != nullptr && fInfo.valid; }
    bool isWin8Plus() const { return fWin8Plus; }
    bool isVerified() const { return fVerified; }
    bool hasBqc() const { return fHasBqc; }
    bool needsFloorWrite() const { return fNeedsFloorWrite; }
    const eb_acpi_info_t *info() const { return &fInfo; }
    eb_reason_t reason() const { return fReason; }
    const char *path() const { return fPath; }
    IOACPIPlatformDevice *device() const { return fDevice; }

    bool verifyWin8Proof();
    bool getLevel(UInt32 *level);
    bool setLevel(UInt32 level);

private:
    bool discover();
    bool readBcl(IOACPIPlatformDevice *dev, eb_acpi_info_t *out);
    bool readBqcRaw(UInt32 *raw);
    bool writeBcm(UInt32 value);
    void selectBqcName(IOACPIPlatformDevice *dev, bool *hasBqc);
    bool finishBqc();
    bool evaluateDod(IOACPIPlatformDevice *dev, UInt32 *values,
                     size_t *count);
    UInt32 readAdr(IOACPIPlatformDevice *dev, bool *haveAdr);
    bool readActive(IOACPIPlatformDevice *dev);

    IOACPIPlatformDevice *fDevice;
    eb_acpi_info_t fInfo;
    eb_reason_t fReason;
    bool fWin8Plus;
    bool fHasBqc;
    bool fVerified;
    bool fNeedsFloorWrite;
    char fBqcName[8];
    char fPath[128];
};

#endif /* _EDEN_ACPI_BACKEND_H */
