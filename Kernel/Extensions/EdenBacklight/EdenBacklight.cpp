/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenBacklight.cpp - core brightness handler for issue #415/#437.
 *
 * Native Intel PWM rules and definitions come from OpenBSD's i915 display
 * code (intel_backlight.c, intel_backlight_regs.h, intel_bios.c,
 * intel_vbt_defs.h, intel_opregion.c, intel_pch.c, pciids.h; MIT, Intel,
 * commit 856edbca5f7bed896a9209757efa0ad078091b80; MIT, Copyright (c) 2021
 * Intel Corporation).  ACPI video behaviour follows OpenBSD
 * sys/dev/acpi/acpivout.c rev 1.26 (ISC, Copyright (c) 2009 Paul Irofti) and
 * FreeBSD sys/dev/acpica/acpi_video.c (BSD-2-Clause, Copyright (c) 2002-2003
 * Taku Yamamoto).
 * Windows 8+ proof and write safety checks are stricter than those sources.
 *
 * The core owns the 0..100 level, the 5% floor through the back ends, locks,
 * cached/saved level, the IODisplay brightness parameter, method choice,
 * key/ACPI notification dedupe and exactly-one-backlight attachment.  It never
 * dims in software and never enables/disables a controller or changes its
 * frequency.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/graphics/IOGraphicsBrightness.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <libkern/OSAtomic.h>
#include <libkern/c++/OSContainers.h>
#include <kern/clock.h>
#include <kern/thread_call.h>

#include "EdenBacklight.h"

static volatile SInt32 gEdenBacklightClaimed = 0;

static UInt64 ebNowMs(void)
{
    AbsoluteTime now = 0;
    UInt64 ns = 0;
    clock_get_uptime(&now);
    absolutetime_to_nanoseconds(now, &ns);
    return ns / 1000000ULL;
}

static bool ebPciIsDisplay(IOPCIDevice *pci)
{
    UInt32 classRev;
    if (!pci)
        return false;
    classRev = pci->configRead32(kIOPCIConfigRevisionID);
    return ((classRev >> 24) & 0xFFU) == 0x03U;
}

static bool ebAnyIntelDisplay(void)
{
    OSDictionary *matching = IOService::serviceMatching("IOPCIDevice");
    OSIterator *iter = matching ? IOService::getMatchingServices(matching) : nullptr;
    bool found = false;

    if (matching)
        matching->release();
    if (!iter)
        return false;
    OSObject *obj;
    while ((obj = iter->getNextObject())) {
        IOPCIDevice *dev = OSDynamicCast(IOPCIDevice, obj);
        if (!dev)
            continue;
        if (dev->configRead16(kIOPCIConfigVendorID) == EB_PCI_VENDOR_INTEL &&
            ebPciIsDisplay(dev)) {
            found = true;
            break;
        }
    }
    iter->release();
    return found;
}

#undef super
#define super IODisplayParameterHandler

OSDefineMetaClassAndStructors(EdenBacklight, IODisplayParameterHandler)

IOService *EdenBacklight::probe(IOService *provider, SInt32 *score)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);

    if (!pci || !ebPciIsDisplay(pci))
        return nullptr;
    if (pci->configRead16(kIOPCIConfigVendorID) == EB_PCI_VENDOR_INTEL) {
        if (score)
            *score = 5500;
        return this;
    }
    /* A non-Intel GPU must not take the backlight when an Intel panel exists. */
    if (ebAnyIntelDisplay())
        return nullptr;
    if (score)
        *score = 4800;
    return this;
}

void EdenBacklight::releaseClaim()
{
    if (fClaimed) {
        (void)OSCompareAndSwap(1, 0, &gEdenBacklightClaimed);
        fClaimed = false;
    }
}

bool EdenBacklight::writeLevel(UInt32 level)
{
    if (fMethod == EB_METHOD_APPLE_DT)
        return fApple.setLevel(level);
    if (fMethod == EB_METHOD_INTEL)
        return fIntel.setLevel(level);
    if (fMethod == EB_METHOD_ACPI)
        return fAcpi.setLevel(level);
    return false;
}

void EdenBacklight::updateLevelProperty(UInt32 level)
{
    setProperty("backlight-level", (unsigned long long)level, 32);
    if (fMethod == EB_METHOD_ACPI) {
        setProperty("backlight-acpi-bqc",
                    (unsigned long long)fAcpi.info()->raw_bqc, 32);
    }
}

