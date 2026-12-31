#import <AppKit/NSPathControl.h>

#import "AppKit/NSRaise.h"
#import <objc/runtime.h>
static char kNSPathControlDelegateKey;
static char kNSPathControlDragMasksKey;
static char kNSPathControlMenuKey;

@implementation NSPathControl

-(BOOL)isFlipped {
   return YES;
}

- (NSPathStyle)pathStyle
{
	NSPathCell *cell = [self cell];
	return [cell pathStyle];
}

- (void)setPathStyle:(NSPathStyle)style
{
	NSPathCell *cell = [self cell];
	[cell setPathStyle: style];
}

- (NSColor *) backgroundColor
{
	NSPathCell *cell = [self cell];
	return [cell backgroundColor];
}

- (void)setBackgroundColor:(NSColor *)color
{
	NSPathCell *cell = [self cell];
	[cell setBackgroundColor: color];
}

- (NSPathComponentCell *)clickedPathComponentCell
{
	NSPathCell *cell = [self cell];
	return [cell clickedPathComponentCell];
}

- (NSArray *)pathComponentCells
{
	NSPathCell *cell = [self cell];
	return [cell pathComponentCells];
}

- (void)setPathComponentCells:(NSArray *)cells
{
	NSPathCell *cell = [self cell];
	[cell setPathComponentCells: cells];
}


- (SEL)doubleAction
{
	NSPathCell *cell = [self cell];
	return [cell doubleAction];
}

- (void)setDoubleAction:(SEL)action
{
	NSPathCell *cell = [self cell];
	[cell setDoubleAction: action];
}

- (NSURL *)URL
{
	NSPathCell *cell = [self cell];
	return [cell URL];
}
- (void)setURL:(NSURL *)url
{
	NSPathCell *cell = [self cell];
	[cell setURL: url];
}

- (id < NSPathControlDelegate >)delegate
{
	return objc_getAssociatedObject(self,&kNSPathControlDelegateKey);
}

- (void)setDelegate:(id < NSPathControlDelegate >)delegate
{
	objc_setAssociatedObject(self,&kNSPathControlDelegateKey,delegate,OBJC_ASSOCIATION_ASSIGN);
}

- (void)setDraggingSourceOperationMask:(NSDragOperation)mask forLocal:(BOOL)isLocal
{
	NSMutableDictionary *masks=objc_getAssociatedObject(self,&kNSPathControlDragMasksKey);
	if(masks==nil){
		masks=[NSMutableDictionary dictionary];
		objc_setAssociatedObject(self,&kNSPathControlDragMasksKey,masks,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	}
	[masks setObject:[NSNumber numberWithUnsignedInteger:mask] forKey:[NSNumber numberWithBool:isLocal]];
}

- (NSDragOperation)draggingSourceOperationMaskForLocal:(BOOL)isLocal
{
	NSDictionary *masks=objc_getAssociatedObject(self,&kNSPathControlDragMasksKey);
	NSNumber *mask=[masks objectForKey:[NSNumber numberWithBool:isLocal]];
	return mask!=nil ? (NSDragOperation)[mask unsignedIntegerValue] : NSDragOperationCopy;
}

- (NSMenu *)menu
{
	return objc_getAssociatedObject(self,&kNSPathControlMenuKey);
}

- (void)setMenu:(NSMenu *)menu
{
	objc_setAssociatedObject(self,&kNSPathControlMenuKey,menu,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

+ (void) initialize
{
	if (self == [NSPathControl class]) {
		[self setCellClass: [NSPathCell class]];
	}
}

@end
