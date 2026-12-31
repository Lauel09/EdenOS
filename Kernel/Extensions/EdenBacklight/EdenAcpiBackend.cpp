/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenAcpiBackend.cpp - ACPI video output discovery and guarded _BCM writes.
 *
 * Reference sources:
 *   - OpenBSD src sys/dev/acpi/acpivout.c rev 1.26 2024/04/13 (ISC,
 *     Copyright (c) 2009 Paul Irofti): _BCL package, _BQC clamp, _BCM, notify 0x85..0x89.
 *   - FreeBSD sys/dev/acpica/acpi_video.c, commit
 *     23ad750008374f8906f1afb68acc1d2a2a24a5c5 (BSD-2-Clause, Copyright
 *     (c) 2002-2003 Taku Yamamoto): _DOD/_ADR output matching, _DCS active state, _BCL levels,
 *     fallback to a direct _BCL child.
 * The Windows 8+ _BCM/_BQC proof, index-style _BQC, descending/duplicate
 * _BCL normalization and readback/restore are EdenOS additions.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <libkern/c++/OSContainers.h>

#include <uacpi/osi.h>

#include "EdenAcpiBackend.h"

static const size_t kMaxDevices = 512;
static const size_t kMaxCandidates = 32;

static bool isDirectChildPath(const char *parent, const char *child)
{
    size_t plen;

    if (!parent || !child)
        return false;
    plen = strlen(parent);
    if (strlen(child) <= plen + 1)
        return false;
    if (strncmp(parent, child, plen) != 0 || child[plen] != '.')
        return false;
    return strchr(child + plen + 1, '.') == nullptr;
}

EdenAcpiBackend::EdenAcpiBackend()
    : fDevice(nullptr), fReason(EB_REASON_NONE), fWin8Plus(false),
      fHasBqc(false), fVerified(false), fNeedsFloorWrite(false)
{
    memset(&fInfo, 0, sizeof(fInfo));
    fBqcName[0] = '\0';
    fPath[0] = '\0';
}

EdenAcpiBackend::~EdenAcpiBackend()
{
    stop();
}

void EdenAcpiBackend::stop()
{
    if (fDevice) {
        fDevice->release();
        fDevice = nullptr;
    }
    memset(&fInfo, 0, sizeof(fInfo));
    fReason = EB_REASON_NONE;
    fWin8Plus = false;
    fHasBqc = false;
    fVerified = false;
    fNeedsFloorWrite = false;
    fBqcName[0] = '\0';
    fPath[0] = '\0';
}

void EdenAcpiBackend::selectBqcName(IOACPIPlatformDevice *dev, bool *hasBqc)
{
    *hasBqc = false;
    fBqcName[0] = '\0';
    if (!dev)
        return;
    if (dev->validateObject("_BQC") == kIOReturnSuccess) {
        strlcpy(fBqcName, "_BQC", sizeof(fBqcName));
        *hasBqc = true;
    } else if (dev->validateObject("_BCQ") == kIOReturnSuccess) {
        strlcpy(fBqcName, "_BCQ", sizeof(fBqcName));
        *hasBqc = true;
    }
}

bool EdenAcpiBackend::evaluateDod(IOACPIPlatformDevice *dev, UInt32 *values,
                                  size_t *count)
{
    OSObject *obj = nullptr;
    OSArray *array;
    UInt32 n, i;

    if (!dev || !values || !count)
        return false;
    *count = 0;
    if (dev->evaluateObject("_DOD", &obj, nullptr, 0, 0) != kIOReturnSuccess ||
        !obj)
        return false;
    array = OSDynamicCast(OSArray, obj);
    if (!array) {
        obj->release();
        return false;
    }
    n = array->getCount();
    for (i = 0; i < n && *count < 64; i++) {
        OSNumber *num = OSDynamicCast(OSNumber, array->getObject(i));
        if (!num)
            continue;
        values[(*count)++] = (UInt32)num->unsigned64BitValue();
    }
    obj->release();
    return true;
}

