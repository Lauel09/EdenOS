/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CATextLayer.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

CATextLayerTruncationMode const kCATruncationNone=@"none";
CATextLayerTruncationMode const kCATruncationStart=@"start";
CATextLayerTruncationMode const kCATruncationEnd=@"end";
CATextLayerTruncationMode const kCATruncationMiddle=@"middle";

CATextLayerAlignmentMode const kCAAlignmentNatural=@"natural";
CATextLayerAlignmentMode const kCAAlignmentLeft=@"left";
CATextLayerAlignmentMode const kCAAlignmentRight=@"right";
CATextLayerAlignmentMode const kCAAlignmentCenter=@"center";
CATextLayerAlignmentMode const kCAAlignmentJustified=@"justified";

@implementation CATextLayer

-init {
   [super init];
   _string=nil;
   _fontSize=36.0;
   _font=CTFontCreateWithName(CFSTR("Helvetica"),_fontSize,NULL);
   _foregroundColor=CGColorCreateGenericRGB(1,1,1,1);
   _wrapped=NO;
   _truncationMode=[kCATruncationNone copy];
   _alignmentMode=[kCAAlignmentNatural copy];
   _allowsFontSubpixelQuantization=NO;
   return self;
}

-(void)dealloc {
   [_string release];
   if(_font!=NULL)
    CFRelease(_font);
   if(_foregroundColor!=NULL)
    CGColorRelease(_foregroundColor);
   [_truncationMode release];
   [_alignmentMode release];
   [super dealloc];
}

-(id)string {
   return _string;
}

-(void)setString:(id)value {
   value=[value copy];
   [_string release];
   _string=value;
}

-(CFTypeRef)font {
   return _font;
}

-(void)setFont:(CFTypeRef)value {
   if(value!=NULL)
    CFRetain(value);
   if(_font!=NULL)
    CFRelease(_font);
   _font=value;
}

-(CGFloat)fontSize {
   return _fontSize;
}

-(void)setFontSize:(CGFloat)value {
   _fontSize=value;
   if(_font!=NULL){
    CFStringRef name=CTFontCopyPostScriptName((CTFontRef)_font);
    CFRelease(_font);
    _font=CTFontCreateWithName(name,value,NULL);
    if(name!=NULL)
     CFRelease(name);
   }
}

-(CGColorRef)foregroundColor {
   return _foregroundColor;
}

-(void)setForegroundColor:(CGColorRef)value {
   if(value!=NULL)
    CGColorRetain(value);
   if(_foregroundColor!=NULL)
    CGColorRelease(_foregroundColor);
   _foregroundColor=value;
}

-(BOOL)isWrapped {
   return _wrapped;
}

-(void)setWrapped:(BOOL)value {
   _wrapped=value;
}

-(CATextLayerTruncationMode)truncationMode {
   return _truncationMode;
}

-(void)setTruncationMode:(CATextLayerTruncationMode)value {
   value=[value copy];
   [_truncationMode release];
   _truncationMode=value;
}

-(CATextLayerAlignmentMode)alignmentMode {
   return _alignmentMode;
}

-(void)setAlignmentMode:(CATextLayerAlignmentMode)value {
   value=[value copy];
   [_alignmentMode release];
   _alignmentMode=value;
}

-(BOOL)allowsFontSubpixelQuantization {
   return _allowsFontSubpixelQuantization;
}

-(void)setAllowsFontSubpixelQuantization:(BOOL)value {
   _allowsFontSubpixelQuantization=value;
}

-(NSDictionary *)_attributes {
   if(_font==NULL || _foregroundColor==NULL)
    return nil;
   return [NSDictionary dictionaryWithObjectsAndKeys:
      (id)_font, (id)kCTFontAttributeName,
      (id)_foregroundColor, (id)kCTForegroundColorAttributeName, nil];
}

-(NSAttributedString *)_attributedString {
   if(_string==nil)
    return nil;
   if([_string isKindOfClass:[NSAttributedString class]])
    return _string;
   return [[[NSAttributedString alloc] initWithString:_string
      attributes:[self _attributes]] autorelease];
}

-(CGFloat)_xForLine:(CTLineRef)line width:(CGFloat)width {
   CGFloat w=CTLineGetTypographicBounds(line,NULL,NULL,NULL);

   if([_alignmentMode isEqualToString:kCAAlignmentRight])
    return width-w;
   if([_alignmentMode isEqualToString:kCAAlignmentCenter])
    return (width-w)/2;
   return 0;
}

-(void)_drawLine:(CTLineRef)line inContext:(CGContextRef)context at:(CGPoint)origin
   width:(CGFloat)width {
   CGContextSaveGState(context);
   CGContextSetTextPosition(context,
      origin.x+[self _xForLine:line width:width],origin.y);
   CTLineDraw(line,context);
   CGContextRestoreGState(context);
}

-(NSDictionary *)_attributesAt:(NSUInteger)index of:(NSAttributedString *)text {
   if([text length]==0)
    return nil;
   if(index>=[text length])
    index=[text length]-1;
   return [text attributesAtIndex:index effectiveRange:NULL];
}

