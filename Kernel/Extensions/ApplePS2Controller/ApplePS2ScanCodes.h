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
 * Scan code parsing of ApplePS2Keyboard (ApplePS2Keyboard-3), kept apart from
 * the driver so that a host test can run it.
 *
 * EdenOS changes: the "Make capslock into control", "Swap alt and windows key",
 * power and sleep keys are left out, E0 46 (Ctrl-Break) is Pause, and plain
 * scan codes in the range of the converted extended codes are ignored.
 */

#ifndef _APPLEPS2SCANCODES_H
#define _APPLEPS2SCANCODES_H

#include "ApplePS2Device.h"

/*
 * Feeds one set-1 byte to the parser.  extendCount is the parser state and
 * starts at zero.  Returns true when a key is complete: keyCode is then an
 * index of PS2ToADBMap and goingDown its direction.
 */
static inline bool applePS2ParseScanCode(UInt8 scanCode, UInt8 * extendCount,
                                         UInt8 * keyCode, bool * goingDown)
{
  if (scanCode == kSC_Extend)
  {
    *extendCount = 1;
    return false;
  }

  // Pause arrives as E1 1D 45 on the way down and E1 9D C5 on the way up.
  if (scanCode == kSC_Pause)
  {
    *extendCount = 2;
    return false;
  }

  if (*extendCount == 0)
  {
    *keyCode = scanCode & ~kSC_UpBit;
    if (*keyCode >= 0x60)  return false;
  }
  else
  {
    (*extendCount)--;
    if (*extendCount)  return false;

    switch (scanCode & ~kSC_UpBit)
    {
      case 0x30: *keyCode = 0x7d; break;  // volume up
      case 0x2e: *keyCode = 0x7e; break;  // volume down
      case 0x20: *keyCode = 0x7f; break;  // volume mute
      case 0x1D: *keyCode = 0x60; break;  // right ctrl
      case 0x38: *keyCode = 0x61; break;  // right alt
      case 0x1C: *keyCode = 0x62; break;  // keypad enter
      case 0x35: *keyCode = 0x63; break;  // keypad /
      case 0x48: *keyCode = 0x64; break;  // up arrow
      case 0x50: *keyCode = 0x65; break;  // down arrow
      case 0x4B: *keyCode = 0x66; break;  // left arrow
      case 0x4D: *keyCode = 0x67; break;  // right arrow
      case 0x52: *keyCode = 0x68; break;  // insert
      case 0x53: *keyCode = 0x69; break;  // delete
      case 0x49: *keyCode = 0x6A; break;  // page up
      case 0x51: *keyCode = 0x6B; break;  // page down
      case 0x47: *keyCode = 0x6C; break;  // home
      case 0x4F: *keyCode = 0x6D; break;  // end
      case 0x37: *keyCode = 0x6E; break;  // print screen
      case 0x45:                          // pause
      case 0x46: *keyCode = 0x6F; break;  // ctrl-break
      case 0x5B: *keyCode = 0x70; break;  // left Windows key
      case 0x5C: *keyCode = 0x71; break;  // right Windows key
      case 0x5D: *keyCode = 0x72; break;  // application
      case 0x2A:                          // header or trailer of print screen
      default: return false;
    }
  }

  if (*keyCode == 0)  return false;

  *goingDown = !(scanCode & kSC_UpBit);
  return true;
}

#endif /* !_APPLEPS2SCANCODES_H */