UInt32 EdenAcpiBackend::readAdr(IOACPIPlatformDevice *dev, bool *haveAdr)
{
    OSNumber *num;
    UInt64 value = 0;

    if (haveAdr)
        *haveAdr = false;
    if (!dev)
        return 0;
    num = OSDynamicCast(OSNumber, dev->getProperty("_ADR"));
    if (num) {
        if (haveAdr)
            *haveAdr = true;
        return (UInt32)num->unsigned64BitValue();
    }
    if (dev->evaluateInteger("_ADR", &value) == kIOReturnSuccess) {
        if (haveAdr)
            *haveAdr = true;
        return (UInt32)value;
    }
    return 0;
}

bool EdenAcpiBackend::readActive(IOACPIPlatformDevice *dev)
{
    UInt32 dcs = 0;

    if (!dev)
        return false;
    if (dev->evaluateInteger("_DCS", &dcs) != kIOReturnSuccess)
        return true;
    return (dcs & 0x2U) != 0;
}

bool EdenAcpiBackend::readBcl(IOACPIPlatformDevice *dev,
                              eb_acpi_info_t *out)
{
    OSObject *obj = nullptr;
    OSArray *array;
    int64_t raw[EB_ACPI_MAX_LEVELS + 2];
    UInt32 count, i;

    if (!out)
        return false;
    memset(out, 0, sizeof(*out));
    out->reason = EB_REASON_ACPI_BCL_BAD_TYPE;
    if (!dev)
        return false;
    if (dev->evaluateObject("_BCL", &obj, nullptr, 0, 0) != kIOReturnSuccess ||
        !obj)
        return false;
    array = OSDynamicCast(OSArray, obj);
    if (!array) {
        obj->release();
        return false;
    }
    count = array->getCount();
    if (count < 2) {
        obj->release();
        out->reason = EB_REASON_ACPI_BCL_TOO_SHORT;
        return false;
    }
    if (count > EB_ACPI_MAX_LEVELS + 2) {
        obj->release();
        out->reason = EB_REASON_ACPI_BCL_BAD_TYPE;
        return false;
    }
    for (i = 0; i < count; i++) {
        OSNumber *num = OSDynamicCast(OSNumber, array->getObject(i));
        UInt64 value;
        if (!num) {
            obj->release();
            out->reason = EB_REASON_ACPI_BCL_BAD_TYPE;
            return false;
        }
        value = num->unsigned64BitValue();
        if (value > EB_ACPI_VALUE_MAX) {
            obj->release();
            out->reason = EB_REASON_ACPI_BCL_BAD_LEVEL;
            return false;
        }
        raw[i] = (int64_t)value;
    }
    obj->release();
    *out = eb_acpi_parse_bcl(raw, count);
    return out->valid;
}

bool EdenAcpiBackend::readBqcRaw(UInt32 *raw)
{
    if (!fDevice || !fHasBqc || fBqcName[0] == '\0' || !raw)
        return false;
    return fDevice->evaluateInteger(fBqcName, raw) == kIOReturnSuccess;
}

bool EdenAcpiBackend::writeBcm(UInt32 value)
{
    OSNumber *num;
    OSObject *params[1];
    IOReturn err;

    if (!fDevice)
        return false;
    num = OSNumber::withNumber((UInt64)value, 32);
    if (!num)
        return false;
    params[0] = num;
    err = fDevice->evaluateObject("_BCM", nullptr, params, 1, 0);
    num->release();
    return err == kIOReturnSuccess;
}

