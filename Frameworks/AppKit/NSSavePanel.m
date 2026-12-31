/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>, 2008 Johannes Fortmann

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSSavePanel.h>
#import <AppKit/NSView.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSRaise.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>
#include <Block.h>

static char kSavePanelAllowedTypesKey;
static char kSavePanelAllowedContentTypesKey;
static char kSavePanelAllowsOtherKey;
static char kSavePanelCanCreateDirsKey;
static char kSavePanelNameFieldKey;
static char kSavePanelActiveW10Key;
static char kSavePanelShowsTagFieldKey;
static char kSavePanelTagNamesKey;
static char kSavePanelShowsContentTypesKey;
static char kSavePanelShowsHiddenFilesKey;

@implementation NSSavePanel

@dynamic allowedContentTypes;
@dynamic allowedFileTypes;
@dynamic allowsOtherFileTypes;
@dynamic canCreateDirectories;
@dynamic showsTagField;
@dynamic tagNames;
@dynamic showsContentTypes;
@dynamic showsHiddenFiles;

+(NSSavePanel *)savePanel {
   return [[self new] autorelease];
}

-(id)init {
   [super initWithContentRect:NSMakeRect(0,0,1,1) styleMask:NSTitledWindowMask|NSResizableWindowMask backing:NSBackingStoreBuffered defer:YES];

   _dialogTitle=@"Save";
   _filename=@"";
   _directory=[NSHomeDirectory() copy];
   _requiredFileType=@"";
   _treatsFilePackagesAsDirectories=NO;
   _accessoryView=nil;
   return self;
}

-(void)dealloc {
   [_dialogTitle release];
   [_filename release];
   [_directory release];
   [_requiredFileType release];
   [_accessoryView release];
   [super dealloc];
}

-(void)_setFilename:(NSString*)filename {
   @synchronized(self) {
      if(filename!=_filename) {
         [_filename release];
         _filename=[filename copy];
         if(_filename==nil) {
            _filename=@"";
         }
      }
   }
}

-(NSURL *)URL {
   NSString *path = [self filename];
   if ([path length] == 0)
      return nil;
   return [NSURL fileURLWithPath:path];
}

-(NSString *)filename {
   id ret=nil;
	@synchronized(self)
	{
		ret=[[_filename copy] autorelease];
	}
   return ret;
}

-(NSURL *)directoryURL {
   NSString *dir = [self directory];
   if ([dir length] == 0)
      return nil;
   return [NSURL fileURLWithPath:dir isDirectory:YES];
}

-(void)setDirectoryURL:(NSURL *)url {
   if (url != nil && [url isFileURL]) {
      [self setDirectory:[url path]];
   }
}

-(NSString *)nameFieldStringValue {
   NSString *v = objc_getAssociatedObject(self, &kSavePanelNameFieldKey);
   if (v != nil) return v;
   return [[self filename] lastPathComponent];
}

