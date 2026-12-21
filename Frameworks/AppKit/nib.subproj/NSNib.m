/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSNib.h>
#import <Foundation/NSURL.h>
#import <AppKit/NSRaise.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSNibLoading.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSTableCornerView.h>
#import <CoreAutoLayout/CoreAutoLayout.h>
#import "NSIBObjectData.h"
#import "NSNibHelpConnector.h"
#import "NSCustomObject.h"
#import "NSNibArchiveDecoder.h"
#import <UIFoundation/UIFoundation.h>

NSString * const NSNibOwner=@"NSOwner";
NSString * const NSNibTopLevelObjects=@"NSNibTopLevelObjects";

@implementation NSNib

/* Docs/specs/nib-archive.md 2: a nib directory holds version-tagged
 * `keyedobjects-<tag>.nib` components; the highest accepted tag is opened.
 * The unversioned `keyedobjects.nib` is used only when no accepted tag is
 * present.  `runtime.nib` is never selected when a keyedobjects file exists.
 * Accepted tags were pinned by host `open` probes (six tags).
 */
+(NSString *)componentPathForNibPath:(NSString *)path {
    NSFileManager *fm = [NSFileManager defaultManager];
    BOOL isDirectory = NO;
    if (![fm fileExistsAtPath:path isDirectory:&isDirectory] || !isDirectory)
        return path;

    static NSString *const acceptedTags[] = {
        @"150000", @"140000", @"130000", @"120000",
        @"110000", @"101500", @"101300"
    };
    NSUInteger i;
    for (i = 0; i < sizeof(acceptedTags) / sizeof(*acceptedTags); i++) {
        NSString *name = [NSString stringWithFormat:@"keyedobjects-%@.nib",
                          acceptedTags[i]];
        NSString *candidate = [path stringByAppendingPathComponent:name];
        if ([fm fileExistsAtPath:candidate]) return candidate;
    }

    NSString *plain = [path stringByAppendingPathComponent:@"keyedobjects.nib"];
    if ([fm fileExistsAtPath:plain]) return plain;

    return path;
}

-initWithContentsOfFile:(NSString *)path {

    NIBDEBUG(@"initWithContentsOfFile: %@", path);
    
   NSString *keyedobjects=[NSNib componentPathForNibPath:path];

   if((_data=[[NSData alloc] initWithContentsOfFile:keyedobjects])==nil){
    [self release];
    return nil;
   }

   _allObjects=[NSMutableArray new];
   
   return self;
}

-initWithContentsOfURL:(NSURL *)url {

    NIBDEBUG(@"initWithContentsOfURL: %@", url);

    if(![url isFileURL]){
    [self release];
    return nil;
   }
   
   return [self initWithContentsOfFile:[url path]];
}

-initWithNibNamed:(NSString *)name bundle:(NSBundle *)bundle {

    NIBDEBUG(@"initWithNibNamed: %@ bundle: %@", name, bundle);

    if(bundle==nil)
    bundle = [NSBundle mainBundle];
    
   NSString *path=[bundle pathForResource:name ofType:@"nib"];
   
   if(path==nil){
    NSLog(@"%s: unable to init nib with name '%@'", __PRETTY_FUNCTION__, name);
    [self release];
    return nil;
   }
   
   self = [self initWithContentsOfFile:path];
   if(self != nil)
    _bundle = [bundle retain];
   return self;
}

-(instancetype)initWithNibData:(NSData *)nibData bundle:(NSBundle *)bundle {
   NIBDEBUG(@"initWithNibData: (%lu bytes) bundle: %@", (unsigned long)[nibData length], bundle);

   if(nibData == nil || [nibData length] == 0){
    [self release];
    return nil;
   }

   self = [super init];
   if(self == nil)
    return nil;

   _data = [nibData copy];
   _allObjects = [NSMutableArray new];
   _bundle = [(bundle != nil ? bundle : [NSBundle mainBundle]) retain];
   return self;
}

-(void)dealloc {
   [_data release];
   [_allObjects release];
   [_bundle release];
   [super dealloc];
}

-unarchiver:(NSKeyedUnarchiver *)unarchiver didDecodeObject:object {
   if(object!=nil)
    [_allObjects addObject:object];
   return object;
}

-(void)unarchiver:(NSKeyedUnarchiver *)unarchiver willReplaceObject:object withObject:replacement {
   if(object!=nil && replacement!=nil){
    NSUInteger index=[_allObjects indexOfObjectIdenticalTo:object];
    if(index!=NSNotFound)
     [_allObjects replaceObjectAtIndex:index withObject:replacement];
   }
}

-(NSDictionary *)externalNameTable {
   return _nameTable;
}

