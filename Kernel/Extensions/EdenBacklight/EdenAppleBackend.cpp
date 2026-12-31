/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenAppleBackend.cpp -- Clean-room MacBook gmux & Apple Silicon DT/SMC
 * backlight discovery backend.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <libkern/c++/OSContainers.h>

#include "EdenAppleBackend.h"

EdenAppleBackend::EdenAppleBackend()
    : fNode(nullptr), fReason(EB_REASON_NONE)
{
    memset(&fInfo, 0, sizeof(fInfo));
    memset(&fGmux, 0, sizeof(fGmux));
}

EdenAppleBackend::~EdenAppleBackend()
{
    stop();
}

void EdenAppleBackend::stop()
{
    if (fNode) {
        fNode->release();
        fNode = nullptr;
    }
    memset(&fInfo, 0, sizeof(fInfo));
    memset(&fGmux, 0, sizeof(fGmux));
    fReason = EB_REASON_NONE;
}

bool EdenAppleBackend::readU32Prop(IOService *svc, const char *name, UInt32 *outValue)
{
    if (!svc || !name || !outValue)
        return false;
    OSObject *obj = svc->copyProperty(name);
    if (!obj)
        return false;
    bool ok = false;
    if (OSNumber *num = OSDynamicCast(OSNumber, obj)) {
        *outValue = num->unsigned32BitValue();
        ok = true;
    } else if (OSData *data = OSDynamicCast(OSData, obj)) {
        if (data->getLength() == 4) {
            const uint8_t *b = (const uint8_t *)data->getBytesNoCopy();
            if (b) {
                /* DeviceTree integers are big-endian cells. */
                *outValue = ((UInt32)b[0] << 24) | ((UInt32)b[1] << 16) |
                            ((UInt32)b[2] << 8) | (UInt32)b[3];
                ok = true;
            }
        }
    }
    obj->release();
    return ok;
}

bool EdenAppleBackend::probeGmux()
{
    memset(&fGmux, 0, sizeof(fGmux));
    OSDictionary *matching = IOService::serviceMatching("IOACPIPlatformDevice");
    if (!matching)
        return false;
    OSIterator *iter = IOService::getMatchingServices(matching);
    matching->release();
    if (!iter)
        return false;

    OSObject *obj;
    while ((obj = iter->getNextObject())) {
        IOService *dev = OSDynamicCast(IOService, obj);
        if (!dev)
            continue;
        OSObject *nameObj = dev->copyProperty("name");
        OSString *nameStr = OSDynamicCast(OSString, nameObj);
        OSData *nameData = OSDynamicCast(OSData, nameObj);
        bool isGmux = false;
        if (nameStr && strcmp(nameStr->getCStringNoCopy(), EB_APPLE_GMUX_HID) == 0)
            isGmux = true;
        else if (nameData && nameData->getLength() >= 7 &&
                 memcmp(nameData->getBytesNoCopy(), EB_APPLE_GMUX_HID, 7) == 0)
            isGmux = true;
        if (nameObj)
            nameObj->release();
        if (!isGmux)
            continue;

        fGmux.present = true;
        (void)readU32Prop(dev, "gmux-version-major", &fGmux.version_major);
        (void)readU32Prop(dev, "gmux-version-minor", &fGmux.version_minor);
        (void)readU32Prop(dev, "gmux-max-brightness", &fGmux.max_brightness);
        if (!readU32Prop(dev, "gmux-switch-display", &fGmux.switch_display))
            fGmux.switch_display = 1U;
        fGmux.owns_backlight = (fGmux.max_brightness > 0U);
        break;
    }
    iter->release();
    return fGmux.present;
}