-(void)setNameFieldStringValue:(NSString *)value {
   objc_setAssociatedObject(self, &kSavePanelNameFieldKey, [value copy], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)_setActiveW10Panel:(id)panel {
   objc_setAssociatedObject(self, &kSavePanelActiveW10Key, panel, OBJC_ASSOCIATION_ASSIGN);
}

-(id)_activeW10Panel {
   return objc_getAssociatedObject(self, &kSavePanelActiveW10Key);
}

-(NSInteger)runModalForDirectory:(NSString *)directory file:(NSString *)file {
   [self _setFilename:file];
   if (directory != nil)
      [self setDirectory:directory];
   return [[NSDisplay currentDisplay] savePanel:self runModalForDirectory:[self directory] file:file];
}

-(NSInteger)runModal {
   NSString *initialFile = [self nameFieldStringValue];
   return [[NSDisplay currentDisplay] savePanel:self runModalForDirectory:[self directory] file:(initialFile ? initialFile : @"")];
}

-(NSString *)directory {
   return _directory;
}

-(BOOL)treatsFilePackagesAsDirectories {
   return _treatsFilePackagesAsDirectories;
}

-(NSView *)accessoryView {
   return _accessoryView;
}

-(void)setTitle:(NSString *)title {
   title=[title copy];
   [_dialogTitle release];
   _dialogTitle=title;
}

-(void)setDirectory:(NSString *)directory {
   directory=[directory copy];
   [_directory release];
   _directory=directory;
}

-(void)setRequiredFileType:(NSString *)type {
	@synchronized(self)
	{
		type=[type copy];
		[_requiredFileType release];
		_requiredFileType=type;
	}
}

-(NSString*)requiredFileType
{
   id ret=nil;
	@synchronized(self)
	{
		ret=[[_requiredFileType copy] autorelease];
	}
   return ret;
}

-(void)setMessage:(NSString*)message
{
	@synchronized(self)
	{
		if(_message!=message)
		{
			[_message release];
			_message=[message copy];
		}
	}
}

-(NSString*)message
{
   id ret=nil;
	@synchronized(self)
	{
		ret=[[_message copy] autorelease];
	}
   return ret;
}

-(void)setPrompt:(NSString*)prompt
{
	@synchronized(self)
	{
		if(_prompt!=prompt)
		{
			[_prompt release];
			_prompt=[prompt copy];
		}
	}
}

-(NSString*)prompt
{
	id ret=nil;
	@synchronized(self)
	{
		ret=[[_prompt copy] autorelease];
	}
	return ret;
}


-(void)setTreatsFilePackagesAsDirectories:(BOOL)flag {
   _treatsFilePackagesAsDirectories=flag;
}

-(void)setAccessoryView:(NSView *)view {
   view=[view retain];
   [_accessoryView release];
   _accessoryView=view;
}

-(void)setCanCreateDirectories:(BOOL)value {
   objc_setAssociatedObject(self, &kSavePanelCanCreateDirsKey, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)canCreateDirectories {
   NSNumber *n = objc_getAssociatedObject(self, &kSavePanelCanCreateDirsKey);
   return n ? [n boolValue] : NO;
}

-(void)setAllowedContentTypes:(NSArray *)types {
   NSArray *copied = (types != nil) ? [types copy] : [[NSArray alloc] init];
   objc_setAssociatedObject(self, &kSavePanelAllowedContentTypesKey, copied, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if ([copied count] == 0) {
      objc_setAssociatedObject(self, &kSavePanelAllowedTypesKey, nil, OBJC_ASSOCIATION_COPY_NONATOMIC);
   } else {
      NSMutableArray *bridged = [NSMutableArray arrayWithCapacity:[copied count]];
      for (id obj in copied) {
         NSString *ext = nil;
         if ([obj respondsToSelector:@selector(preferredFilenameExtension)])
            ext = [obj preferredFilenameExtension];
         if (ext != nil && [ext length] > 0) {
            [bridged addObject:ext];
         } else if ([obj respondsToSelector:@selector(identifier)]) {
            NSString *ident = [obj identifier];
            if (ident != nil && [ident length] > 0)
               [bridged addObject:ident];
         }
      }
      objc_setAssociatedObject(self, &kSavePanelAllowedTypesKey, bridged, OBJC_ASSOCIATION_COPY_NONATOMIC);
   }
   [copied release];
}

-(NSArray *)allowedContentTypes {
   NSArray *cts = objc_getAssociatedObject(self, &kSavePanelAllowedContentTypesKey);
   return cts ? cts : [NSArray array];
}

-(void)setAllowedFileTypes:(NSArray *)value {
   objc_setAssociatedObject(self, &kSavePanelAllowedTypesKey, value, OBJC_ASSOCIATION_COPY_NONATOMIC);
   if (value == nil || [value count] == 0) {
      objc_setAssociatedObject(self, &kSavePanelAllowedContentTypesKey, [NSArray array], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   } else {
      NSMutableArray *bridged = [NSMutableArray arrayWithCapacity:[value count]];
      for (id entry in value) {
         if (![entry isKindOfClass:[NSString class]])
            continue;
         NSString *s = (NSString *)entry;
         UTType *ut = nil;
         if ([s rangeOfString:@"."].location != NSNotFound) {
            ut = [UTType typeWithIdentifier:s];
         }
         if (ut == nil) {
            ut = [UTType typeWithFilenameExtension:s];
         }
         if (ut != nil) {
            [bridged addObject:ut];
         }
      }
      objc_setAssociatedObject(self, &kSavePanelAllowedContentTypesKey, bridged, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
}

-(NSArray *)allowedFileTypes {
   return objc_getAssociatedObject(self, &kSavePanelAllowedTypesKey);
}

-(void)setAllowsOtherFileTypes:(BOOL)value {
   objc_setAssociatedObject(self, &kSavePanelAllowsOtherKey, [NSNumber numberWithBool:value], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)allowsOtherFileTypes {
   NSNumber *n = objc_getAssociatedObject(self, &kSavePanelAllowsOtherKey);
   return n ? [n boolValue] : NO;
}

-(void)setShowsTagField:(BOOL)flag {
   objc_setAssociatedObject(self, &kSavePanelShowsTagFieldKey, [NSNumber numberWithBool:flag], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)showsTagField {
   NSNumber *n = objc_getAssociatedObject(self, &kSavePanelShowsTagFieldKey);
   return n ? [n boolValue] : YES;
}

-(void)setTagNames:(NSArray *)tagNames {
   objc_setAssociatedObject(self, &kSavePanelTagNamesKey, tagNames, OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSArray *)tagNames {
   if (![self showsTagField])
      return nil;
   NSArray *tags = objc_getAssociatedObject(self, &kSavePanelTagNamesKey);
   return tags ? tags : [NSArray array];
}

-(void)setShowsContentTypes:(BOOL)flag {
   objc_setAssociatedObject(self, &kSavePanelShowsContentTypesKey, [NSNumber numberWithBool:flag], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)showsContentTypes {
   NSNumber *n = objc_getAssociatedObject(self, &kSavePanelShowsContentTypesKey);
   return n ? [n boolValue] : NO;
}

-(void)setShowsHiddenFiles:(BOOL)flag {
   objc_setAssociatedObject(self, &kSavePanelShowsHiddenFilesKey, [NSNumber numberWithBool:flag], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)showsHiddenFiles {
   NSNumber *n = objc_getAssociatedObject(self, &kSavePanelShowsHiddenFilesKey);
   return n ? [n boolValue] : NO;
}

-(void)ok:(id)sender {
   id active = [self _activeW10Panel];
   if (active != nil && [active respondsToSelector:@selector(accept:)]) {
      [active performSelector:@selector(accept:) withObject:sender];
   } else {
      [NSApp stopModalWithCode:NSFileHandlingPanelOKButton];
   }
}

-(void)cancel:(id)sender {
   id active = [self _activeW10Panel];
   if (active != nil && [active respondsToSelector:@selector(cancel:)]) {
      [active performSelector:@selector(cancel:) withObject:sender];
   } else {
      [NSApp stopModalWithCode:NSFileHandlingPanelCancelButton];
   }
}

-(void)_edenSheetDidEnd:(NSSavePanel *)panel returnCode:(NSInteger)returnCode contextInfo:(void *)contextInfo {
   (void)panel;
   if (contextInfo != NULL) {
      void (^handler)(NSInteger) = (void (^)(NSInteger))contextInfo;
      handler(returnCode);
      Block_release(handler);
   }
}

-(void)beginSheetModalForWindow:(NSWindow *)window
              completionHandler:(void (^)(NSInteger result))handler {
   void *ctx = handler ? (void *)Block_copy(handler) : NULL;
   NSString *dir = [self directory];
   NSString *name = [self nameFieldStringValue];
   [self beginSheetForDirectory:dir
                           file:(name ? name : @"")
                 modalForWindow:window
                  modalDelegate:self
                 didEndSelector:@selector(_edenSheetDidEnd:returnCode:contextInfo:)
                    contextInfo:ctx];
}

- (void)beginSheetForDirectory:(NSString *)path
						  file:(NSString *)name 
				modalForWindow:(NSWindow *)docWindow
				 modalDelegate:(id)modalDelegate 
				didEndSelector:(SEL)didEndSelector 
				   contextInfo:(void *)contextInfo
{
	[self _setFilename:name];
	if (path != nil)
		[self setDirectory:path];
	[[NSDisplay currentDisplay] beginSheetForSavePanel:self modalForWindow:docWindow modalDelegate:modalDelegate didEndSelector:didEndSelector contextInfo:contextInfo];
}

@end
