/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Project
 * Contributor email: dev@edenos.org
 * Year: 2026
 *
 * EdenIntelBacklight.cpp - Acer Aspire 5 (Ice Lake 8086:8A56) laptop
 * backlight driver for EdenOS (issue #415).
 *
 * Ported logic and register definitions:
 *   - upstream-src/drm-kmod/drivers/gpu/drm/i915/display/intel_backlight.c
 *     and intel_backlight_regs.h (MIT, Intel i915 BXT/CNP/ICP PWM)
 *   - OpenBSD sys/dev/acpi/acpivout.c rev 1.26 (ISC, _BCL/_BCM/_BQC and
 *     notify 0x85..0x89)
 *   - FreeBSD sys/dev/acpica/acpi_video.c (BSD-2-Clause, _BCL validation,
 *     readable minimum and notification mapping)
 *
 * The driver selects PCH PWM when its firmware-programmed registers are sane,
 * otherwise ACPI video when _BCL/_BCM/_BQC are usable, and otherwise changes
 * nothing and does not attach.  It never mode-sets and only writes the PWM
 * duty register (or calls _BCM).  Brightness is exposed solely through the
 * IODisplay brightness parameter (kIODisplayBrightnessKey), the same value
 * read and written by IODisplayGetFloatParameter/IODisplaySetFloatParameter.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/graphics/IODisplay.h>
#include <IOKit/graphics/IOGraphicsBrightness.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>

#include <libkern/OSAtomic.h>
#include <kern/thread_call.h>

#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/vnode.h>

#include "EdenIntelBacklightLogic.h"

#define super IODisplayParameterHandler

static const char *const kSavedLevelPath = "/var/db/eden-backlight-level";
static const UInt32 kHighestRegisterOffset = EIB_REG_BXT_BLC_PWM_DUTY1;

static bool readSavedLevel(UInt32 *outLevel)
{
    vfs_context_t ctx;
    vnode_t vp = NULL;
    UInt8 byte = 0;
    int resid = 0;
    int err;

    if (!outLevel)
        return false;
    ctx = vfs_context_create(NULL);
    if (!ctx)
        return false;
    err = vnode_open(kSavedLevelPath, FREAD | O_NOFOLLOW, 0, VNODE_LOOKUP_NOFOLLOW, &vp, ctx);
    if (err == 0 && vp) {
        err = vn_rdwr(UIO_READ, vp, (caddr_t)&byte, 1, 0, UIO_SYSSPACE, IO_NODELOCKED,
                      vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
        vnode_close(vp, FREAD, ctx);
    }
    vfs_context_rele(ctx);
    if (err != 0 || resid != 0 || byte > EIB_LEVEL_MAX)
        return false;
    *outLevel = byte;
    return true;
}

static void saveLevel(UInt32 level)
{
    vfs_context_t ctx;
    vnode_t vp = NULL;
    UInt8 byte = (UInt8)eib_clamp_level(level);
    int err;

    ctx = vfs_context_create(NULL);
    if (!ctx)
        return;
    err = vnode_open(kSavedLevelPath, FWRITE | O_CREAT | O_NOFOLLOW,
                     S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH, VNODE_LOOKUP_NOFOLLOW, &vp, ctx);
    if (err == 0 && vp) {
        err = vn_rdwr(UIO_WRITE, vp, (caddr_t)&byte, 1, 0, UIO_SYSSPACE, IO_NODELOCKED | IO_UNIT,
                      vfs_context_ucred(ctx), NULL, vfs_context_proc(ctx));
        vnode_close(vp, FWRITE, ctx);
    }
    if (err != 0)
        IOLog("EdenIntelBacklight: could not save level %u (%d)\n", (unsigned)level, err);
    vfs_context_rele(ctx);
}

class EdenIntelBacklight : public IODisplayParameterHandler
{
    OSDeclareDefaultStructors(EdenIntelBacklight)

private:
    IOPCIDevice *fProvider = nullptr;
    IOMemoryMap *fMap = nullptr;
    void *fMmio = nullptr;
    IODisplay *fDisplay = nullptr;
    IOACPIPlatformDevice *fAcpiDevice = nullptr;

    eib_method_t fMethod = EIB_METHOD_NONE;
    eib_pwm_regs_t fPwmRegs = {};
    eib_pwm_choice_t fPwmChoice = {};
    eib_acpi_info_t fAcpiInfo = {};

    UInt32 fPwmCtl = 0;
    UInt32 fPwmFreq = 0;
    UInt32 fPwmMinDuty = 0;
    UInt32 fPwmDutyReg = 0;
    UInt32 fLastPwmDuty = 0;
    UInt32 fCurrentLevel = 0;
    bool fNotifyRegistered = false;
    bool fActive = false;

    thread_call_t fNotifyCall = nullptr;
    volatile UInt32 fPendingNotify = 0;

    UInt32 readReg(UInt32 offset) const
    {
        return OSReadLittleInt32(fMmio, offset);
    }

    void writeReg(UInt32 offset, UInt32 value)
    {
        OSWriteLittleInt32(fMmio, offset, value);
        OSSynchronizeIO();
    }

    bool probeAcpiDevice(IOACPIPlatformDevice *dev, eib_acpi_info_t *info);
    IOACPIPlatformDevice *findAcpiVideo(eib_acpi_info_t *info, eib_reason_t *reason);
    bool readAcpiBqc(UInt32 *outValue);
    bool writeAcpiBcm(UInt32 value);
    bool applyPwmLevel(UInt32 level);
    bool applyAcpiLevel(UInt32 level, bool verify);
    bool applyLevel(UInt32 level, bool persist);
    void attachExistingDisplay(void);
    void handleAcpiNotify(UInt32 notify);
    void drainAcpiNotify(void);
    void publishProperties(void);
    static void acpiNotifyCallback(void *context, UInt32 notify);
    static void notifyTrampoline(thread_call_param_t param0, thread_call_param_t param1);

public:
    virtual IOService *probe(IOService *provider, SInt32 *score) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;

    virtual bool setDisplay(IODisplay *display) APPLE_KEXT_OVERRIDE;
    virtual bool doIntegerSet(OSDictionary *params, const OSSymbol *paramName,
                              UInt32 value) APPLE_KEXT_OVERRIDE;
    virtual bool doDataSet(const OSSymbol *paramName, OSData *value) APPLE_KEXT_OVERRIDE;
    virtual bool doUpdate(void) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(EdenIntelBacklight, IODisplayParameterHandler)

bool EdenIntelBacklight::probeAcpiDevice(IOACPIPlatformDevice *dev, eib_acpi_info_t *info)
{
    OSObject *obj = NULL;
    OSArray *array;
    int64_t raw[EIB_BCL_PRESET_COUNT + EIB_ACPI_MAX_LEVELS];
    UInt32 bqc = 0;
    UInt32 count;
    eib_acpi_info_t parsed;

    if (!info)
        return false;
    memset(info, 0, sizeof(*info));
    if (!dev) {
        info->reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
        return false;
    }
    if (dev->evaluateObject("_BCL", &obj, NULL, 0, 0) != kIOReturnSuccess || !obj) {
        info->reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
        return false;
    }
    array = OSDynamicCast(OSArray, obj);
    if (!array) {
        obj->release();
        info->reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
        return false;
    }
    count = array->getCount();
    if (count <= EIB_BCL_PRESET_COUNT) {
        obj->release();
        info->reason = EIB_REASON_ACPI_BCL_TOO_SHORT;
        return false;
    }
    if (count > (sizeof(raw) / sizeof(raw[0]))) {
        obj->release();
        info->reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
        return false;
    }
    for (UInt32 i = 0; i < count; i++) {
        OSNumber *num = OSDynamicCast(OSNumber, array->getObject(i));
        if (!num || num->unsigned64BitValue() > EIB_ACPI_VALUE_MAX) {
            obj->release();
            info->reason = EIB_REASON_ACPI_BCL_BAD_LEVEL;
            return false;
        }
        raw[i] = (int64_t)num->unsigned64BitValue();
    }
    obj->release();

    parsed = eib_parse_bcl(raw, count);
    if (!parsed.valid) {
        *info = parsed;
        return false;
    }
    if (dev->validateObject("_BCM") != kIOReturnSuccess) {
        info->reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
        return false;
    }
    if (dev->evaluateInteger("_BQC", &bqc) != kIOReturnSuccess || bqc > parsed.max_level) {
        info->reason = EIB_REASON_ACPI_BQC_INVALID;
        return false;
    }
    eib_acpi_set_bqc(&parsed, bqc);
    *info = parsed;
    return true;
}

IOACPIPlatformDevice *EdenIntelBacklight::findAcpiVideo(eib_acpi_info_t *info,
                                                        eib_reason_t *reason)
{
    OSDictionary *matching = IOService::serviceMatching("IOACPIPlatformDevice");
    OSIterator *iter = matching ? IOService::getMatchingServices(matching) : NULL;
    IOACPIPlatformDevice *found = NULL;
    eib_reason_t lastReason = EIB_REASON_ACPI_BCL_BAD_TYPE;
    OSObject *obj;

    if (matching)
        matching->release();
    if (!iter) {
        if (reason)
            *reason = lastReason;
        return NULL;
    }
    while ((obj = iter->getNextObject())) {
        IOACPIPlatformDevice *dev = OSDynamicCast(IOACPIPlatformDevice, obj);
        eib_acpi_info_t candidate;
        if (!dev)
            continue;
        if (probeAcpiDevice(dev, &candidate)) {
            if (info)
                *info = candidate;
            found = dev;
            found->retain();
            if (reason)
                *reason = EIB_REASON_ACPI_OK;
            break;
        }
        if (candidate.reason != EIB_REASON_NONE)
            lastReason = candidate.reason;
    }
    iter->release();
    if (!found && reason)
        *reason = lastReason;
    return found;
}

bool EdenIntelBacklight::readAcpiBqc(UInt32 *outValue)
{
    if (!fAcpiDevice || !outValue)
        return false;
    return fAcpiDevice->evaluateInteger("_BQC", outValue) == kIOReturnSuccess;
}

bool EdenIntelBacklight::writeAcpiBcm(UInt32 value)
{
    OSNumber *num;
    OSObject *params[1];
    IOReturn err;

    if (!fAcpiDevice)
        return false;
    num = OSNumber::withNumber((UInt64)value, 32);
    if (!num)
        return false;
    params[0] = num;
    err = fAcpiDevice->evaluateObject("_BCM", NULL, params, 1, 0);
    num->release();
    return err == kIOReturnSuccess;
}

bool EdenIntelBacklight::applyPwmLevel(UInt32 level)
{
    UInt32 clamped = eib_clamp_level(level);
    UInt32 duty;
    UInt32 readback;
    UInt32 oldDuty;

    if (fMethod != EIB_METHOD_PWM || !fMmio || fPwmDutyReg == 0)
        return false;
    duty = eib_pwm_duty_for_level(clamped, fPwmFreq, fPwmMinDuty);
    if (duty < fPwmMinDuty)
        duty = fPwmMinDuty;
    if (duty > fPwmFreq)
        duty = fPwmFreq;
    oldDuty = fLastPwmDuty;
    writeReg(fPwmDutyReg, duty);
    readback = readReg(fPwmDutyReg);
    if (readback != duty) {
        if (oldDuty <= fPwmFreq) {
            writeReg(fPwmDutyReg, oldDuty);
            fLastPwmDuty = readReg(fPwmDutyReg);
        }
        IOLog("EdenIntelBacklight: PWM duty write failed: wanted=%u read=%u restored=%u\n",
              (unsigned)duty, (unsigned)readback, (unsigned)fLastPwmDuty);
        return false;
    }
    fLastPwmDuty = duty;
    fCurrentLevel = clamped;
    return true;
}

bool EdenIntelBacklight::applyAcpiLevel(UInt32 level, bool verify)
{
    UInt32 clamped = eib_clamp_level(level);
    UInt32 target = eib_acpi_level_to_value(&fAcpiInfo, clamped);

    if (fMethod != EIB_METHOD_ACPI || !fAcpiDevice)
        return false;
    if (!writeAcpiBcm(target))
        return false;
    if (verify) {
        UInt32 bqc = 0;
        if (!readAcpiBqc(&bqc) || bqc > fAcpiInfo.max_level || bqc < fAcpiInfo.min_level)
            return false;
        eib_acpi_set_bqc(&fAcpiInfo, bqc);
    }
    fCurrentLevel = clamped;
    return true;
}

bool EdenIntelBacklight::applyLevel(UInt32 level, bool persist)
{
    bool ok;

    if (!fActive)
        return false;
    level = eib_clamp_level(level);
    if (fMethod == EIB_METHOD_PWM)
        ok = applyPwmLevel(level);
    else if (fMethod == EIB_METHOD_ACPI)
        ok = applyAcpiLevel(level, true);
    else
        ok = false;
    if (ok && persist)
        saveLevel(fCurrentLevel);
    return ok;
}

void EdenIntelBacklight::handleAcpiNotify(UInt32 notify)
{
    switch (notify) {
    case EIB_NOTIFY_BRIGHTNESS_CYCLE:
        (void)IODisplayPerformBrightnessAction(kIODisplayBrightnessActionCycle);
        break;
    case EIB_NOTIFY_BRIGHTNESS_UP:
        (void)IODisplayPerformBrightnessAction(kIODisplayBrightnessActionStepUp);
        break;
    case EIB_NOTIFY_BRIGHTNESS_DOWN:
        (void)IODisplayPerformBrightnessAction(kIODisplayBrightnessActionStepDown);
        break;
    case EIB_NOTIFY_BRIGHTNESS_ZERO:
        (void)IODisplayPerformBrightnessAction(kIODisplayBrightnessActionSetMinimum);
        break;
    case EIB_NOTIFY_DISPLAY_OFF:
        IOLog("EdenIntelBacklight: ACPI display-off notification 0x%02x ignored\n",
              (unsigned)notify);
        break;
    default:
        break;
    }
}

void EdenIntelBacklight::drainAcpiNotify(void)
{
    UInt32 pending = (UInt32)__sync_lock_test_and_set(&fPendingNotify, 0);

    for (UInt32 code = EIB_NOTIFY_BRIGHTNESS_CYCLE; code <= EIB_NOTIFY_DISPLAY_OFF; code++) {
        UInt32 bit = 1U << (code - EIB_NOTIFY_BRIGHTNESS_CYCLE);
        if (pending & bit)
            handleAcpiNotify(code);
    }
}

void EdenIntelBacklight::acpiNotifyCallback(void *context, UInt32 notify)
{
    EdenIntelBacklight *me = (EdenIntelBacklight *)context;
    UInt32 bit;

    if (!me || notify < EIB_NOTIFY_BRIGHTNESS_CYCLE || notify > EIB_NOTIFY_DISPLAY_OFF)
        return;
    bit = 1U << (notify - EIB_NOTIFY_BRIGHTNESS_CYCLE);
    OSBitOrAtomic(bit, &me->fPendingNotify);
    if (me->fNotifyCall)
        thread_call_enter(me->fNotifyCall);
}

void EdenIntelBacklight::notifyTrampoline(thread_call_param_t param0,
                                          thread_call_param_t param1)
{
    (void)param1;
    EdenIntelBacklight *me = (EdenIntelBacklight *)param0;
    if (me)
        me->drainAcpiNotify();
}

void EdenIntelBacklight::attachExistingDisplay(void)
{
    OSDictionary *matching = IOService::serviceMatching("IODisplay");
    OSIterator *iter = matching ? IOService::getMatchingServices(matching) : NULL;
    OSObject *obj;

    if (matching)
        matching->release();
    if (!iter)
        return;
    while ((obj = iter->getNextObject())) {
        IODisplay *display = OSDynamicCast(IODisplay, obj);
        if (display && display->addParameterHandler(this)) {
            if (!fDisplay)
                fDisplay = display;
            break;
        }
    }
    iter->release();
}

void EdenIntelBacklight::publishProperties(void)
{
    setProperty("backlight-method", (fMethod == EIB_METHOD_PWM) ? "pwm" : "acpi");
    setProperty("backlight-level-range", "0..100");
    setProperty("backlight-level", (unsigned long long)fCurrentLevel, 32);
    setProperty("backlight-pwm0-ctl", (unsigned long long)fPwmRegs.ctl[0], 32);
    setProperty("backlight-pwm0-freq", (unsigned long long)fPwmRegs.freq[0], 32);
    setProperty("backlight-pwm0-duty", (unsigned long long)fPwmRegs.duty[0], 32);
    setProperty("backlight-pwm1-ctl", (unsigned long long)fPwmRegs.ctl[1], 32);
    setProperty("backlight-pwm1-freq", (unsigned long long)fPwmRegs.freq[1], 32);
    setProperty("backlight-pwm1-duty", (unsigned long long)fPwmRegs.duty[1], 32);
    setProperty("backlight-south-chicken1", (unsigned long long)fPwmRegs.south_chicken1, 32);
    if (fMethod == EIB_METHOD_PWM) {
        setProperty("backlight-pwm-controller", (unsigned long long)fPwmChoice.controller, 32);
        setProperty("backlight-pwm-freq", (unsigned long long)fPwmFreq, 32);
        setProperty("backlight-pwm-min-duty", (unsigned long long)fPwmMinDuty, 32);
        setProperty("backlight-pwm-duty", (unsigned long long)fLastPwmDuty, 32);
    } else {
        setProperty("backlight-acpi-bcl-count", (unsigned long long)fAcpiInfo.count, 32);
        setProperty("backlight-acpi-min-value", (unsigned long long)fAcpiInfo.min_level, 32);
        setProperty("backlight-acpi-max-value", (unsigned long long)fAcpiInfo.max_level, 32);
        setProperty("backlight-acpi-bqc", (unsigned long long)fAcpiInfo.raw_bqc, 32);
    }
    setProperty("backlight-acpi-notify", fNotifyRegistered);
}

IOService *EdenIntelBacklight::probe(IOService *provider, SInt32 *score)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci)
        return NULL;
    if (pci->configRead16(kIOPCIConfigVendorID) != EIB_PCI_VENDOR_INTEL ||
        pci->configRead16(kIOPCIConfigDeviceID) != EIB_PCI_DEVICE_ICE_LAKE_GPU)
        return NULL;
    if (score)
        *score = 5000;
    return this;
}

bool EdenIntelBacklight::start(IOService *provider)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    eib_reason_t acpiReason = EIB_REASON_NONE;
    bool haveAcpi = false;
    bool restored = false;
    UInt32 saved = 0;
    eib_choice_t choice;

    fProvider = NULL;
    fMap = NULL;
    fMmio = NULL;
    fDisplay = NULL;
    fAcpiDevice = NULL;
    fMethod = EIB_METHOD_NONE;
    fPwmCtl = 0;
    fPwmFreq = 0;
    fPwmMinDuty = 0;
    fPwmDutyReg = 0;
    fLastPwmDuty = 0;
    fCurrentLevel = 0;
    fNotifyRegistered = false;
    fActive = false;
    fNotifyCall = NULL;
    fPendingNotify = 0;
    memset(&fPwmRegs, 0, sizeof(fPwmRegs));
    memset(&fPwmChoice, 0, sizeof(fPwmChoice));
    memset(&fAcpiInfo, 0, sizeof(fAcpiInfo));

    if (!super::start(provider))
        return false;
    if (!pci ||
        pci->configRead16(kIOPCIConfigVendorID) != EIB_PCI_VENDOR_INTEL ||
        pci->configRead16(kIOPCIConfigDeviceID) != EIB_PCI_DEVICE_ICE_LAKE_GPU) {
        IOLog("EdenIntelBacklight: not attaching: provider is not 8086:8a56\n");
        return false;
    }
    fProvider = pci;
    fMap = pci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, 0);
    if (!fMap) {
        IOLog("EdenIntelBacklight: not attaching: BAR0 map failed\n");
        return false;
    }
    if (fMap->getLength() < (IOByteCount)(kHighestRegisterOffset + 4)) {
        IOLog("EdenIntelBacklight: not attaching: BAR0 length %llu too small\n",
              (unsigned long long)fMap->getLength());
        return false;
    }
    fMmio = (void *)fMap->getVirtualAddress();
    if (!fMmio) {
        IOLog("EdenIntelBacklight: not attaching: BAR0 virtual address missing\n");
        return false;
    }

    fPwmRegs.south_chicken1 = readReg(EIB_REG_SOUTH_CHICKEN1);
    fPwmRegs.ctl[0] = readReg(EIB_REG_BXT_BLC_PWM_CTL0);
    fPwmRegs.freq[0] = readReg(EIB_REG_BXT_BLC_PWM_FREQ0);
    fPwmRegs.duty[0] = readReg(EIB_REG_BXT_BLC_PWM_DUTY0);
    fPwmRegs.ctl[1] = readReg(EIB_REG_BXT_BLC_PWM_CTL1);
    fPwmRegs.freq[1] = readReg(EIB_REG_BXT_BLC_PWM_FREQ1);
    fPwmRegs.duty[1] = readReg(EIB_REG_BXT_BLC_PWM_DUTY1);

    fPwmChoice = eib_select_pwm(&fPwmRegs);
    fAcpiDevice = findAcpiVideo(&fAcpiInfo, &acpiReason);
    haveAcpi = (fAcpiDevice != NULL);
    choice = eib_choose_method(&fPwmRegs, haveAcpi, &fAcpiInfo);
    if (choice.method == EIB_METHOD_NONE) {
        IOLog("EdenIntelBacklight: not attaching: method=none reason=%s pch_pwm=%s "
              "pwm0[ctl=0x%08x freq=%u duty=%u] pwm1[ctl=0x%08x freq=%u duty=%u] "
              "south_chicken1=0x%08x acpi=%s\n",
              eib_reason_string(choice.reason), eib_reason_string(fPwmChoice.reason),
              (unsigned)fPwmRegs.ctl[0], (unsigned)fPwmRegs.freq[0],
              (unsigned)fPwmRegs.duty[0], (unsigned)fPwmRegs.ctl[1],
              (unsigned)fPwmRegs.freq[1], (unsigned)fPwmRegs.duty[1],
              (unsigned)fPwmRegs.south_chicken1, eib_reason_string(acpiReason));
        return false;
    }

    fMethod = choice.method;
    restored = readSavedLevel(&saved);
    if (restored)
        saved = eib_clamp_level(saved);

    if (fMethod == EIB_METHOD_PWM) {
        UInt32 originalDuty = fPwmRegs.duty[fPwmChoice.controller];
        bool needWrite = restored || originalDuty < fPwmChoice.min_duty;
        UInt32 targetLevel = restored ? saved : 0;

        fPwmCtl = fPwmChoice.ctl;
        fPwmFreq = fPwmChoice.freq;
        fPwmMinDuty = fPwmChoice.min_duty;
        fPwmDutyReg = (fPwmChoice.controller == 1) ? EIB_REG_BXT_BLC_PWM_DUTY1
                                                   : EIB_REG_BXT_BLC_PWM_DUTY0;
        fLastPwmDuty = originalDuty;
        if (needWrite) {
            if (!applyPwmLevel(targetLevel)) {
                IOLog("EdenIntelBacklight: not attaching: PWM duty verification failed "
                      "(wanted level=%u orig_duty=%u freq=%u)\n",
                      (unsigned)targetLevel, (unsigned)originalDuty, (unsigned)fPwmFreq);
                return false;
            }
        } else {
            fCurrentLevel = eib_pwm_level_for_duty(originalDuty, fPwmFreq, fPwmMinDuty);
            fLastPwmDuty = readReg(fPwmDutyReg);
        }
        IOLog("EdenIntelBacklight: method=pwm reason=%s controller=%u range=%u..%u "
              "level=%u ctl=0x%08x freq=%u duty=0x%08x orig_duty=%u min_duty=%u "
              "pwm1[ctl=0x%08x freq=%u duty=%u] south_chicken1=0x%08x restored=%d\n",
              eib_reason_string(choice.reason), (unsigned)fPwmChoice.controller,
              EIB_LEVEL_MIN, EIB_LEVEL_MAX, (unsigned)fCurrentLevel,
              (unsigned)fPwmCtl, (unsigned)fPwmFreq, (unsigned)fLastPwmDuty,
              (unsigned)originalDuty, (unsigned)fPwmMinDuty,
              (unsigned)fPwmRegs.ctl[1], (unsigned)fPwmRegs.freq[1],
              (unsigned)fPwmRegs.duty[1], (unsigned)fPwmRegs.south_chicken1,
              restored ? 1 : 0);
    } else {
        UInt32 originalBqc = fAcpiInfo.raw_bqc;
        bool needWrite = restored || originalBqc < fAcpiInfo.min_level;
        UInt32 targetLevel = restored ? saved : 0;

        if (needWrite) {
            if (!applyAcpiLevel(targetLevel, true)) {
                UInt32 rollbackBqc = 0;
                if (writeAcpiBcm(originalBqc) && readAcpiBqc(&rollbackBqc))
                    eib_acpi_set_bqc(&fAcpiInfo, rollbackBqc);
                IOLog("EdenIntelBacklight: not attaching: ACPI _BCM/_BQC verification failed "
                      "(level=%u bcl=%u..%u bqc=%u)\n",
                      (unsigned)targetLevel, (unsigned)fAcpiInfo.min_level,
                      (unsigned)fAcpiInfo.max_level, (unsigned)originalBqc);
                return false;
            }
        } else {
            fCurrentLevel = fAcpiInfo.current_level;
        }
        IOLog("EdenIntelBacklight: method=acpi reason=%s range=%u..%u level=%u "
              "bcl_count=%u bcl_min=%u bcl_max=%u bqc=%u orig_bqc=%u "
              "pwm0[ctl=0x%08x freq=%u duty=%u] pwm1[ctl=0x%08x freq=%u duty=%u] "
              "south_chicken1=0x%08x restored=%d\n",
              eib_reason_string(choice.reason), EIB_LEVEL_MIN, EIB_LEVEL_MAX,
              (unsigned)fCurrentLevel, (unsigned)fAcpiInfo.count,
              (unsigned)fAcpiInfo.min_level, (unsigned)fAcpiInfo.max_level,
              (unsigned)fAcpiInfo.raw_bqc, (unsigned)originalBqc,
              (unsigned)fPwmRegs.ctl[0], (unsigned)fPwmRegs.freq[0],
              (unsigned)fPwmRegs.duty[0], (unsigned)fPwmRegs.ctl[1],
              (unsigned)fPwmRegs.freq[1], (unsigned)fPwmRegs.duty[1],
              (unsigned)fPwmRegs.south_chicken1, restored ? 1 : 0);
    }

    fActive = true;
    publishProperties();

    setName("backlight");
    registerService();

    attachExistingDisplay();

    if (fAcpiDevice) {
        fNotifyCall = thread_call_allocate(notifyTrampoline, (thread_call_param_t)this);
        if (!fNotifyCall)
            IOLog("EdenIntelBacklight: warning: ACPI notify worker unavailable\n");
        else if (fAcpiDevice->registerNotifyHandler(acpiNotifyCallback, this) == kIOReturnSuccess)
            fNotifyRegistered = true;
        else
            IOLog("EdenIntelBacklight: warning: ACPI notify registration failed\n");
    }
    publishProperties();
    IOLog("EdenIntelBacklight: attached method=%s range=%u..%u acpi_notify=%d\n",
          (fMethod == EIB_METHOD_PWM) ? "pwm" : "acpi",
          EIB_LEVEL_MIN, EIB_LEVEL_MAX, fNotifyRegistered ? 1 : 0);
    return true;
}