void EdenBacklight::syncDisplayParameter(UInt32 level)
{
    IODisplay *display;
    OSObject *prop;
    OSDictionary *dict;
    OSDictionary *oldDict;
    bool ok;

    IOLockLock(fLock);
    display = fDisplay;
    if (display)
        display->retain();
    IOLockUnlock(fLock);
    if (!display)
        return;
    prop = display->copyProperty(gIODisplayParametersKey);
    oldDict = OSDynamicCast(OSDictionary, prop);
    dict = oldDict ? OSDictionary::withDictionary(oldDict)
                   : OSDictionary::withCapacity(4);
    if (prop)
        prop->release();
    if (!dict) {
        display->release();
        return;
    }
    ok = IODisplay::setParameter(dict, gIODisplayBrightnessKey, (SInt32)level);
    if (ok)
        display->setProperty(gIODisplayParametersKey, dict);
    dict->release();
    display->release();
}

void EdenBacklight::publishProperties()
{
    UInt32 level = 0;
    const eb_intel_regs_t *r = fIntel.regs();
    const eb_intel_info_t *ii = fIntel.info();
    UInt32 ctl0 = 0, freq0 = 0, duty0 = 0;
    UInt32 ctl1 = 0, freq1 = 0, duty1 = 0;

    if (fLock) {
        IOLockLock(fLock);
        level = fCurrentLevel;
        IOLockUnlock(fLock);
    }
    if (r) {
        if (ii && (ii->family == EB_INTEL_FAMILY_BXT ||
                   ii->family == EB_INTEL_FAMILY_CNP)) {
            ctl0 = r->bxt_ctl[0];
            freq0 = r->bxt_freq[0];
            duty0 = r->bxt_duty[0];
            ctl1 = r->bxt_ctl[1];
            freq1 = r->bxt_freq[1];
            duty1 = r->bxt_duty[1];
        } else if (ii && ii->family == EB_INTEL_FAMILY_VLV) {
            ctl0 = r->vlv_ctl2[0];
            freq0 = (r->vlv_ctl[0] >> 16) & 0xFFFFU;
            duty0 = r->vlv_ctl[0] & 0xFFFFU;
            ctl1 = r->vlv_ctl2[1];
            freq1 = (r->vlv_ctl[1] >> 16) & 0xFFFFU;
            duty1 = r->vlv_ctl[1] & 0xFFFFU;
        } else if (ii && (ii->family == EB_INTEL_FAMILY_PCH ||
                          ii->family == EB_INTEL_FAMILY_LPT ||
                          ii->family == EB_INTEL_FAMILY_SPT)) {
            ctl0 = r->pch_ctl1;
            freq0 = (r->pch_ctl2 >> 16) & 0xFFFFU;
            duty0 = (ii->family == EB_INTEL_FAMILY_PCH)
                        ? (r->cpu_ctl & 0xFFFFU)
                        : (r->pch_ctl2 & 0xFFFFU);
        } else if (ii && (ii->family == EB_INTEL_FAMILY_I9XX ||
                          ii->family == EB_INTEL_FAMILY_I965)) {
            if (ii->family == EB_INTEL_FAMILY_I965) {
                ctl0 = r->pwm_ctl2;
                freq0 = (r->pwm_ctl >> 16) & 0xFFFFU;
                duty0 = r->pwm_ctl & 0xFFFFU;
            } else {
                ctl0 = r->pwm_ctl;
                freq0 = (r->pwm_ctl >> 17) & 0x7FFFU;
                duty0 = (r->pwm_ctl & 0xFFFFU) >> 1;
            }
        }
    }

    const char *methodStr = "acpi";
    if (fMethod == EB_METHOD_INTEL)
        methodStr = "pwm";
    else if (fMethod == EB_METHOD_APPLE_DT)
        methodStr = "apple-dt";
    setProperty("backlight-method", methodStr);
    setProperty("backlight-level-range", "0..100");
    setProperty("backlight-level", (unsigned long long)level, 32);
    setProperty("backlight-pwm0-ctl", (unsigned long long)ctl0, 32);
    setProperty("backlight-pwm0-freq", (unsigned long long)freq0, 32);
    setProperty("backlight-pwm0-duty", (unsigned long long)duty0, 32);
    setProperty("backlight-pwm1-ctl", (unsigned long long)ctl1, 32);
    setProperty("backlight-pwm1-freq", (unsigned long long)freq1, 32);
    setProperty("backlight-pwm1-duty", (unsigned long long)duty1, 32);
    setProperty("backlight-south-chicken1",
                (unsigned long long)(r ? r->south_chicken1 : 0), 32);
    if (fMethod == EB_METHOD_INTEL && ii) {
        setProperty("backlight-pwm-controller",
                    (unsigned long long)ii->controller, 32);
        setProperty("backlight-pwm-freq", (unsigned long long)ii->period, 32);
        setProperty("backlight-pwm-min-duty",
                    (unsigned long long)ii->min_duty, 32);
        setProperty("backlight-pwm-duty", (unsigned long long)ii->duty, 32);
    } else if (fMethod == EB_METHOD_APPLE_DT) {
        const eb_apple_dt_info_t *ai = fApple.info();
        setProperty("backlight-apple-kind", (unsigned long long)ai->kind, 32);
        setProperty("backlight-apple-max", (unsigned long long)ai->max_raw, 32);
        setProperty("backlight-apple-floor", (unsigned long long)ai->floor_raw, 32);
        setProperty("backlight-apple-smc", ai->has_smc);
    } else if (fMethod == EB_METHOD_ACPI) {
        const eb_acpi_info_t *ai = fAcpi.info();
        setProperty("backlight-acpi-bcl-count",
                    (unsigned long long)ai->count, 32);
        setProperty("backlight-acpi-min-value",
                    (unsigned long long)ai->min_level, 32);
        setProperty("backlight-acpi-max-value",
                    (unsigned long long)ai->max_level, 32);
        setProperty("backlight-acpi-bqc",
                    (unsigned long long)ai->raw_bqc, 32);
    }
    setProperty("backlight-acpi-notify", fNotifyRegistered);
}

