/* Copyright (c) 2007 Dirk Theisen
 * AppKit category extensions on Foundation's NSFileWrapper.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import "NSFileWrapper.h"
#import <AppKit/NSImage.h>
#import <objc/runtime.h>

static char kNSFileWrapperIconKey;

@implementation NSFileWrapper (NSExtensions)

- (id)initWithPath:(NSString *)path
{
    if (!path) {
        [self release];
        return nil;
    }
    return [self initWithURL:[NSURL fileURLWithPath:path] options:0 error:NULL];
}

- (id)initSymbolicLinkWithDestination:(NSString *)path
{
    if (!path) {
        [self release];
        return nil;
    }
    return [self initSymbolicLinkWithDestinationURL:[NSURL fileURLWithPath:path]];
}

- (NSString *)symbolicLinkDestination
{
    return [[self symbolicLinkDestinationURL] path];
}

- (NSImage *)icon
{
    return objc_getAssociatedObject(self, &kNSFileWrapperIconKey);
}

- (void)setIcon:(NSImage *)anImage
{
    objc_setAssociatedObject(self, &kNSFileWrapperIconKey, anImage, OBJC_ASSOCIATION_RETAIN);
}

- (BOOL)writeToFile:(NSString *)path
         atomically:(BOOL)atomicFlag
    updateFilenames:(BOOL)updateFilenamesFlag
{
    if (!path)
        return NO;
    NSFileWrapperWritingOptions opts = 0;
    if (atomicFlag)
        opts |= NSFileWrapperWritingAtomic;
    if (updateFilenamesFlag)
        opts |= NSFileWrapperWritingWithNameUpdating;
    return [self writeToURL:[NSURL fileURLWithPath:path]
                    options:opts
        originalContentsURL:nil
                      error:NULL];
}

- (BOOL)needsToBeUpdatedFromPath:(NSString *)path
{
    if (!path)
        return NO;
    return ![self matchesContentsOfURL:[NSURL fileURLWithPath:path]];
}

- (BOOL)updateFromPath:(NSString *)path
{
    if (!path)
        return NO;
    if (![self needsToBeUpdatedFromPath:path])
        return YES;
    return [self readFromURL:[NSURL fileURLWithPath:path] options:0 error:NULL];
}

@end
