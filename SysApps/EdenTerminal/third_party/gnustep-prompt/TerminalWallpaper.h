/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* X11 background capture for simulated transparency. GPL-2.0-or-later. */
#import <AppKit/AppKit.h>

@interface TerminalWallpaper : NSObject
{
  NSImage *_image;
  unsigned long _pixmap;
  void *_display;
  NSImage *_backdrop;
  BOOL _redirected;
}

/* Refresh the published root pixmap; never capture windows on the desktop. */
- (BOOL)refresh;
- (NSImage *)image;
/* Sample the root and windows below the supplied native X11 window. */
- (BOOL)refreshForWindow:(unsigned long)window;

@end