bool EdenAcpiBackend::discover()
{
    OSDictionary *matching = IOService::serviceMatching("IOACPIPlatformDevice");
    OSIterator *iter = matching ? IOService::getMatchingServices(matching) : nullptr;
    OSArray *devices = nullptr;
    OSArray *paths = nullptr;
    eb_acpi_candidate_t candidates[kMaxCandidates];
    unsigned int nodeIndex[kMaxCandidates];
    size_t candidateCount = 0;
    eb_reason_t lastReason = EB_REASON_ACPI_NO_ADAPTER;
    bool result = false;
    bool foundAdapter = false;
    UInt32 i;

    if (matching)
        matching->release();
    if (!iter) {
        fReason = EB_REASON_ACPI_NO_ADAPTER;
        return false;
    }
    devices = OSArray::withCapacity(64);
    paths = OSArray::withCapacity(64);
    if (!devices || !paths)
        goto out_iter;
    {
        OSObject *obj;
        while ((obj = iter->getNextObject())) {
            IOACPIPlatformDevice *dev = OSDynamicCast(IOACPIPlatformDevice, obj);
            OSObject *pathObj;
            OSString *path;
            if (!dev)
                continue;
            pathObj = dev->copyProperty("acpi-path");
            path = OSDynamicCast(OSString, pathObj);
            if (!path) {
                if (pathObj)
                    pathObj->release();
                continue;
            }
            if (devices->getCount() >= kMaxDevices ||
                paths->getCount() >= kMaxDevices) {
                pathObj->release();
                break;
            }
            devices->setObject(dev);
            paths->setObject(path);
            pathObj->release();
        }
    }
    iter->release();
    iter = nullptr;

    memset(candidates, 0, sizeof(candidates));
    if (devices->getCount() > 0) {
        for (i = 0; i < devices->getCount(); i++) {
            IOACPIPlatformDevice *adapter =
                OSDynamicCast(IOACPIPlatformDevice, devices->getObject(i));
            OSString *adapterPathObj =
                OSDynamicCast(OSString, paths->getObject(i));
            const char *adapterPath;
            UInt32 dod[64];
            size_t dodCount = 0;
            bool matchedDod = false;
            UInt32 j;

            if (!adapter || !adapterPathObj)
                continue;
            if (adapter->validateObject("_DOD") != kIOReturnSuccess)
                continue;
            foundAdapter = true;
            if (!evaluateDod(adapter, dod, &dodCount))
                continue;
            adapterPath = adapterPathObj->getCStringNoCopy();

            for (j = 0; j < devices->getCount(); j++) {
                IOACPIPlatformDevice *child;
                OSString *childPathObj;
                const char *childPath;
                bool haveAdr = false;
                UInt32 adr, dodValue = 0;
                bool inDod = false;
                size_t k;

                if (j == i)
                    continue;
                child = OSDynamicCast(IOACPIPlatformDevice,
                                      devices->getObject(j));
                childPathObj = OSDynamicCast(OSString, paths->getObject(j));
                if (!child || !childPathObj)
                    continue;
                childPath = childPathObj->getCStringNoCopy();
                if (!isDirectChildPath(adapterPath, childPath))
                    continue;
                adr = readAdr(child, &haveAdr);
                for (k = 0; k < dodCount; k++) {
                    if ((dod[k] & 0xFFFFU) == (adr & 0xFFFFU)) {
                        inDod = true;
                        dodValue = dod[k];
                        break;
                    }
                }
                if (!inDod)
                    continue;
                matchedDod = true;
                if (child->validateObject("_BCL") != kIOReturnSuccess ||
                    child->validateObject("_BCM") != kIOReturnSuccess)
                    continue;
                if (candidateCount >= kMaxCandidates)
                    continue;
                candidates[candidateCount].adapter_index = i;
                candidates[candidateCount].adr = dodValue;
                candidates[candidateCount].active = readActive(child);
                candidates[candidateCount].has_bcl = true;
                candidates[candidateCount].has_bcm = true;
                candidates[candidateCount].in_dod = true;
                nodeIndex[candidateCount] = j;
                candidateCount++;
            }

            if (!matchedDod) {
                for (j = 0; j < devices->getCount(); j++) {
                    IOACPIPlatformDevice *child;
                    OSString *childPathObj;
                    const char *childPath;
                    bool haveAdr = false;
                    UInt32 adr;

                    if (j == i)
                        continue;
                    child = OSDynamicCast(IOACPIPlatformDevice,
                                          devices->getObject(j));
                    childPathObj =
                        OSDynamicCast(OSString, paths->getObject(j));
                    if (!child || !childPathObj)
                        continue;
                    childPath = childPathObj->getCStringNoCopy();
                    if (!isDirectChildPath(adapterPath, childPath))
                        continue;
                    if (child->validateObject("_BCL") != kIOReturnSuccess ||
                        child->validateObject("_BCM") != kIOReturnSuccess)
                        continue;
                    if (candidateCount >= kMaxCandidates)
                        break;
                    adr = readAdr(child, &haveAdr);
                    candidates[candidateCount].adapter_index = i;
                    candidates[candidateCount].adr =
                        0x0400U | (adr & 0x000FU);
                    candidates[candidateCount].active = readActive(child);
                    candidates[candidateCount].has_bcl = true;
                    candidates[candidateCount].has_bcm = true;
                    candidates[candidateCount].in_dod = false;
                    nodeIndex[candidateCount] = j;
                    candidateCount++;
                    break;
                }
            }
        }
    }

    if (candidateCount == 0) {
        fReason = foundAdapter ? EB_REASON_ACPI_NO_OUTPUT
                               : EB_REASON_ACPI_NO_ADAPTER;
        goto out_arrays;
    }
    lastReason = EB_REASON_ACPI_NO_OUTPUT;

    for (;;) {
        int picked = eb_acpi_pick_output(candidates, candidateCount);
        IOACPIPlatformDevice *dev;
        OSString *pathObj;
        eb_acpi_info_t info;
        bool hasBqc = false;
        UInt32 raw = 0;

        if (picked < 0) {
            fReason = lastReason;
            goto out_arrays;
        }
        dev = OSDynamicCast(IOACPIPlatformDevice,
                            devices->getObject(nodeIndex[picked]));
        pathObj = OSDynamicCast(OSString, paths->getObject(nodeIndex[picked]));
        if (!dev || !pathObj) {
            candidates[picked].has_bcl = false;
            lastReason = EB_REASON_ACPI_NO_OUTPUT;
            continue;
        }
        if (!readBcl(dev, &info)) {
            lastReason = info.reason;
            candidates[picked].has_bcl = false;
            continue;
        }

        selectBqcName(dev, &hasBqc);
        if (hasBqc) {
            if (dev->evaluateInteger(fBqcName, &raw) != kIOReturnSuccess) {
                lastReason = EB_REASON_ACPI_BQC_INVALID;
                candidates[picked].has_bcl = false;
                continue;
            }
            if (!eb_acpi_apply_bqc(&info, true, raw, fWin8Plus)) {
                lastReason = info.reason;
                if (lastReason == EB_REASON_ACPI_BQC_MISSING_WIN8) {
                    IOLog("EdenBacklight: ACPI %s missing _BQC/_BCQ on Windows 8+ firmware\n",
                          pathObj->getCStringNoCopy());
                }
                candidates[picked].has_bcl = false;
                continue;
            }
        } else if (!eb_acpi_apply_bqc(&info, false, 0, fWin8Plus)) {
            lastReason = info.reason;
            if (lastReason == EB_REASON_ACPI_BQC_MISSING_WIN8) {
                IOLog("EdenBacklight: ACPI %s missing _BQC/_BCQ on Windows 8+ firmware\n",
                      pathObj->getCStringNoCopy());
            }
            candidates[picked].has_bcl = false;
            continue;
        }

        fDevice = dev;
        fDevice->retain();
        fInfo = info;
        fHasBqc = hasBqc;
        fVerified = false;
        fNeedsFloorWrite = hasBqc && eb_acpi_bqc_below_min(&info, raw);
        strlcpy(fPath, pathObj->getCStringNoCopy(), sizeof(fPath));
        fReason = EB_REASON_ACPI_OK;
        result = true;
        break;
    }

out_arrays:
    if (devices)
        devices->release();
    if (paths)
        paths->release();
    return result;

out_iter:
    if (devices)
        devices->release();
    if (paths)
        paths->release();
    if (iter)
        iter->release();
    fReason = EB_REASON_ACPI_NO_ADAPTER;
    return false;
}