void EdenIntelBacklight::stop(IOService *provider)
{
    (void)provider;
    fActive = false;
    if (fNotifyRegistered && fAcpiDevice) {
        fAcpiDevice->unregisterNotifyHandler(acpiNotifyCallback);
        fNotifyRegistered = false;
    }
    if (fNotifyCall) {
        thread_call_cancel_wait(fNotifyCall);
        thread_call_free(fNotifyCall);
        fNotifyCall = NULL;
    }
    if (fDisplay) {
        IODisplay *display = fDisplay;
        fDisplay = NULL;
        display->removeParameterHandler(this);
        OSObject *prop = display->copyProperty(gIODisplayParametersKey);
        OSDictionary *dict = OSDynamicCast(OSDictionary, prop);
        if (dict) {
            OSDictionary *newDict = OSDictionary::withDictionary(dict);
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
    }
    super::stop(provider);
}

void EdenIntelBacklight::free(void)
{
    if (fNotifyRegistered && fAcpiDevice) {
        fAcpiDevice->unregisterNotifyHandler(acpiNotifyCallback);
        fNotifyRegistered = false;
    }
    if (fNotifyCall) {
        thread_call_cancel_wait(fNotifyCall);
        thread_call_free(fNotifyCall);
        fNotifyCall = NULL;
    }
    if (fMap) {
        fMap->release();
        fMap = NULL;
    }
    if (fAcpiDevice) {
        fAcpiDevice->release();
        fAcpiDevice = NULL;
    }
    fProvider = NULL;
    fMmio = NULL;
    super::free();
}

bool EdenIntelBacklight::setDisplay(IODisplay *display)
{
    OSDictionary *dict;
    OSObject *prop;
    bool ok;

    if (!display) {
        fDisplay = NULL;
        return false;
    }
    if (fDisplay && fDisplay != display)
        fDisplay->removeParameterHandler(this);
    fDisplay = display;

    prop = display->copyProperty(gIODisplayParametersKey);
    OSDictionary *oldDict = OSDynamicCast(OSDictionary, prop);
    dict = oldDict ? OSDictionary::withDictionary(oldDict)
                   : OSDictionary::withCapacity(4);
    if (prop)
        prop->release();
    if (!dict)
        return false;

    ok = IODisplay::addParameter(dict, gIODisplayBrightnessKey,
                                 (SInt32)EIB_LEVEL_MIN, (SInt32)EIB_LEVEL_MAX);
    if (ok)
        ok = IODisplay::setParameter(dict, gIODisplayBrightnessKey, (SInt32)fCurrentLevel);
    if (ok)
        display->setProperty(gIODisplayParametersKey, dict);
    dict->release();
    if (ok)
        IOLog("EdenIntelBacklight: display brightness parameter range=%u..%u level=%u\n",
              EIB_LEVEL_MIN, EIB_LEVEL_MAX, (unsigned)fCurrentLevel);
    return ok;
}

bool EdenIntelBacklight::doIntegerSet(OSDictionary *params, const OSSymbol *paramName,
                                      UInt32 value)
{
    (void)params;
    if (!paramName || paramName != gIODisplayBrightnessKey)
        return false;
    if (!fActive)
        return false;
    return applyLevel(value, true);
}

bool EdenIntelBacklight::doDataSet(const OSSymbol *paramName, OSData *value)
{
    (void)paramName;
    (void)value;
    return false;
}

bool EdenIntelBacklight::doUpdate(void)
{
    return fActive;
}
