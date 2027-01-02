/* Copyright (c) 2007 Dirk Theisen

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSConcreteDirectoryEnumerator.h>
#import <Block.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSError.h>
#import <Foundation/NSURL.h>
#include <sys/stat.h>

static NSArray *visibleContents(NSFileManager *fm, NSString *path, NSUInteger options, NSError **error)
{
    NSArray *contents = [fm contentsOfDirectoryAtPath:path error:error];

    if (contents == nil)
        return nil;

    if (options & NSDirectoryEnumerationSkipsHiddenFiles) {
        NSMutableArray *visible = [NSMutableArray array];
        NSString *name;
        for (name in contents) {
            if ([name hasPrefix:@"."])
                continue;
#ifdef UF_HIDDEN
            NSString *fullPath = [path stringByAppendingPathComponent:name];
            struct stat st;
            if (lstat([fullPath fileSystemRepresentation], &st) == 0 && (st.st_flags & UF_HIDDEN))
                continue;
#endif
            [visible addObject:name];
        }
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

/* Marker queued in list: yields its path again as the post-order
   duplicate of a directory (NSDirectoryEnumerationIncludesDirectoriesPostOrder). */
@interface NSDirectoryEnumeratorPostMarker : NSObject {
	NSString *_path;
}
- (id)initWithPath:(NSString *)path;
- (NSString *)path;
@end

@implementation NSDirectoryEnumeratorPostMarker
- (id)initWithPath:(NSString *)path
{
	if ((self = [super init])) {
		_path = [path retain];
	}
	return self;
}
- (NSString *)path { return _path; }
- (void)dealloc
{
	[_path release];
	[super dealloc];
}
@end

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
	if (errorHandler != NULL)
		Block_release(errorHandler);
	[super dealloc];
}

- (BOOL)_reportError:(NSError *)error relativePath:(NSString *)relativePath
{
	NSURL *url;

	if (errorHandler == NULL)
		return YES;

	if (relativePath == nil || [relativePath length] == 0)
		url = (startURL != nil) ? startURL : [NSURL fileURLWithPath:startPath];
	else if (startURL != nil)
		url = [startURL URLByAppendingPathComponent:relativePath];
	else
		url = [NSURL fileURLWithPath:[startPath stringByAppendingPathComponent:relativePath]];

	return errorHandler(url, error);
}

- (NSString*) description
{
	NSMutableArray *visible = [NSMutableArray array];
	for (id item in list)
		if (![item isKindOfClass:[NSDirectoryEnumeratorPostMarker class]])
			[visible addObject:item];
	return [NSString stringWithFormat: @"%@, to enumerate: %@", [super description], visible];
}

- (id)initWithPath: (NSString*)aPath options: (NSUInteger)mask errorHandler: (BOOL (^)(NSURL *url, NSError *error))handler
{
    if ((self = [super init])) {
	NSError *error = nil;
        NSArray *contents;

        startPath = [aPath copy];
        options = mask;
        level = 1;
        enumeratingPostOrder = NO;
        fm = [[NSFileManager defaultManager] retain];
	errorHandler = handler ? Block_copy(handler) : NULL;
        contents = visibleContents(fm, aPath, mask, &error);
	if (contents == nil && error != nil && ![self _reportError:error relativePath:@""])
		contents = nil;
        list = [contents mutableCopy];
        lastFilePath = @"";
    }
    return self;
}

- (id)initWithPath: (NSString*)aPath options: (NSUInteger)mask
{
    return [self initWithPath:aPath options:mask errorHandler:NULL];
}

- (id)initWithPath: (NSString*)aPath
{
    return [self initWithPath:aPath options:0];
}

- (id)initWithURL: (NSURL*)url options: (NSUInteger)mask errorHandler: (BOOL (^)(NSURL *url, NSError *error))handler
{
    if ((self = [self initWithPath:[url path] options:mask errorHandler:handler])) {
        startURL = [url retain];
        level = 0;
    }
    return self;
}

- (id)initWithURL: (NSURL*)url options: (NSUInteger)mask
{
    return [self initWithURL:url options:mask errorHandler:NULL];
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

- (NSUInteger) level
{
	return level;
}

- (BOOL) isEnumeratingDirectoryPostOrder
{
	return enumeratingPostOrder;
}

- (id) nextObject
{
	NSString* result = nil;
	BOOL isPostYield = NO;
	BOOL postOrderMode = (options & NSDirectoryEnumerationIncludesDirectoriesPostOrder) != 0;

	/* Host probe (out/F98 F98-probe golden): in post-order mode a
	   directory is yielded twice (pre, then post after its contents);
	   SkipsSubdirectoryDescendants and skipDescendants still apply. */
	if (!enumeratingPostOrder &&
	    [[lastFileAttributes fileType] isEqualToString: NSFileTypeDirectory]) {
		BOOL descend = !skipDescendents &&
		    !(options & NSDirectoryEnumerationSkipsSubdirectoryDescendants) &&
		    !((options & NSDirectoryEnumerationSkipsPackageDescendants) &&
		      isPackagePath(lastFilePath));
		if (descend) {
			// Add all files in the directory to the list,
			// after making them relative to the lastFilePath:
			NSString* lastFilePathAbs = [startPath stringByAppendingPathComponent: lastFilePath];
			NSError *dirError = nil;
			NSArray* dirContent = visibleContents(fm, lastFilePathAbs, options, &dirError);

			if (dirContent == nil && dirError != nil &&
			    ![self _reportError:dirError relativePath:lastFilePath]) {
				[list removeAllObjects];
				skipDescendents = NO;
				level = (startURL != nil) ? 0 : 1;
				enumeratingPostOrder = NO;
				return nil;
			}

			NSUInteger inserted = 0;
			if ([dirContent count]) {
				NSEnumerator* dirContentEnumerator = [dirContent reverseObjectEnumerator];
				NSString* filename;

				while ((filename = [dirContentEnumerator nextObject])) {
					NSString* filePath = [lastFilePath stringByAppendingPathComponent: filename];
					[list insertObject: filePath atIndex: 0];
					inserted++;
				}
			}
			if (postOrderMode)
				[list insertObject:[[[NSDirectoryEnumeratorPostMarker alloc] initWithPath:lastFilePath] autorelease]
					     atIndex:inserted];
		}
		else if (postOrderMode) {
			[list insertObject:[[[NSDirectoryEnumeratorPostMarker alloc] initWithPath:lastFilePath] autorelease]
				     atIndex:0];
		}
	}

	if ([list count] > 0) {
		id head = [[list objectAtIndex: 0] retain];
		[list removeObjectAtIndex: 0];
		if ([head isKindOfClass:[NSDirectoryEnumeratorPostMarker class]]) {
			result = [[(NSDirectoryEnumeratorPostMarker *)head path] retain];
			isPostYield = YES;
			[head release];
		}
		else {
			result = head;
		}
		result = [result autorelease];
	}

	if (result) {
		[self setLastFilePath: result];
		level = [[result pathComponents] count];
		enumeratingPostOrder = isPostYield;
	}
	else {
		level = (startURL != nil) ? 0 : 1;
		enumeratingPostOrder = NO;
	}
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