bool EdenAcpiBackend::probe()
{
    stop();
    fWin8Plus = (uacpi_latest_queried_vendor_interface() >=
                 UACPI_VENDOR_INTERFACE_WINDOWS_8);
    fReason = EB_REASON_ACPI_NO_ADAPTER;
    if (!discover())
        return false;
    return true;
}

bool EdenAcpiBackend::verifyWin8Proof()
{
    UInt32 oldValue = 0, probeValue = 0;
    UInt32 raw = 0, restoredRaw = 0;
    bool readProbe = false;
    bool restored = false;
    eb_reason_t restoreResolve = EB_REASON_ACPI_BQC_INVALID;

    if (!fDevice || !fInfo.valid) {
        fReason = EB_REASON_ACPI_NOT_VALIDATED;
        return false;
    }
    if (!fWin8Plus) {
        fVerified = true;
        fReason = EB_REASON_ACPI_OK;
        return true;
    }
    if (!fHasBqc) {
        IOLog("EdenBacklight: ACPI %s missing _BQC/_BCQ on Windows 8+ firmware; rejecting ACPI\n",
              fPath);
        fReason = EB_REASON_ACPI_BQC_MISSING_WIN8;
        return false;
    }
    if (!eb_acpi_probe_plan(&fInfo, &oldValue, &probeValue)) {
        fReason = EB_REASON_ACPI_VERIFY_FAILED;
        return false;
    }

    if (!writeBcm(probeValue)) {
        IOLog("EdenBacklight: ACPI Windows 8 proof _BCM(%u) failed on %s\n",
              (unsigned)probeValue, fPath);
        fReason = EB_REASON_ACPI_BCM_FAILED;
        return false;
    }
    readProbe = readBqcRaw(&raw);
    if (!readProbe || !eb_acpi_verify_value(&fInfo, raw, probeValue)) {
        restored = writeBcm(oldValue);
        if (restored)
            restored = readBqcRaw(&restoredRaw) &&
                       eb_acpi_verify_value(&fInfo, restoredRaw, oldValue);
        IOLog("EdenBacklight: ACPI Windows 8 proof failed on %s: wrote=%u read=%u restored=%s\n",
              fPath, (unsigned)probeValue, (unsigned)raw,
              restored ? "yes" : "no");
        fReason = readProbe ? EB_REASON_ACPI_BQC_NOT_CHANGED
                            : EB_REASON_ACPI_BQC_INVALID;
        return false;
    }

    if (!writeBcm(oldValue)) {
        IOLog("EdenBacklight: ACPI Windows 8 proof restore _BCM(%u) failed on %s\n",
              (unsigned)oldValue, fPath);
        fReason = EB_REASON_ACPI_BCM_FAILED;
        return false;
    }
    if (!readBqcRaw(&restoredRaw) ||
        !eb_acpi_verify_value(&fInfo, restoredRaw, oldValue)) {
        IOLog("EdenBacklight: ACPI Windows 8 proof restore readback failed on %s: wanted=%u raw=%u\n",
              fPath, (unsigned)oldValue, (unsigned)restoredRaw);
        fReason = EB_REASON_ACPI_VERIFY_FAILED;
        return false;
    }
    restoreResolve = eb_acpi_resolve_bqc(&fInfo, restoredRaw, &oldValue, nullptr,
                                         nullptr);
    if (restoreResolve == EB_REASON_ACPI_OK &&
        eb_acpi_verify_value(&fInfo, restoredRaw, oldValue)) {
        fInfo.raw_bqc = restoredRaw;
        fInfo.current_value = eb_acpi_clamp_value(&fInfo, oldValue);
        fInfo.current_level =
            eb_acpi_value_to_level(&fInfo, fInfo.current_value);
    }
    fVerified = true;
    fReason = EB_REASON_ACPI_OK;
    return true;
}