void EdenBacklight::attachExistingDisplay()
{
    OSDictionary *matching = IOService::serviceMatching("IODisplay");
    OSIterator *iter = matching ? IOService::getMatchingServices(matching) : nullptr;
    OSObject *obj;

    if (matching)
        matching->release();
    if (!iter)
        return;
    while ((obj = iter->getNextObject())) {
        IODisplay *display = OSDynamicCast(IODisplay, obj);
        if (display && display->addParameterHandler(this))
            break;
    }
    iter->release();
}

void EdenBacklight::acpiNotifyCallback(void *context, UInt32 notify)
{
    EdenBacklight *self = (EdenBacklight *)context;

    if (!self)
        return;
    if (notify == EB_NOTIFY_DISPLAY_OFF) {
        IOLog("EdenBacklight: ACPI display-off notification 0x%02x ignored\n",
              (unsigned)notify);
        return;
    }
    if (notify < EB_NOTIFY_BRIGHTNESS_CYCLE || notify > EB_NOTIFY_BRIGHTNESS_ZERO)
        return;
    if (!self->fNotifyLock || !self->fActive)
        return;
    IOLockLock(self->fNotifyLock);
    struct thread_call *call = self->fNotifyCall;
    if (call && self->fNotifyCount < EdenBacklight::kNotifyQueueCapacity) {
        self->fNotifyQueue[self->fNotifyTail] = notify;
        self->fNotifyTail =
            (self->fNotifyTail + 1) % EdenBacklight::kNotifyQueueCapacity;
        self->fNotifyCount++;
        thread_call_enter(call);
    }
    IOLockUnlock(self->fNotifyLock);
}

void EdenBacklight::acpiNotifyWorker(void *param0, void *param1)
{
    EdenBacklight *self = (EdenBacklight *)param0;
    (void)param1;
    if (self)
        self->processAcpiNotifies();
}

void EdenBacklight::processAcpiNotifies()
{
    for (;;) {
        UInt32 code = 0;
        bool have = false;
        if (!fNotifyLock)
            return;
        IOLockLock(fNotifyLock);
        if (fNotifyCount > 0) {
            code = fNotifyQueue[fNotifyHead];
            fNotifyHead = (fNotifyHead + 1) % kNotifyQueueCapacity;
            fNotifyCount--;
            have = true;
        }
        IOLockUnlock(fNotifyLock);
        if (!have || !fActive)
            return;
        handleAcpiNotify(code);
    }
}

