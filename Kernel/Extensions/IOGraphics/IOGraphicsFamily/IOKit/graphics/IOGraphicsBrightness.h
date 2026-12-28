/*
 * SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 EdenOS Project.
 *
 * Kernel-side entry point for brightness key / ACPI notification handling.
 * It changes the same IODisplay brightness parameter that user space uses
 * through IODisplaySetFloatParameter(kIODisplayBrightnessKey).
 */

#ifndef _IOKIT_IOGRAPHICSBRIGHTNESS_H
#define _IOKIT_IOGRAPHICSBRIGHTNESS_H

#include <IOKit/IOReturn.h>

enum {
    kIODisplayBrightnessActionStepDown = -1,
    kIODisplayBrightnessActionStepUp = 1,
    kIODisplayBrightnessActionSetMinimum = 2,
    kIODisplayBrightnessActionSetMaximum = 3,
    kIODisplayBrightnessActionCycle = 4,
};

extern "C" IOReturn IODisplayPerformBrightnessAction(SInt32 action);

#endif /* _IOKIT_IOGRAPHICSBRIGHTNESS_H */