-(BOOL)instantiateNibWithExternalNameTable:(NSDictionary *)nameTable {
    
    NIBDEBUG(@"instantiateNibWithExternalNameTable: %@", nameTable);
    
   NSAutoreleasePool *pool=[NSAutoreleasePool new];
   [_allObjects removeAllObjects];
   _nameTable=[nameTable retain];
    id                 unarchiver = nil;
    NSIBObjectData    *objectData = nil;
    NSUInteger         i,count;
    NSMenu            *menu;
    NSArray           *topLevelObjects;
    
    if([NSNibArchiveDecoder isNibArchiveData:_data]){
       unarchiver=[[[NSNibArchiveDecoder alloc] initWithData:_data] autorelease];
       if(unarchiver == nil && [UINibDecoder isNibArchiveData:_data])
          unarchiver=[[[UINibDecoder alloc] initForReadingWithData:_data] autorelease];
       [unarchiver setDelegate:self];
    } else if([UINibDecoder isNibArchiveData:_data]){
       unarchiver=[[[UINibDecoder alloc] initForReadingWithData:_data] autorelease];
       [unarchiver setDelegate:self];
    } else {
       unarchiver=[[[NSKeyedUnarchiver alloc] initForReadingWithData:_data] autorelease];
       [unarchiver setDelegate:self];
       /* Class remapping is a keyed-unarchiver SPI for old bplist nibs. */
       [unarchiver setClass:[NSTableCornerView class] forClassName:@"_NSCornerView"];
       [unarchiver setClass:[NSNibHelpConnector class] forClassName:@"NSIBHelpConnector"];
    }
    
    objectData=[unarchiver decodeObjectForKey:@"IB.objectdata"];
    [objectData buildConnectionsWithNameTable:_nameTable];

    /* Activate archived Auto Layout constraints post-decode BEFORE awakeFromNib
     * fires, matching macOS AppKit nib-loading lifecycle order. */
    NSMutableArray *constraintsToActivate = [NSMutableArray array];
    if([unarchiver respondsToSelector:@selector(archivedConstraints)]){
       NSArray *decodedConstraints = [unarchiver archivedConstraints];
       for(id c in decodedConstraints){
          if([c isKindOfClass:[NSLayoutConstraint class]] &&
             [constraintsToActivate indexOfObjectIdenticalTo:c] == NSNotFound){
             [constraintsToActivate addObject:c];
          }
       }
    }
    for(id obj in _allObjects){
       if([obj isKindOfClass:[NSLayoutConstraint class]] &&
          [constraintsToActivate indexOfObjectIdenticalTo:obj] == NSNotFound){
          [constraintsToActivate addObject:obj];
       }
    }
    if([constraintsToActivate count] > 0){
       [objectData activateArchivedConstraints:constraintsToActivate];
    }

	if((menu=[objectData mainMenu])!=nil) {
		// Rename the first item to have the application name.
		if ([menu numberOfItems] > 0) {
			NSMenuItem *firstItem = [menu itemAtIndex: 0];
			NSString *appName = [NSString stringWithFormat:@"!%@", [[[NSBundle mainBundle] localizedInfoDictionary] objectForKey:(NSString *)kCFBundleNameKey]];
			[firstItem setTitle: appName];
			[[firstItem submenu] setValue:@"NSAppleMenu" forKey:@"name"];
		}
		[NSApp setMainMenu:menu];
	}
	
    topLevelObjects = [objectData topLevelObjects];

    // Top-level objects are always retained - this echoes observed Cocoa behaviour
	[topLevelObjects makeObjectsPerformSelector:@selector(retain)];

    // if external table contains a mutable array for key NSNibTopLevelObjects,
	// then this array also retains all top-level objects,
    if([_nameTable objectForKey:NSNibTopLevelObjects]) {
        [[_nameTable objectForKey:NSNibTopLevelObjects] setArray:topLevelObjects];
	}

    count=[_allObjects count];

    for(i=0;i<count;i++){
     id object=[_allObjects objectAtIndex:i];
     
     if([object respondsToSelector:@selector(awakeFromNib)])
      [object awakeFromNib];
    }

    for(i=0;i<count;i++){
     id object=[_allObjects objectAtIndex:i];

     if([object respondsToSelector:@selector(postAwakeFromNib)])
      [object performSelector:@selector(postAwakeFromNib)];
    }

    [[objectData visibleWindows] makeObjectsPerformSelector:@selector(makeKeyAndOrderFront:) withObject:nil];
    
    [_nameTable release];
    _nameTable=nil;

    [pool release];

    return (objectData!=nil);
}

-(BOOL)instantiateNibWithOwner:owner topLevelObjects:(NSArray **)objects {

    NIBDEBUG(@"instantiateNibWithOwner: %@ topLevelObjects: ", owner);

    NSMutableArray      *topLevelObjects = (objects != NULL ? [[NSMutableArray alloc] init] : nil);
    NSMutableDictionary *nameTable = [NSMutableDictionary dictionary];
    if(owner != nil)
        [nameTable setObject:owner forKey:NSNibOwner];
    if(topLevelObjects != nil)
        [nameTable setObject:topLevelObjects forKey:NSNibTopLevelObjects];

    BOOL result = [self instantiateNibWithExternalNameTable:nameTable];
   
    if(objects != NULL){
        if(result)
            *objects = [NSArray arrayWithArray:topLevelObjects];
        [topLevelObjects release];
    }
   
    return result;
}

-(BOOL)instantiateWithOwner:owner topLevelObjects:(NSArray **)objects {
   return [self instantiateNibWithOwner:owner topLevelObjects:objects];
}

@end