void EdenBacklight::handleAcpiNotify(UInt32 notify)
{
    int direction = 0;
    bool cycle = false;
    bool zero = false;

    switch (notify) {
    case EB_NOTIFY_BRIGHTNESS_CYCLE:
        direction = +1;
        cycle = true;
        break;
    case EB_NOTIFY_BRIGHTNESS_UP:
        direction = +1;
        break;
    case EB_NOTIFY_BRIGHTNESS_DOWN:
        direction = -1;
        break;
    case EB_NOTIFY_BRIGHTNESS_ZERO:
        zero = true;
        break;
    default:
        return;
    }
    if (!fIOLock || !fLock || !fActive)
        return;

    IOLockLock(fIOLock);
    if (!fActive) {
        IOLockUnlock(fIOLock);
        return;
    }
    UInt64 now = ebNowMs();
    UInt32 cached;
    IOLockLock(fLock);
    cached = fCurrentLevel;
    IOLockUnlock(fLock);

    UInt32 hardware = 0;
    bool haveHardware = false;
    if (fMethod == EB_METHOD_INTEL)
        haveHardware = fIntel.getLevel(&hardware);
    else if (fMethod == EB_METHOD_ACPI)
        haveHardware = fAcpi.getLevel(&hardware);

    if (haveHardware && eb_hw_level_differs(hardware, cached)) {
        IOLockLock(fLock);
        eb_event_record(&fEvents, EB_EVENT_SOURCE_ACPI, direction, now);
        fCurrentLevel = hardware;
        IOLockUnlock(fLock);
        syncDisplayParameter(hardware);
        updateLevelProperty(hardware);
        IOLockUnlock(fIOLock);
        return;
    }

    if (direction != 0) {
        IOLockLock(fLock);
        bool accepted =
            eb_event_accept(&fEvents, EB_EVENT_SOURCE_ACPI, direction, now);
        IOLockUnlock(fLock);
        if (!accepted) {
            IOLockUnlock(fIOLock);
            return;
        }
    }

    int32_t next;
    if (zero)
        next = (int32_t)EB_LEVEL_MIN;
    else
        next = IODisplayBrightnessStepValue((int32_t)cached, (int32_t)EB_LEVEL_MIN,
                                           (int32_t)EB_LEVEL_MAX, direction,
                                           cycle ? 1 : 0);
    if (next < 0)
        next = 0;
    if (next > (int32_t)EB_LEVEL_MAX)
        next = (int32_t)EB_LEVEL_MAX;
    if ((UInt32)next == cached) {
        IOLockUnlock(fIOLock);
        return;
    }
    if (!writeLevel((UInt32)next)) {
        IOLockUnlock(fIOLock);
        return;
    }
    IOLockLock(fLock);
    fCurrentLevel = (UInt32)next;
    IOLockUnlock(fLock);
    syncDisplayParameter((UInt32)next);
    updateLevelProperty((UInt32)next);
    IOLockUnlock(fIOLock);
}

bool EdenBacklight::activateIntel(UInt32 *level)
{
    if (!fIntel.start(fProvider)) {
        return false;
    }
    if (fIntel.needsFloorWrite()) {
        if (!fIntel.setLevel(0)) {
            IOLog("EdenBacklight: not attaching: PWM floor write failed\n");
            fIntel.stop();
            return false;
        }
    }
    fMethod = EB_METHOD_INTEL;
    if (level)
        *level = fIntel.info()->level;
    return true;
}

bool EdenBacklight::activateAcpi(UInt32 *level)
{
    if (!fAcpi.verifyWin8Proof()) {
        IOLog("EdenBacklight: ACPI proof failed: reason=%s path=%s\n",
              eb_reason_string(fAcpi.reason()), fAcpi.path());
        return false;
    }
    fMethod = EB_METHOD_ACPI;
    if (fAcpi.needsFloorWrite()) {
        if (!fAcpi.setLevel(0)) {
            IOLog("EdenBacklight: not attaching: ACPI floor write failed\n");
            fMethod = EB_METHOD_NONE;
            return false;
        }
    }
    if (level)
        *level = fAcpi.info()->current_level;
    return true;
}

