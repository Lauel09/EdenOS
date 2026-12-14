/* Copyright (c) 2007 Dirk Theisen

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSConcreteDirectoryEnumerator.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSURL.h>

static NSArray *visibleContents(NSFileManager *fm, NSString *path, NSUInteger options)
{
    NSArray *contents = [fm directoryContentsAtPath:path];

    if (options & NSDirectoryEnumerationSkipsHiddenFiles) {
        NSMutableArray *visible = [NSMutableArray array];
        NSString *name;
        for (name in contents)
            if (![name hasPrefix:@"."])
                [visible addObject:name];
        return visible;
    }
    return contents;
}

/* Package detection without LaunchServices: a directory carrying a known
   bundle extension is treated as a package. */
static BOOL isPackagePath(NSString *path)
{
    static NSArray *extensions = nil;
    if (extensions == nil)
        extensions = [[NSArray alloc] initWithObjects:@"app", @"bundle", @"framework",
            @"plugin", @"kext", @"xpc", @"pkg", @"prefPane", @"saver", @"qlgenerator",
            @"mdimporter", @"appex", @"systemextension", nil];
    return [[path pathExtension] length] > 0 &&
           [extensions containsObject:[path pathExtension]];
}

@implementation NSConcreteDirectoryEnumerator

- (void) skipDescendents
{
	skipDescendents = YES;
}

- (void) dealloc
{
	[startPath release];
	[startURL release];
	[list release];
	[lastFilePath release];
	[lastFileAttributes release];
	[fm release];
	[super dealloc];
}

- (NSString*) description
{
	return [NSString stringWithFormat: @"%@, to enumerate: %@", [super description], list];
}

- (id)initWithPath: (NSString*)aPath options: (NSUInteger)mask
{
    if ((self = [super init])) {
        startPath = [aPath copy];
        options = mask;
        fm = [[NSFileManager defaultManager] retain];
        list = [visibleContents(fm, aPath, mask) mutableCopy];
        lastFilePath = @"";
    }
    return self;
}

- (id)initWithPath: (NSString*)aPath
{
    return [self initWithPath:aPath options:0];
}

- (id)initWithURL: (NSURL*)url options: (NSUInteger)mask
{
    if ((self = [self initWithPath:[url path] options:mask])) {
        startURL = [url retain];
    }
    return self;
}

- (void) setLastFilePath: (NSString*) aPath
	/*" Sets the lastFilePath (relative) to aPath and its file attributes. "*/
{
	NSString* fullPath  = [startPath stringByAppendingPathComponent: aPath];
	NSDictionary* attrs = [fm fileAttributesAtPath: fullPath
									  traverseLink: NO];

	[lastFilePath release];
	lastFilePath = [aPath retain];

	[lastFileAttributes release];
	lastFileAttributes = [attrs retain];
}

- (id) nextObject
{
	NSString* result = nil;
	if ([[lastFileAttributes fileType] isEqualToString: NSFileTypeDirectory]) {
		BOOL descend = !skipDescendents &&
		    !(options & NSDirectoryEnumerationSkipsSubdirectoryDescendants);
		if (descend && (options & NSDirectoryEnumerationSkipsPackageDescendants) &&
		    isPackagePath(lastFilePath))
			descend = NO;
		if (descend) {
			// Add all files in the directory to the list,
			// after making them relative to the lastFilePath:
			NSString* lastFilePathAbs = [startPath stringByAppendingPathComponent: lastFilePath];
			NSArray* dirContent = visibleContents(fm, lastFilePathAbs, options);

			if ([dirContent count]) {
				NSEnumerator* dirContentEnumerator = [dirContent reverseObjectEnumerator];
				NSString* filename;

				while ((filename = [dirContentEnumerator nextObject])) {
					NSString* filePath = [lastFilePath stringByAppendingPathComponent: filename];
					[list insertObject: filePath atIndex: 0];
				}
			}
		}
	}

	if ([list count] > 0) {
		result = [[[list objectAtIndex: 0] retain] autorelease];
		[list removeObjectAtIndex: 0];
	}

	if (result) [self setLastFilePath: result];
	skipDescendents = NO;

	if (result && startURL != nil) {
		if (options & NSDirectoryEnumerationProducesRelativePathURLs)
			return [NSURL URLWithString:result relativeToURL:startURL];
		return [startURL URLByAppendingPathComponent:result];
	}
	return result;
}

- (NSDictionary*) directoryAttributes
{
	if (startURL != nil)
		return nil;
	return [fm fileAttributesAtPath: startPath traverseLink: NO];
}

- (NSDictionary*) fileAttributes
{
	if (startURL != nil)
		return nil;
	return lastFileAttributes;
}

- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state objects:(id *)stackbuf count:(NSUInteger)len
{
	++state->state;
	state->itemsPtr = stackbuf;
	state->mutationsPtr = (unsigned long *)self;

	id next = [self nextObject];
	if (nil == next) return 0;

	stackbuf[0] = next;
	return 1;
}

@end
