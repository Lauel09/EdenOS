/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>
#import <Foundation/NSGeometry.h>
#import <AppKit/NSDragging.h>
#include <pthread.h>
#include <mach/mach.h>

@class NSWindow, NSView, NSImage, NSEvent, NSPasteboard, NSArray, NSMutableSet;

@interface NSDraggingManager : NSObject {
    NSMutableSet *_registeredWindows;
    pthread_mutex_t _lock;
    mach_port_t _dragRecvPort;
    BOOL _dragThreadStarted;
    NSDraggingSession *_activeSession;
    id _currentReceiver;
    NSWindow *_currentReceiverWindow;
    uint32_t _currentReceiverSessionID;
}

+ (NSDraggingManager *)draggingManager;

- (void)registerWindow:(NSWindow *)window dragTypes:(NSArray *)types;
- (void)unregisterWindow:(NSWindow *)window;

- (id)localDraggingSource;

- (void)dragImage:(NSImage *)image at:(NSPoint)location offset:(NSSize)offset event:(NSEvent *)event pasteboard:(NSPasteboard *)pasteboard source:(id)source slideBack:(BOOL)slideBack;

- (NSDraggingSession *)beginDraggingSessionWithItems:(NSArray *)items event:(NSEvent *)event source:(id<NSDraggingSource>)source fromView:(NSView *)view;
- (void)updateDraggingSession:(NSDraggingSession *)session toScreenPoint:(NSPoint)screenPoint;
- (void)dropDraggingSession:(NSDraggingSession *)session atScreenPoint:(NSPoint)screenPoint;
- (void)cancelDraggingSession:(NSDraggingSession *)session;

@end