void EdenBacklight::cleanupDisplay()
{
    IODisplay *display = nullptr;
    OSObject *prop;
    OSDictionary *dict;
    OSDictionary *newDict;

    if (fLock) {
        IOLockLock(fLock);
        display = fDisplay;
        fDisplay = nullptr;
        IOLockUnlock(fLock);
    } else {
        display = fDisplay;
        fDisplay = nullptr;
    }
    if (!display)
        return;
    display->removeParameterHandler(this);
    prop = display->copyProperty(gIODisplayParametersKey);
    dict = OSDynamicCast(OSDictionary, prop);
    if (dict) {
        newDict = OSDictionary::withDictionary(dict);
        if (newDict) {
            newDict->removeObject(gIODisplayBrightnessKey);
            if (newDict->getCount() == 0)
                display->removeProperty(gIODisplayParametersKey);
            else
                display->setProperty(gIODisplayParametersKey, newDict);
            newDict->release();
        }
    }
    if (prop)
        prop->release();
    display->release();
}

void EdenBacklight::cleanupNotify()
{
    struct thread_call *call = nullptr;

    if (fNotifyRegistered && fAcpi.device()) {
        fAcpi.device()->unregisterNotifyHandler(acpiNotifyCallback);
        fNotifyRegistered = false;
    }
    if (fNotifyLock) {
        IOLockLock(fNotifyLock);
        call = fNotifyCall;
        fNotifyCall = nullptr;
        fNotifyHead = 0;
        fNotifyTail = 0;
        fNotifyCount = 0;
        IOLockUnlock(fNotifyLock);
    }
    if (call) {
        bool freed = false;
        thread_call_cancel(call);
        for (int i = 0; i < 2000; i++) {
            if (thread_call_free(call)) {
                freed = true;
                break;
            }
            IOSleep(1);
        }
        if (!freed)
            IOLog("EdenBacklight: warning: ACPI notify worker still active\n");
    }
}

void EdenBacklight::cleanupStartState()
{
    if (fLock) {
        IOLockLock(fLock);
        fActive = false;
        IOLockUnlock(fLock);
    } else {
        fActive = false;
    }
    cleanupNotify();
    if (fIOLock)
        IOLockLock(fIOLock);
    fIntel.stop();
    fAcpi.stop();
    fApple.stop();
    if (fIOLock)
        IOLockUnlock(fIOLock);
    releaseClaim();
    fProvider = nullptr;
    fMethod = EB_METHOD_NONE;
}

