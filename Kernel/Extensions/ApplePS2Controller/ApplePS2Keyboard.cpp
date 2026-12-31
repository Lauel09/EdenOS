/*
 * Copyright (c) 1998-2000 Apple Computer, Inc. All rights reserved.
 *
 * @APPLE_LICENSE_HEADER_START@
 * 
 * The contents of this file constitute Original Code as defined in and
 * are subject to the Apple Public Source License Version 1.1 (the
 * "License").  You may not use this file except in compliance with the
 * License.  Please obtain a copy of the License at
 * http://www.apple.com/publicsource and read it before using this file.
 * 
 * This Original Code and all software distributed under the License are
 * distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE OR NON-INFRINGEMENT.  Please see the
 * License for the specific language governing rights and limitations
 * under the License.
 * 
 * @APPLE_LICENSE_HEADER_END@
 */
/*
 * EdenOS changes: the keys also go to hidd through an IOHIDEventService child;
 * the keymap is the one of IOHIDFamily-1633; repeated make codes are passed
 * on; the echo probe, command byte and power handling stay with the
 * controller.
 */

#include <IOKit/IOLib.h>
#include <IOKit/hidsystem/IOHIDParameter.h>
#include <IOKit/hidsystem/IOHIDShared.h>
#include <kern/clock.h>
#include "ApplePS2Keyboard.h"
#include "ApplePS2KeyboardMap.h"
#include "ApplePS2ScanCodes.h"
#include "ApplePS2ToADBMap.h"
#include "ApplePS2ToHIDMap.h"

// =============================================================================
// ApplePS2KeyboardEventService
//

#define super IOHIDEventService

OSDefineMetaClassAndStructors(ApplePS2KeyboardEventService, IOHIDEventService);

bool ApplePS2KeyboardEventService::init(OSDictionary * properties)
{
  if (!super::init(properties))  return false;

  setProperty(kIOHIDDeviceUsagePageKey, (uint64_t)kHIDPage_GenericDesktop, 32);
  setProperty(kIOHIDDeviceUsageKey, (uint64_t)kHIDUsage_GD_Keyboard, 32);
  setProperty(kIOHIDTransportKey, "PS2");
  setProperty(kIOHIDProductKey, "PS/2 Keyboard");
  setProperty(kIOHIDManufacturerKey, "PS/2");
  return true;
}

void ApplePS2KeyboardEventService::postKey(UInt32 usagePage, UInt32 usage, bool down)
{
  AbsoluteTime now;

  clock_get_uptime(&now);
  dispatchKeyboardEvent(now, usagePage, usage, down ? 1 : 0);
}

#undef super

// =============================================================================
// ApplePS2Keyboard
//

#define super IOHIKeyboard

OSDefineMetaClassAndStructors(ApplePS2Keyboard, IOHIKeyboard);

UInt32 ApplePS2Keyboard::deviceType()  { return NX_EVS_DEVICE_TYPE_KEYBOARD; }
UInt32 ApplePS2Keyboard::interfaceID() { return NX_EVS_DEVICE_INTERFACE_ADB; }
UInt32 ApplePS2Keyboard::maxKeyCodes() { return NX_NUMKEYCODES; }

bool ApplePS2Keyboard::init(OSDictionary * properties)
{
  if (!super::init(properties))  return false;

  _device                    = NULL;
  _hidService                = NULL;
  _extendCount               = 0;
  _interruptHandlerInstalled = false;
  _ledState                  = 0;

  return true;
}

ApplePS2Keyboard * ApplePS2Keyboard::probe(IOService * provider, SInt32 * score)
{
  // The controller publishes the nub only for a keyboard it has found.
  if (!super::probe(provider, score))  return NULL;

  return this;
}

bool ApplePS2Keyboard::start(IOService * provider)
{
  if (!super::start(provider))  return false;

  _device = OSDynamicCast(ApplePS2KeyboardDevice, provider);
  if (_device == NULL)  return false;
  _device->retain();

  publishUsagePairs();
  startEventService();

  _device->installInterruptAction(this, &ApplePS2Keyboard::interruptOccurred);
  _interruptHandlerInstalled = true;

  setKeyboardEnable(true);

  IOLog("ApplePS2Keyboard: started\n");
  return true;
}

// hidd finds keyboards by the usage pairs of the provider.
void ApplePS2Keyboard::publishUsagePairs()
{
  OSDictionary * pair  = OSDictionary::withCapacity(2);
  OSArray *      pairs = OSArray::withCapacity(1);
  OSNumber *     page  = OSNumber::withNumber((uint64_t)kHIDPage_GenericDesktop, 32);
  OSNumber *     usage = OSNumber::withNumber((uint64_t)kHIDUsage_GD_Keyboard, 32);

  if (pair && pairs && page && usage)
  {
    pair->setObject(kIOHIDDeviceUsagePageKey, page);
    pair->setObject(kIOHIDDeviceUsageKey, usage);
    pairs->setObject(pair);
    setProperty(kIOHIDDeviceUsagePairsKey, pairs);
  }
  OSSafeReleaseNULL(page);
  OSSafeReleaseNULL(usage);
  OSSafeReleaseNULL(pair);
  OSSafeReleaseNULL(pairs);
}

