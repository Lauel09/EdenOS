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
 * EdenOS changes: an IOHIDEventService child publishes the same keys to hidd.
 */

#ifndef _APPLEPS2KEYBOARD_H
#define _APPLEPS2KEYBOARD_H

#include <IOKit/hid/IOHIDEventService.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hidsystem/IOHIKeyboard.h>
#include "ApplePS2KeyboardDevice.h"

class ApplePS2KeyboardEventService : public IOHIDEventService
{
  OSDeclareDefaultStructors(ApplePS2KeyboardEventService);

public:
  virtual bool init(OSDictionary * properties = NULL) APPLE_KEXT_OVERRIDE;
  void postKey(UInt32 usagePage, UInt32 usage, bool down);
};

class ApplePS2Keyboard : public IOHIKeyboard
{
  OSDeclareDefaultStructors(ApplePS2Keyboard);

private:
  ApplePS2KeyboardDevice *       _device;
  ApplePS2KeyboardEventService * _hidService;
  UInt8                          _extendCount;
  UInt8                          _interruptHandlerInstalled:1;
  UInt8                          _ledState;

  void dispatchKeyboardEventWithScancode(UInt8 scanCode);
  void setLEDs(UInt8 ledState);
  void setKeyboardEnable(bool enable);
  void publishUsagePairs();
  void startEventService();

  static void interruptOccurred(void * target, UInt8 scanCode);

protected:
  virtual const unsigned char * defaultKeymapOfLength(UInt32 * length) APPLE_KEXT_OVERRIDE;
  virtual void setAlphaLockFeedback(bool locked) APPLE_KEXT_OVERRIDE;
  virtual void setNumLockFeedback(bool locked) APPLE_KEXT_OVERRIDE;
  virtual UInt32 maxKeyCodes() APPLE_KEXT_OVERRIDE;

public:
  virtual bool init(OSDictionary * properties) APPLE_KEXT_OVERRIDE;
  virtual ApplePS2Keyboard * probe(IOService * provider, SInt32 * score) APPLE_KEXT_OVERRIDE;

  virtual bool start(IOService * provider) APPLE_KEXT_OVERRIDE;
  virtual void stop(IOService * provider) APPLE_KEXT_OVERRIDE;

  virtual UInt32 deviceType() APPLE_KEXT_OVERRIDE;
  virtual UInt32 interfaceID() APPLE_KEXT_OVERRIDE;
};

#endif /* _APPLEPS2KEYBOARD_H */