bool EdenBacklight::start(IOService *provider)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    eb_reason_t intelReason, acpiReason, appleReason, chooseReason = EB_REASON_NONE;
    eb_method_t method;
    bool intelValid, acpiValid, appleValid, gmuxBlocks, activated = false;
    UInt32 level = 0;

    if (!pci || !ebPciIsDisplay(pci))
        return false;
    if (pci->configRead16(kIOPCIConfigVendorID) != EB_PCI_VENDOR_INTEL &&
        ebAnyIntelDisplay()) {
        IOLog("EdenBacklight: not attaching: non-Intel display defers to Intel panel\n");
        return false;
    }
    if (!fLock)
        fLock = IOLockAlloc();
    if (!fIOLock)
        fIOLock = IOLockAlloc();
    if (!fNotifyLock)
        fNotifyLock = IOLockAlloc();
    if (!fLock || !fIOLock || !fNotifyLock) {
        IOLog("EdenBacklight: not attaching: lock allocation failed\n");
        return false;
    }
    if (!super::start(provider))
        return false;

    fProvider = pci;
    fMethod = EB_METHOD_NONE;
    fCurrentLevel = 0;
    fActive = false;
    fClaimed = false;
    fNotifyRegistered = false;
    fNotifyHead = 0;
    fNotifyTail = 0;
    fNotifyCount = 0;
    fNotifyCall = nullptr;
    memset(&fEvents, 0, sizeof(fEvents));
    memset(fNotifyQueue, 0, sizeof(fNotifyQueue));

    appleValid = fApple.probe();
    appleReason = fApple.reason();
    gmuxBlocks = fApple.gmuxBlocksIntel();
    intelValid = gmuxBlocks ? false : fIntel.probe(pci);
    intelReason = gmuxBlocks ? EB_REASON_GMUX_DISCRETE_ACTIVE : fIntel.reason();
    acpiValid = fAcpi.probe();
    acpiReason = fAcpi.reason();
    method = eb_choose_method_ext(intelValid, acpiValid, appleValid, gmuxBlocks,
                                  &chooseReason);
    if (method == EB_METHOD_NONE) {
        eb_reason_t reason = acpiReason;
        if (reason == EB_REASON_NONE || reason == EB_REASON_ACPI_OK)
            reason = intelReason;
        if (reason == EB_REASON_NONE)
            reason = appleReason;
        if (reason == EB_REASON_NONE)
            reason = chooseReason;
        IOLog("EdenBacklight: not attaching: method=none reason=%s pwm=%s acpi=%s apple=%s\n",
              eb_reason_string(reason), eb_reason_string(intelReason),
              eb_reason_string(acpiReason), eb_reason_string(appleReason));
        cleanupStartState();
        return false;
    }

    if (!OSCompareAndSwap(0, 1, &gEdenBacklightClaimed)) {
        IOLog("EdenBacklight: not attaching: another backlight already attached\n");
        fIntel.stop();
        fAcpi.stop();
        fApple.stop();
        fProvider = nullptr;
        return false;
    }
    fClaimed = true;

    if (method == EB_METHOD_APPLE_DT) {
        activated = fApple.getLevel(&level);
        if (activated)
            fMethod = EB_METHOD_APPLE_DT;
    } else if (method == EB_METHOD_INTEL) {
        activated = activateIntel(&level);
        if (!activated && acpiValid) {
            IOLog("EdenBacklight: PWM activation failed reason=%s; trying ACPI\n",
                  eb_reason_string(fIntel.reason()));
            activated = activateAcpi(&level);
            if (activated)
                method = EB_METHOD_ACPI;
        }
    } else {
        activated = activateAcpi(&level);
    }
    if (!activated) {
        eb_reason_t reason = fIntel.reason();
        if (fAcpi.reason() != EB_REASON_NONE)
            reason = fAcpi.reason();
        IOLog("EdenBacklight: not attaching: activation failed reason=%s pwm=%s acpi=%s\n",
              eb_reason_string(reason), eb_reason_string(intelReason),
              eb_reason_string(acpiReason));
        cleanupStartState();
        return false;
    }
    fCurrentLevel = level;

    if (fMethod == EB_METHOD_APPLE_DT) {
        const eb_apple_dt_info_t *ai = fApple.info();
        IOLog("EdenBacklight: method=apple-dt reason=%s kind=%u range=%u..%u "
              "level=%u raw=%u floor=%u max=%u smc=%d\n",
              eb_reason_string(EB_REASON_APPLE_DT_OK), (unsigned)ai->kind,
              EB_LEVEL_MIN, EB_LEVEL_MAX, (unsigned)fCurrentLevel,
              (unsigned)ai->current_raw, (unsigned)ai->floor_raw,
              (unsigned)ai->max_raw, ai->has_smc ? 1 : 0);
    } else if (fMethod == EB_METHOD_INTEL) {
        const eb_intel_info_t *ii = fIntel.info();
        const eb_intel_regs_t *ir = fIntel.regs();
        UInt32 ctl, duty, pwm1ctl = 0, pwm1freq = 0, pwm1duty = 0;
        if (ii->family == EB_INTEL_FAMILY_BXT ||
            ii->family == EB_INTEL_FAMILY_CNP) {
            ctl = ir->bxt_ctl[ii->controller];
            duty = ir->bxt_duty[ii->controller];
            pwm1ctl = ir->bxt_ctl[1];
            pwm1freq = ir->bxt_freq[1];
            pwm1duty = ir->bxt_duty[1];
        } else if (ii->family == EB_INTEL_FAMILY_VLV) {
            ctl = ir->vlv_ctl2[ii->pipe];
            duty = ir->vlv_ctl[ii->pipe] & 0xFFFFU;
            pwm1ctl = ir->vlv_ctl2[1];
            pwm1freq = ir->vlv_ctl[1] >> 16;
            pwm1duty = ir->vlv_ctl[1] & 0xFFFFU;
        } else if (ii->family == EB_INTEL_FAMILY_PCH ||
                   ii->family == EB_INTEL_FAMILY_LPT ||
                   ii->family == EB_INTEL_FAMILY_SPT) {
            ctl = ir->pch_ctl1;
            duty = (ii->family == EB_INTEL_FAMILY_PCH)
                       ? (ir->cpu_ctl & 0xFFFFU)
                       : (ir->pch_ctl2 & 0xFFFFU);
        } else {
            ctl = ir->pwm_ctl;
            duty = ir->pwm_ctl & 0xFFFFU;
        }
        IOLog("EdenBacklight: method=pwm reason=%s controller=%u range=%u..%u "
              "level=%u ctl=0x%08x freq=%u duty=0x%08x orig_duty=%u min_duty=%u "
              "pwm1[ctl=0x%08x freq=%u duty=%u] south_chicken1=0x%08x\n",
              eb_reason_string(EB_REASON_PWM_OK), (unsigned)ii->controller,
              EB_LEVEL_MIN, EB_LEVEL_MAX, (unsigned)fCurrentLevel,
              (unsigned)ctl, (unsigned)ii->period, (unsigned)duty,
              (unsigned)ii->duty, (unsigned)ii->min_duty,
              (unsigned)pwm1ctl, (unsigned)pwm1freq,
              (unsigned)pwm1duty, (unsigned)ir->south_chicken1);
    } else {
        const eb_acpi_info_t *ai = fAcpi.info();
        const eb_intel_regs_t *ir = fIntel.regs();
        IOLog("EdenBacklight: method=acpi reason=%s range=%u..%u level=%u "
              "bcl_count=%u bcl_min=%u bcl_max=%u bqc=%u orig_bqc=%u win8=%d "
              "path=%s pwm0[ctl=0x%08x freq=%u duty=%u] "
              "pwm1[ctl=0x%08x freq=%u duty=%u] south_chicken1=0x%08x\n",
              eb_reason_string(EB_REASON_ACPI_OK), EB_LEVEL_MIN, EB_LEVEL_MAX,
              (unsigned)fCurrentLevel, (unsigned)ai->count,
              (unsigned)ai->min_level, (unsigned)ai->max_level,
              (unsigned)ai->raw_bqc, (unsigned)ai->raw_bqc,
              fAcpi.isWin8Plus() ? 1 : 0, fAcpi.path(),
              (unsigned)ir->bxt_ctl[0], (unsigned)ir->bxt_freq[0],
              (unsigned)ir->bxt_duty[0], (unsigned)ir->bxt_ctl[1],
              (unsigned)ir->bxt_freq[1], (unsigned)ir->bxt_duty[1],
              (unsigned)ir->south_chicken1);
    }

    fActive = true;
    publishProperties();
    if (fNotifyLock) {
        IOLockLock(fNotifyLock);
        fNotifyCall = (struct thread_call *)thread_call_allocate(
            (thread_call_func_t)acpiNotifyWorker, this);
        IOLockUnlock(fNotifyLock);
    }
    if (fAcpi.device()) {
        if (fNotifyCall) {
            if (fAcpi.device()->registerNotifyHandler(acpiNotifyCallback,
                                                      this) ==
                kIOReturnSuccess)
                fNotifyRegistered = true;
            else
                IOLog("EdenBacklight: warning: ACPI notify registration failed\n");
        } else {
            IOLog("EdenBacklight: warning: ACPI notify thread call allocation failed\n");
        }
    }

    setName("backlight");
    registerService();
    attachExistingDisplay();
    publishProperties();
    IOLog("EdenBacklight: attached method=%s range=%u..%u acpi_notify=%d\n",
          (fMethod == EB_METHOD_INTEL) ? "pwm"
              : (fMethod == EB_METHOD_APPLE_DT) ? "apple-dt" : "acpi",
          EB_LEVEL_MIN, EB_LEVEL_MAX, fNotifyRegistered ? 1 : 0);
    return true;
}