void ApplePS2Keyboard::startEventService()
{
  _hidService = new ApplePS2KeyboardEventService;
  if (_hidService == NULL || !_hidService->init())
  {
    OSSafeReleaseNULL(_hidService);
    return;
  }

  if (!_hidService->attach(this))
  {
    OSSafeReleaseNULL(_hidService);
  }
  else if (!_hidService->start(this))
  {
    IOLog("ApplePS2Keyboard: the event service did not start\n");
    _hidService->detach(this);
    OSSafeReleaseNULL(_hidService);
  }
  else
  {
    _hidService->registerService();
  }
}

void ApplePS2Keyboard::stop(IOService * provider)
{
  if (_device)
  {
    setKeyboardEnable(false);
    if (_interruptHandlerInstalled)  _device->uninstallInterruptAction();
    _interruptHandlerInstalled = false;
  }

  if (_hidService)
  {
    _hidService->stop(this);
    _hidService->detach(this);
    OSSafeReleaseNULL(_hidService);
  }

  OSSafeReleaseNULL(_device);

  super::stop(provider);
}

// PS2InterruptAction: must not send blocking requests.
void ApplePS2Keyboard::interruptOccurred(void * target, UInt8 scanCode)
{
  // Command replies are not keys.
  if (scanCode == kSC_Acknowledge || scanCode == kSC_Resend)  return;

  ((ApplePS2Keyboard *)target)->dispatchKeyboardEventWithScancode(scanCode);
}

void ApplePS2Keyboard::dispatchKeyboardEventWithScancode(UInt8 scanCode)
{
  UInt8        keyCode;
  bool         goingDown;
  UInt16       consumerUsage;
  AbsoluteTime now;

  if (!applePS2ParseScanCode(scanCode, &_extendCount, &keyCode, &goingDown))
    return;

  // The volume keys are consumer controls and only hidd handles them.
  consumerUsage = applePS2ConsumerUsage(keyCode);
  if (consumerUsage != 0)
  {
    if (_hidService)
      _hidService->postKey(kHIDPage_Consumer, consumerUsage, goingDown);
    return;
  }

  if (_hidService && PS2ToHIDMap[keyCode] != 0)
    _hidService->postKey(kHIDPage_KeyboardOrKeypad, PS2ToHIDMap[keyCode], goingDown);

  if (PS2ToADBMap[keyCode] != DEADKEY)
  {
    clock_get_uptime(&now);
    dispatchKeyboardEvent(PS2ToADBMap[keyCode], goingDown, now);
  }
}

void ApplePS2Keyboard::setAlphaLockFeedback(bool locked)
{
  _ledState = locked ? (_ledState | kLED_CapsLock) : (_ledState & ~kLED_CapsLock);
  setLEDs(_ledState);
}

void ApplePS2Keyboard::setNumLockFeedback(bool locked)
{
  _ledState = locked ? (_ledState | kLED_NumLock) : (_ledState & ~kLED_NumLock);
  setLEDs(_ledState);
}

// Asynchronous; safe from the interrupt and completion contexts.
void ApplePS2Keyboard::setLEDs(UInt8 ledState)
{
  PS2Request * request = _device ? _device->allocateRequest() : NULL;
  if (request == NULL)  return;

  request->commands[0].command = kPS2C_WriteDataPort;
  request->commands[0].inOrOut = kDP_SetKeyboardLEDs;
  request->commands[1].command = kPS2C_ReadDataPortAndCompare;
  request->commands[1].inOrOut = kSC_Acknowledge;
  request->commands[2].command = kPS2C_WriteDataPort;
  request->commands[2].inOrOut = ledState;
  request->commands[3].command = kPS2C_ReadDataPortAndCompare;
  request->commands[3].inOrOut = kSC_Acknowledge;
  request->commandsCount = 4;
  _device->submitRequest(request); // auto-freed
}

void ApplePS2Keyboard::setKeyboardEnable(bool enable)
{
  PS2Request * request = _device->allocateRequest();
  if (request == NULL)  return;

  request->commands[0].command = kPS2C_WriteDataPort;
  request->commands[0].inOrOut = enable ? kDP_Enable : kDP_SetDefaultsAndDisable;
  request->commands[1].command = kPS2C_ReadDataPortAndCompare;
  request->commands[1].inOrOut = kSC_Acknowledge;
  request->commandsCount = 2;
  _device->submitRequest(request); // auto-freed
}

const unsigned char * ApplePS2Keyboard::defaultKeymapOfLength(UInt32 * length)
{
  *length = sizeof(applePS2USAKeyMap);
  return applePS2USAKeyMap;
}
