/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenBacklight.h - core brightness parameter handler for issue #415.
 * Owns the 0..100 logical level, locks, 5% floor, cached/saved level,
 * IODisplay parameters, key/ACPI notification handling and backend choice.
 */

#ifndef _EDEN_BACKLIGHT_H
#define _EDEN_BACKLIGHT_H

#include <IOKit/IOTypes.h>
#include <IOKit/graphics/IODisplay.h>

#include "EdenAcpiBackend.h"
#include "EdenAppleBackend.h"
#include "EdenBacklightLogic.h"
#include "EdenIntelBackend.h"

class IOPCIDevice;
struct thread_call;

class EdenBacklight : public IODisplayParameterHandler
{
    OSDeclareDefaultStructors(EdenBacklight)

private:
    IOLock *fLock = nullptr;
    IOLock *fIOLock = nullptr;
    IOLock *fNotifyLock = nullptr;
    IODisplay *fDisplay = nullptr;
    IOPCIDevice *fProvider = nullptr;
    EdenIntelBackend fIntel;
    EdenAcpiBackend fAcpi;
    EdenAppleBackend fApple;

    eb_method_t fMethod = EB_METHOD_NONE;
    UInt32 fCurrentLevel = 0;
    bool fActive = false;
    bool fClaimed = false;
    bool fNotifyRegistered = false;
    eb_event_state_t fEvents = {};

    static const unsigned int kNotifyQueueCapacity = 32;
    UInt32 fNotifyQueue[kNotifyQueueCapacity] = {};
    UInt32 fNotifyHead = 0;
    UInt32 fNotifyTail = 0;
    UInt32 fNotifyCount = 0;
    struct thread_call *fNotifyCall = nullptr;

    bool writeLevel(UInt32 level);
    void updateLevelProperty(UInt32 level);
    void syncDisplayParameter(UInt32 level);
    void publishProperties();
    void attachExistingDisplay();
    void processAcpiNotifies();
    void handleAcpiNotify(UInt32 notify);
    void cleanupStartState();
    void cleanupDisplay();
    void cleanupNotify();
    void releaseClaim();
    bool activateIntel(UInt32 *level);
    bool activateAcpi(UInt32 *level);

    static void acpiNotifyCallback(void *context, UInt32 notify);
    static void acpiNotifyWorker(void *param0, void *param1);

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

#endif /* _EDEN_BACKLIGHT_H */