void EdenBacklight::stop(IOService *provider)
{
    if (fLock) {
        IOLockLock(fLock);
        fActive = false;
        IOLockUnlock(fLock);
    } else {
        fActive = false;
    }
    cleanupNotify();
    if (fIOLock)
        IOLockLock(fIOLock);
    cleanupDisplay();
    fIntel.stop();
    fAcpi.stop();
    fApple.stop();
    if (fIOLock)
        IOLockUnlock(fIOLock);
    releaseClaim();
    fProvider = nullptr;
    fMethod = EB_METHOD_NONE;
    super::stop(provider);
}

void EdenBacklight::free(void)
{
    if (fLock) {
        IOLockLock(fLock);
        fActive = false;
        IOLockUnlock(fLock);
    } else {
        fActive = false;
    }
    cleanupNotify();
    if (fIOLock)
        IOLockLock(fIOLock);
    cleanupDisplay();
    fIntel.stop();
    fAcpi.stop();
    fApple.stop();
    if (fIOLock)
        IOLockUnlock(fIOLock);
    releaseClaim();
    fProvider = nullptr;
    if (fNotifyLock) {
        IOLockFree(fNotifyLock);
        fNotifyLock = nullptr;
    }
    if (fIOLock) {
        IOLockFree(fIOLock);
        fIOLock = nullptr;
    }
    if (fLock) {
        IOLockFree(fLock);
        fLock = nullptr;
    }
    super::free();
}

