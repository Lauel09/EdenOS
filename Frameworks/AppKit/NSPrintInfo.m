/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSPrintInfo.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSThread.h>
#import <ApplicationServices/ApplicationServices.h>

NSString * const NSPrintPrinter=@"NSPrinter";
NSString * const NSPrintPrinterName=@"NSPrinterName";
NSString * const NSPrintJobDisposition=@"NSJobDisposition";
NSString * const NSPrintDetailedErrorReporting=@"NSDetailedErrorReporting";

NSString * const NSPrintSpoolJob = @"NSPrintSpoolJob";
NSString * const NSPrintPreviewJob = @"NSPrintPreviewJob";
NSString * const NSPrintSaveJob = @"NSPrintSaveJob";
NSString * const NSPrintCancelJob = @"NSPrintCancelJob";

NSString * const NSPrintSavePath = @"NSSavePath";
NSString * const NSPrintJobSavingURL = @"NSJobSavingURL";

NSString * const NSPrintCopies=@"NSCopies";
NSString * const NSPrintAllPages=@"NSPrintAllPages";
NSString * const NSPrintFirstPage=@"NSFirstPage";
NSString * const NSPrintLastPage=@"NSLastPage";

NSString * const NSPrintPaperName=@"NSPaperName";
NSString * const NSPrintPaperSize=@"NSPaperSize";
NSString * const NSPrintOrientation=@"NSOrientation";

NSString * const NSPrintHorizontalPagination=@"NSHorizonalPagination";
NSString * const NSPrintVerticalPagination=@"NSVerticalPagination";

NSString * const NSPrintTopMargin=@"NSTopMargin";
NSString * const NSPrintBottomMargin=@"NSBottomMargin";
NSString * const NSPrintLeftMargin=@"NSLeftMargin";
NSString * const NSPrintRightMargin=@"NSRightMargin";
NSString * const NSPrintHorizontallyCentered=@"NSHorizontallyCentered";
NSString * const NSPrintVerticallyCentered=@"NSVerticallyCentered";

NSString * const NSPrintHeaderAndFooter=@"NSPrintHeaderAndFooter";

@implementation NSPrintInfo

+(NSPrintInfo *)sharedPrintInfo {
   return NSThreadSharedInstance(@"NSPrintInfo");
}

-(id)initWithDictionary:(NSDictionary *)dictionary {
   _attributes=[[NSMutableDictionary alloc] initWithDictionary:dictionary];
   return self;
}

-(id)init {
   NSDictionary *defaults= [NSDictionary dictionaryWithObjectsAndKeys:
						   [NSNumber numberWithInt: 1],		NSPrintCopies,
						   [NSNumber numberWithBool: YES],	NSPrintAllPages,
							@"US Letter",					NSPrintPaperName,
							[NSValue valueWithSize: NSMakeSize(612, 792)], NSPrintPaperSize,
							[NSNumber numberWithDouble: 36.0], NSPrintTopMargin,
							[NSNumber numberWithDouble: 36.0], NSPrintLeftMargin,
							[NSNumber numberWithDouble: 36.0], NSPrintRightMargin,
							[NSNumber numberWithDouble: 36.0], NSPrintBottomMargin,
							[NSNumber numberWithUnsignedInteger: NSPortraitOrientation], NSPrintOrientation,
							nil];
    
   return [self initWithDictionary:defaults];
}

-(void)dealloc {
   [_attributes release];
   [super dealloc];
}

-(id)copyWithZone:(NSZone *)zone {
   NSPrintInfo *copy=NSCopyObject(self,0,zone);
   
   copy->_attributes=[_attributes mutableCopy];
   
   return copy;
}

-(NSMutableDictionary *)dictionary {
   return _attributes;
}

-(NSPrinter *)printer {
   return [_attributes objectForKey:NSPrintPrinter];
}

-(NSString *)jobDisposition {
   return [_attributes objectForKey:NSPrintJobDisposition];
}

-(NSString *)paperName {
   return [_attributes objectForKey:NSPrintPaperName];
}

-(NSSize)paperSize {
   return [[_attributes objectForKey:NSPrintPaperSize] sizeValue];
}

-(NSPrintingOrientation)orientation {
   return [[_attributes objectForKey:NSPrintOrientation] unsignedIntegerValue];
}

-(NSPrintingPaginationMode)horizontalPagination {
   return [[_attributes objectForKey:NSPrintHorizontalPagination] unsignedIntegerValue];
}

