/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* Portability shim for the vendored GNUstep Prompt terminal.
 *
 * GNUstep's Foundation/NSObjCRuntime.h provides the manual-retain/release
 * macros used by the terminal sources; Apple's Foundation does not. This
 * header supplies them for both the ravynOS SDK and the host macOS SDK so
 * the same vendored sources build unchanged against either.
 *
 * Not part of any framework; terminal-app build only.
 */
#ifndef RAVYN_GNUSTEP_COMPAT_H
#define RAVYN_GNUSTEP_COMPAT_H
#import <Foundation/Foundation.h>

#ifndef RETAIN
#define RETAIN(x) [(x) retain]
#endif
#ifndef RELEASE
#define RELEASE(x) [(x) release]
#endif
#ifndef AUTORELEASE
#define AUTORELEASE(x) [(x) autorelease]
#endif
#ifndef DESTROY
#define DESTROY(x) do { id _d = (x); (x) = nil; [_d release]; } while (0)
#endif
#ifndef ASSIGN
#define ASSIGN(x, y) do { id _a = (y); if ((x) != _a) { [_a retain]; [(x) release]; (x) = _a; } } while (0)
#endif
#ifndef ASSIGNCOPY
#define ASSIGNCOPY(x, y) do { id _a = [(y) copy]; [(x) release]; (x) = _a; } while (0)
#endif
#ifndef DEALLOC
#define DEALLOC [super dealloc]
#endif
#ifndef CREATE_AUTORELEASE_POOL
#define CREATE_AUTORELEASE_POOL(p) NSAutoreleasePool *p = [NSAutoreleasePool new]
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

/* The ravynOS AppKit snapshot does not declare this notification constant
 * yet (host AppKit does). The vendored view observes it for redraw-on-expose;
 * define it only for the ravynOS build to avoid colliding with real AppKit. */
#ifdef TERMINAL_RAVYN_APPKIT
static NSString * const NSWindowDidExposeNotification = @"NSWindowDidExposeNotification";
#endif

#endif