bool EdenBacklight::setDisplay(IODisplay *display)
{
    IODisplay *old = nullptr;
    OSObject *prop;
    OSDictionary *dict;
    OSDictionary *oldDict;
    UInt32 level = 0;
    bool ok;

    if (!display) {
        if (fLock) {
            IOLockLock(fLock);
            old = fDisplay;
            fDisplay = nullptr;
            IOLockUnlock(fLock);
        } else {
            old = fDisplay;
            fDisplay = nullptr;
        }
        if (old)
            old->release();
        return false;
    }
    if (fDisplay != display) {
        if (fLock) {
            IOLockLock(fLock);
            old = fDisplay;
            fDisplay = display;
            display->retain();
            IOLockUnlock(fLock);
        } else {
            old = fDisplay;
            fDisplay = display;
            display->retain();
        }
        if (old) {
            old->retain();
            old->removeParameterHandler(this);
            old->release();
            old->release();
        }
    }
    if (fLock) {
        IOLockLock(fLock);
        level = fCurrentLevel;
        IOLockUnlock(fLock);
    }
    prop = display->copyProperty(gIODisplayParametersKey);
    oldDict = OSDynamicCast(OSDictionary, prop);
    dict = oldDict ? OSDictionary::withDictionary(oldDict)
                   : OSDictionary::withCapacity(4);
    if (prop)
        prop->release();
    if (!dict)
        return false;
    ok = IODisplay::addParameter(dict, gIODisplayBrightnessKey,
                                 (SInt32)EB_LEVEL_MIN, (SInt32)EB_LEVEL_MAX);
    if (ok)
        ok = IODisplay::setParameter(dict, gIODisplayBrightnessKey,
                                     (SInt32)level);
    if (ok)
        display->setProperty(gIODisplayParametersKey, dict);
    dict->release();
    if (ok) {
        IOLog("EdenBacklight: display brightness parameter range=%u..%u level=%u\n",
              EB_LEVEL_MIN, EB_LEVEL_MAX, (unsigned)level);
    } else if (fLock) {
        IOLockLock(fLock);
        if (fDisplay == display) {
            fDisplay = nullptr;
            display->release();
        }
        IOLockUnlock(fLock);
    }
    return ok;
}

bool EdenBacklight::doIntegerSet(OSDictionary *params, const OSSymbol *paramName,
                                 UInt32 value)
{
    UInt32 requested;
    UInt32 cached;
    int direction;
    bool accepted;
    bool ok;
    UInt64 now;

    (void)params;
    if (!paramName || paramName != gIODisplayBrightnessKey)
        return false;
    if (!fIOLock || !fLock)
        return false;
    requested = eb_clamp_level(value);
    IOLockLock(fIOLock);
    if (!fActive) {
        IOLockUnlock(fIOLock);
        return false;
    }
    IOLockLock(fLock);
    cached = fCurrentLevel;
    if (requested == cached) {
        IOLockUnlock(fLock);
        IOLockUnlock(fIOLock);
        return true;
    }
    direction = (requested > cached) ? +1 : -1;
    now = ebNowMs();
    accepted = eb_event_accept(&fEvents, EB_EVENT_SOURCE_HID, direction, now);
    IOLockUnlock(fLock);
    if (!accepted) {
        IOLockUnlock(fIOLock);
        return false;
    }
    ok = writeLevel(requested);
    if (ok) {
        IOLockLock(fLock);
        fCurrentLevel = requested;
        IOLockUnlock(fLock);
        updateLevelProperty(requested);
    }
    IOLockUnlock(fIOLock);
    return ok;
}

bool EdenBacklight::doDataSet(const OSSymbol *paramName, OSData *value)
{
    (void)paramName;
    (void)value;
    return false;
}

bool EdenBacklight::doUpdate(void)
{
    return fActive;
}