-(NSPrintingPaginationMode)verticalPagination {
   return [[_attributes objectForKey:NSPrintVerticalPagination] unsignedIntegerValue];
}

-(CGFloat)topMargin {
   return [[_attributes objectForKey:NSPrintTopMargin] doubleValue];
}

-(CGFloat)bottomMargin {
   return [[_attributes objectForKey:NSPrintBottomMargin] doubleValue];
}

-(CGFloat)leftMargin {
   return [[_attributes objectForKey:NSPrintLeftMargin] doubleValue];
}

-(CGFloat)rightMargin {
   return [[_attributes objectForKey:NSPrintRightMargin] doubleValue];
}

-(BOOL)isHorizontallyCentered {
   return [[_attributes objectForKey:NSPrintHorizontallyCentered] boolValue];
}

-(BOOL)isVerticallyCentered {
   return [[_attributes objectForKey:NSPrintVerticallyCentered] boolValue];
}

-(NSString *)localizedPaperName {
   return [self paperName];
}

-(NSRect)imageablePageBounds {
   NSRect       result;
   NSValue     *imageable=[_attributes objectForKey:@"_imageableRect"];
   
   if(imageable!=nil)
    result=[imageable rectValue];
   else {
    result.origin.x=0;
    result.origin.y=0;
    result.size=[self paperSize];
   }
   
   if([self orientation]==NSLandscapeOrientation){
    NSRect portrait=result;
    
    result.origin.x=portrait.origin.y;
    result.size.width=portrait.size.height;
    result.origin.y=portrait.origin.x;
    result.size.height=portrait.size.width;
   }
   
   return result;
}

-(void)setPrinter:(NSPrinter *)printer {
   [_attributes setObject:printer forKey:NSPrintPrinter];
}

-(void)setJobDisposition:(NSString *)value {
   [_attributes setObject:value forKey:NSPrintJobDisposition];
}

-(void)setPaperName:(NSString *)value {
   [_attributes setObject:value forKey:NSPrintPaperName];
}

-(void)setPaperSize:(NSSize)value {
   [_attributes setObject:[NSValue valueWithSize:value] forKey:NSPrintPaperSize];
}

-(void)setOrientation:(NSPrintingOrientation)value {
   [_attributes setObject:[NSNumber numberWithUnsignedInteger:value] forKey:NSPrintOrientation];
}

-(void)setHorizontalPagination:(NSPrintingPaginationMode)value {
   [_attributes setObject:[NSNumber numberWithUnsignedInteger:value] forKey:NSPrintHorizontalPagination];
}

-(void)setVerticalPagination:(NSPrintingPaginationMode)value {
   [_attributes setObject:[NSNumber numberWithUnsignedInteger:value] forKey:NSPrintVerticalPagination];
}

-(void)setTopMargin:(CGFloat)value {
   [_attributes setObject:[NSNumber numberWithDouble:value] forKey:NSPrintTopMargin];
}

-(void)setBottomMargin:(CGFloat)value {
   [_attributes setObject:[NSNumber numberWithDouble:value] forKey:NSPrintBottomMargin];
}

-(void)setLeftMargin:(CGFloat)value {
   [_attributes setObject:[NSNumber numberWithDouble:value] forKey:NSPrintLeftMargin];
}

-(void)setRightMargin:(CGFloat)value {
   [_attributes setObject:[NSNumber numberWithDouble:value] forKey:NSPrintRightMargin];
}

-(void)setHorizontallyCentered:(BOOL)value {
   [_attributes setObject:[NSNumber numberWithBool:value] forKey:NSPrintHorizontallyCentered];
}

-(void)setVerticallyCentered:(BOOL)value {
   [_attributes setObject:[NSNumber numberWithBool:value] forKey:NSPrintVerticallyCentered];
}

-(void)setUpPrintOperationDefaultValues {
   if([_attributes objectForKey:@"NSReversePageOrder"]==nil)
    [_attributes setObject:[NSNumber numberWithBool:NO] forKey:@"NSReversePageOrder"];
   if([_attributes objectForKey:@"NSJobFeatures"]==nil)
    [_attributes setObject:[NSDictionary dictionary] forKey:@"NSJobFeatures"];
   if([_attributes objectForKey:@"NSPagesPerSheet"]==nil)
    [_attributes setObject:[NSNumber numberWithInt:1] forKey:@"NSPagesPerSheet"];
}

@end