bool EdenAcpiBackend::getLevel(UInt32 *level)
{
    UInt32 raw = 0;
    uint32_t value = 0;

    if (!fDevice || !fInfo.valid || !level)
        return false;
    if (!fHasBqc) {
        *level = fInfo.current_level;
        return true;
    }
    if (!readBqcRaw(&raw))
        return false;
    if (eb_acpi_resolve_bqc(&fInfo, raw, &value, nullptr, nullptr) !=
        EB_REASON_ACPI_OK)
        return false;
    value = eb_acpi_clamp_value(&fInfo, value);
    *level = eb_acpi_value_to_level(&fInfo, value);
    return true;
}

bool EdenAcpiBackend::setLevel(UInt32 level)
{
    UInt32 target;
    UInt32 oldValue;

    if (!fDevice || !fInfo.valid || !fVerified)
        return false;
    level = eb_clamp_level(level);
    target = eb_acpi_level_to_value(&fInfo, level);
    if (target < fInfo.min_level)
        target = fInfo.min_level;
    if (target > fInfo.max_level)
        target = fInfo.max_level;
    oldValue = fInfo.current_value;

    if (fHasBqc) {
        UInt32 raw = 0;
        uint32_t value = 0;
        if (!readBqcRaw(&raw) ||
            eb_acpi_resolve_bqc_raw(&fInfo, raw, &value, nullptr, nullptr) !=
                EB_REASON_ACPI_OK) {
            IOLog("EdenBacklight: ACPI %s _BQC read failed before _BCM\n", fPath);
            fReason = EB_REASON_ACPI_BQC_INVALID;
            return false;
        }
        oldValue = value;
    } else {
        oldValue = eb_acpi_snap(&fInfo, oldValue);
        if (oldValue < fInfo.min_level)
            oldValue = fInfo.min_level;
        if (oldValue > fInfo.max_level)
            oldValue = fInfo.max_level;
    }

    if (target == oldValue) {
        fInfo.current_value = eb_acpi_clamp_value(&fInfo, target);
        fInfo.current_level = eb_acpi_value_to_level(&fInfo, target);
        fNeedsFloorWrite = false;
        fReason = EB_REASON_ACPI_OK;
        return true;
    }

    if (!writeBcm(target)) {
        IOLog("EdenBacklight: ACPI %s _BCM(%u) failed\n", fPath,
              (unsigned)target);
        fReason = EB_REASON_ACPI_BCM_FAILED;
        return false;
    }

    if (fHasBqc) {
        UInt32 raw = 0;
        uint32_t value = 0;
        if (!readBqcRaw(&raw) ||
            eb_acpi_resolve_bqc(&fInfo, raw, &value, nullptr, nullptr) !=
                EB_REASON_ACPI_OK ||
            !eb_acpi_verify_value(&fInfo, raw, target)) {
            bool restored = writeBcm(oldValue);
            UInt32 restoredRaw = 0;
            bool restoredRead =
                restored && readBqcRaw(&restoredRaw) &&
                eb_acpi_verify_value(&fInfo, restoredRaw, oldValue);
            IOLog("EdenBacklight: ACPI %s _BCM/_BQC verification failed: wanted=%u raw=%u restored=%s\n",
                  fPath, (unsigned)target, (unsigned)raw,
                  restoredRead ? "yes" : "no");
            fReason = EB_REASON_ACPI_VERIFY_FAILED;
            if (restoredRead) {
                UInt32 rv = 0;
                if (eb_acpi_resolve_bqc(&fInfo, restoredRaw, &rv, nullptr,
                                        nullptr) == EB_REASON_ACPI_OK) {
                    rv = eb_acpi_clamp_value(&fInfo, rv);
                    fInfo.raw_bqc = restoredRaw;
                    fInfo.current_value = rv;
                    fInfo.current_level =
                        eb_acpi_value_to_level(&fInfo, rv);
                }
            }
            return false;
        }
        value = eb_acpi_clamp_value(&fInfo, value);
        fInfo.raw_bqc = raw;
        fInfo.current_value = value;
        fInfo.current_level = eb_acpi_value_to_level(&fInfo, value);
    } else {
        fInfo.raw_bqc = target;
        fInfo.current_value = target;
        fInfo.current_level = eb_acpi_value_to_level(&fInfo, target);
    }
    fNeedsFloorWrite = false;
    fReason = EB_REASON_ACPI_OK;
    return true;
}