bool EdenAppleBackend::probeAppleDt()
{
    OSDictionary *matching = IOService::serviceMatching("IOPlatformDevice");
    if (!matching) {
        fReason = EB_REASON_APPLE_NO_NODE;
        return false;
    }
    OSIterator *iter = IOService::getMatchingServices(matching);
    matching->release();
    if (!iter) {
        fReason = EB_REASON_APPLE_NO_NODE;
        return false;
    }

    bool hasSmc = false;
    IOService *candidate = nullptr;
    eb_apple_compat_kind_t candidateKind = EB_APPLE_COMPAT_NONE;

    OSObject *obj;
    while ((obj = iter->getNextObject())) {
        IOService *dev = OSDynamicCast(IOService, obj);
        if (!dev)
            continue;
        OSObject *compatObj = dev->copyProperty("compatible");
        if (!compatObj)
            continue;

        eb_apple_compat_kind_t matched = EB_APPLE_COMPAT_NONE;
        if (OSData *compatData = OSDynamicCast(OSData, compatObj)) {
            const char *p = (const char *)compatData->getBytesNoCopy();
            unsigned int len = compatData->getLength();
            unsigned int off = 0;
            while (p && off < len) {
                size_t slen = strnlen(p + off, len - off);
                if (slen == 0)
                    break;
                eb_apple_compat_kind_t k = eb_apple_match_compatible(p + off);
                if (k == EB_APPLE_COMPAT_SMC)
                    hasSmc = true;
                else if (k != EB_APPLE_COMPAT_NONE && matched == EB_APPLE_COMPAT_NONE)
                    matched = k;
                off += (unsigned int)slen + 1U;
            }
        } else if (OSString *compatStr = OSDynamicCast(OSString, compatObj)) {
            eb_apple_compat_kind_t k = eb_apple_match_compatible(compatStr->getCStringNoCopy());
            if (k == EB_APPLE_COMPAT_SMC)
                hasSmc = true;
            else
                matched = k;
        }
        compatObj->release();

        if (matched != EB_APPLE_COMPAT_NONE && !candidate) {
            candidate = dev;
            candidate->retain();
            candidateKind = matched;
        }
    }
    iter->release();

    if (!candidate) {
        fReason = EB_REASON_APPLE_NO_NODE;
        return false;
    }

    eb_apple_dt_info_t raw;
    memset(&raw, 0, sizeof(raw));
    raw.kind = candidateKind;
    raw.has_smc = hasSmc;

    UInt32 maxVal = 0, minVal = 0, curVal = 0;
    bool hasMax = readU32Prop(candidate, "max-brightness", &maxVal);
    bool hasMin = readU32Prop(candidate, "min-brightness", &minVal);
    bool hasCur = readU32Prop(candidate, "backlight-level", &curVal) ||
                  readU32Prop(candidate, "default-brightness-level", &curVal);
    if (hasMax) {
        raw.has_brightness_prop = true;
        raw.min_raw = hasMin ? minVal : 0U;
        raw.max_raw = maxVal;
        raw.current_raw = hasCur ? curVal : maxVal;
    }

    eb_apple_dt_info_t validated;
    eb_reason_t reason = EB_REASON_NONE;
    if (!eb_apple_dt_validate(&raw, &validated, &reason)) {
        candidate->release();
        fReason = reason;
        return false;
    }

    fNode = candidate;
    fInfo = validated;
    fReason = reason;
    return true;
}

bool EdenAppleBackend::probe()
{
    stop();
    (void)probeGmux();
    return probeAppleDt();
}

bool EdenAppleBackend::getLevel(UInt32 *level)
{
    if (!level || !fInfo.valid || !fNode)
        return false;
    UInt32 raw = fInfo.current_raw;
    (void)readU32Prop(fNode, "backlight-level", &raw);
    fInfo.current_raw = raw;
    *level = eb_apple_raw_to_level(&fInfo, raw);
    return true;
}

bool EdenAppleBackend::setLevel(UInt32 level)
{
    if (!fInfo.valid || !fNode)
        return false;
    /* Updates the DT backlight node property only when the active Apple node
     * actually exposes a validated brightness range; hardware DCP/SMC mailbox
     * transport plugs in here when AppleSilicon DCP/SMC kexts attach. */
    UInt32 raw = eb_apple_level_to_raw(&fInfo, level);
    if (!fNode->setProperty("backlight-level", (unsigned long long)raw, 32))
        return false;
    fInfo.current_raw = raw;
    return true;
}