-(NSAttributedString *)_truncatedString:(NSString *)string
   attributes:(NSDictionary *)attributes width:(CGFloat)width {
   NSAttributedString *token=[[[NSAttributedString alloc] initWithString:@"\u2026"
      attributes:attributes] autorelease];
   CTLineRef tokenLine=CTLineCreateWithAttributedString((CFAttributedStringRef)token);
   CGFloat available=width-CTLineGetTypographicBounds(tokenLine,NULL,NULL,NULL);
   CFRelease(tokenLine);
   if(available<=0)
    return nil;

   BOOL start=[_truncationMode isEqualToString:kCATruncationStart];
   BOOL middle=[_truncationMode isEqualToString:kCATruncationMiddle];
   NSUInteger length=[string length], best=0;
   NSUInteger lo=0,hi=length;
   while(lo<=hi){
    NSUInteger n=(lo+hi)/2;
    NSString *candidate;
    if(start)
     candidate=[@"\u2026" stringByAppendingString:[string substringFromIndex:length-n]];
    else if(middle)
     candidate=[NSString stringWithFormat:@"%@\u2026%@",
        [string substringToIndex:n/2],[string substringFromIndex:length-(n-n/2)]];
    else
     candidate=[[string substringToIndex:n] stringByAppendingString:@"\u2026"];
    NSAttributedString *probe=[[[NSAttributedString alloc] initWithString:candidate
       attributes:attributes] autorelease];
    CTLineRef probeLine=CTLineCreateWithAttributedString((CFAttributedStringRef)probe);
    CGFloat probeWidth=CTLineGetTypographicBounds(probeLine,NULL,NULL,NULL);
    CFRelease(probeLine);
    if(probeWidth<=width){ best=n; lo=n+1; }
    else if(n==0)
     break;
    else
     hi=n-1;
   }
   NSString *result;
   if(start)
    result=[@"\u2026" stringByAppendingString:[string substringFromIndex:length-best]];
   else if(middle)
    result=[NSString stringWithFormat:@"%@\u2026%@",
       [string substringToIndex:best/2],
       [string substringFromIndex:length-(best-best/2)]];
   else
    result=[[string substringToIndex:best] stringByAppendingString:@"\u2026"];
   return [[[NSAttributedString alloc] initWithString:result
      attributes:attributes] autorelease];
}

-(void)drawInContext:(CGContextRef)context {
   [self _drawTextInContext:context];
}

-(void)_renderContentInContext:(CGContextRef)context {
   [self _drawTextInContext:context];
}

-(void)_drawTextInContext:(CGContextRef)context {
   NSAttributedString *text=[self _attributedString];
   CGFloat x=0,y=0,width,height;

   if(text==nil || [[text string] length]==0)
    return;
   width=_bounds.size.width;
   height=_bounds.size.height;

   NSArray *paragraphs=[[text string] componentsSeparatedByString:@"\n"];
   NSUInteger index=0;
   for(NSString *paragraph in paragraphs){
    NSDictionary *paragraphAttributes=[self _attributesAt:index of:text];
    NSAttributedString *piece=[[[NSAttributedString alloc] initWithString:paragraph
       attributes:paragraphAttributes] autorelease];
    NSMutableString *rest=[[[NSMutableString alloc] initWithString:
       [piece string]] autorelease];
    BOOL firstLine=YES;

    if([rest length]==0){
     CTLineRef line=CTLineCreateWithAttributedString((CFAttributedStringRef)piece);
     CGFloat ascent,descent,leading;
     CTLineGetTypographicBounds(line,&ascent,&descent,&leading);
     y=height-(ascent+descent+leading);
     [self _drawLine:line inContext:context at:CGPointMake(x,y) width:width];
     CFRelease(line);
     height-=ascent+descent+leading;
     index+=[paragraph length]+1;
     continue;
    }

    while([rest length]>0){
     NSDictionary *remainingAttributes=[self _attributesAt:index of:text];
     NSAttributedString *remain=[[[NSAttributedString alloc] initWithString:rest
        attributes:remainingAttributes] autorelease];
     CTLineRef line=CTLineCreateWithAttributedString((CFAttributedStringRef)remain);
     CGFloat ascent,descent,leading;
     CGFloat lineWidth=CTLineGetTypographicBounds(line,&ascent,&descent,&leading);
     NSUInteger use=[rest length];

     if(_wrapped && lineWidth>width && [rest length]>1){
      NSUInteger lo=1,hi=[rest length];
      while(lo<hi){
       NSUInteger mid=(lo+hi+1)/2;
       NSAttributedString *part=[[[NSAttributedString alloc] initWithString:
          [rest substringToIndex:mid]
          attributes:remainingAttributes] autorelease];
       CTLineRef probe=CTLineCreateWithAttributedString((CFAttributedStringRef)part);
       CGFloat pw=CTLineGetTypographicBounds(probe,NULL,NULL,NULL);
       CFRelease(probe);
       if(pw<=width) lo=mid; else hi=mid-1;
      }
      use=lo;
      if(use<[rest length]){
       NSRange space=[rest rangeOfString:@" " options:NSBackwardsSearch
          range:NSMakeRange(0,use)];
       if(space.location!=NSNotFound && space.location>0 &&
          [rest rangeOfString:@" "].location<use)
        use=space.location+1;
      }
      CFRelease(line);
      line=CTLineCreateWithAttributedString((CFAttributedStringRef)
         [[[NSAttributedString alloc] initWithString:[rest substringToIndex:use]
            attributes:remainingAttributes] autorelease]);
      CTLineGetTypographicBounds(line,&ascent,&descent,&leading);
     } else if(!_wrapped && lineWidth>width && firstLine){
      NSAttributedString *truncated=[self _truncatedString:rest
         attributes:remainingAttributes width:width];
      if(truncated!=nil){
       CFRelease(line);
       line=CTLineCreateWithAttributedString((CFAttributedStringRef)truncated);
       CTLineGetTypographicBounds(line,&ascent,&descent,&leading);
      }
      use=[rest length];
     }

     y=height-(ascent+descent+leading);
     [self _drawLine:line inContext:context at:CGPointMake(x,y) width:width];
     CFRelease(line);
     height-=ascent+descent+leading;
     firstLine=NO;
     if(use>=[rest length])
      break;
     [rest deleteCharactersInRange:NSMakeRange(0,use)];
     index+=use;
    }
    index+=[paragraph length]+1;
   }
}

@end
