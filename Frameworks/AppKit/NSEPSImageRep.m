/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSEPSImageRep.h>
#import <AppKit/NSGraphicsContext.h>
#import <Foundation/NSData.h>
#import <Foundation/NSArray.h>
#import <AppKit/NSRaise.h>
#import <ApplicationServices/ApplicationServices.h>
#include <stdlib.h>
#include <string.h>

@implementation NSEPSImageRep

-(NSData *)_edenConvertedPDFData {
   if(_data==nil || [_data length]<5)
    return nil;
   const unsigned char *bytes=(const unsigned char *)[_data bytes];
   if(bytes[0]=='%' && bytes[1]=='P' && bytes[2]=='D' && bytes[3]=='F' && bytes[4]=='-')
    return _data;
   return nil;
}

+(NSArray *)imageRepsWithData:(NSData *)data {
   id result=[self imageRepWithData:data];
   
   if(result==nil)
    return nil;
  
   return [NSArray arrayWithObject:result];
}

+(id)imageRepWithData:(NSData *)data {
   return [[[self alloc] initWithData:data] autorelease];
}

static BOOL NSEPSFindBoundingBox(NSData *data,NSRect *box) {
   if(data==nil || [data length]==0)
    return NO;
   NSUInteger length=[data length];
   char *bytes=malloc(length+1);
   if(bytes==NULL)
    return NO;
   memcpy(bytes,[data bytes],length);
   bytes[length]='\0';
   BOOL found=NO;
   const char *keys[]={"%%HiResBoundingBox:","%%BoundingBox:"};
   for(int k=0;k<2 && !found;k++){
    const char *mark=strstr(bytes,keys[k]);
    if(mark==NULL)
     continue;
    mark+=strlen(keys[k]);
    char *end=NULL;
    double values[4];
    int i;
    for(i=0;i<4;i++){
     while(*mark==' ' || *mark=='\t')
      mark++;
     values[i]=strtod(mark,&end);
     if(end==mark)
      break;
     mark=end;
    }
    if(i==4){
     if(box!=NULL)
      *box=NSMakeRect(values[0],values[1],values[2]-values[0],values[3]-values[1]);
     found=YES;
    }
   }
   free(bytes);
   return found;
}

-(id)initWithData:(NSData *)data {
   self=[super init];
   if(self!=nil){
    _data=[data retain];
    NSRect box;
    if(NSEPSFindBoundingBox(_data,&box)){
     [self setSize:box.size];
     [self setPixelsWide:(NSInteger)box.size.width];
     [self setPixelsHigh:(NSInteger)box.size.height];
    }
   }
   return self;
}

-(void)dealloc {
   [_data release];
   [super dealloc];
}

-(NSData *)EPSRepresentation {
   return _data;
}

-(NSRect)boundingBox {
   NSRect box=NSZeroRect;
   if(NSEPSFindBoundingBox(_data,&box))
    return box;
   return NSMakeRect(0,0,[self pixelsWide],[self pixelsHigh]);
}

-(void)prepareGState {
   // do nothing
   [self _edenConvertedPDFData];
}

-(BOOL)draw {
   [self prepareGState];
   if(_data==nil)
    return NO;
   NSData *pdf=[self _edenConvertedPDFData];
   if(pdf==nil)
    return NO;
   CGDataProviderRef provider=CGDataProviderCreateWithCFData((CFDataRef)pdf);
   CGPDFDocumentRef document=(provider!=NULL)?CGPDFDocumentCreateWithProvider(provider):NULL;
   if(provider!=NULL)
    CGDataProviderRelease(provider);
   if(document==NULL)
    return NO;
   CGPDFPageRef page=(CGPDFDocumentGetNumberOfPages(document)>0)?CGPDFDocumentGetPage(document,1):NULL;
   BOOL result=NO;
   if(page!=NULL){
    CGContextRef context=[[NSGraphicsContext currentContext] graphicsPort];
    if(context!=NULL){
     NSSize size=[self size];
     if(size.width<=0.0 || size.height<=0.0){
      NSRect box=[self boundingBox];
      size=box.size;
     }
     CGContextSaveGState(context);
     if(size.width>0.0 && size.height>0.0){
      CGAffineTransform transform=CGPDFPageGetDrawingTransform(page,kCGPDFMediaBox,CGRectMake(0.0,0.0,size.width,size.height),0,YES);
      CGContextConcatCTM(context,transform);
     }
     CGContextDrawPDFPage(context,page);
     CGContextRestoreGState(context);
     result=YES;
    }
   }
   CGPDFDocumentRelease(document);
   return result;
}

@end
