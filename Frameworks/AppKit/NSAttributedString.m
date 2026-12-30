/* Copyright (c) 2006-2009 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSAttributedString.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSStringDrawer.h>
#import <AppKit/NSTextAttachment.h>
#import <AppKit/NSRichTextReader.h>
#import <AppKit/NSRichTextWriter.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSTextList.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSTextTableBlock.h>

static const NSInteger NSASFileReadInapplicableStringEncodingError = 261;

NSString *const NSFontAttributeName = @"NSFont";
NSString *const NSParagraphStyleAttributeName = @"NSParagraphStyle";
NSString *const NSForegroundColorAttributeName = @"NSColor";
NSString *const NSBackgroundColorAttributeName = @"NSBackgroundColor";
NSString *const NSUnderlineStyleAttributeName = @"NSUnderline";
NSString *const NSUnderlineColorAttributeName = @"NSUnderlineColor";
NSString *const NSAttachmentAttributeName = @"NSAttachment";
NSString *const NSKernAttributeName = @"NSKern";
NSString *const NSLigatureAttributeName = @"NSLigature";
NSString *const NSStrikethroughStyleAttributeName = @"NSStrikethrough";
NSString *const NSStrikethroughColorAttributeName = @"NSStrikethroughColor";
NSString *const NSObliquenessAttributeName = @"NSObliqueness";
NSString *const NSStrokeWidthAttributeName = @"NSStrokeWidth";
NSString *const NSStrokeColorAttributeName = @"NSStrokeColor";
NSString *const NSBaselineOffsetAttributeName = @"NSBaselineOffset";
NSString *const NSSuperscriptAttributeName = @"NSSuperScript";
NSString *const NSLinkAttributeName = @"NSLink";
NSString *const NSShadowAttributeName = @"NSShadow";
NSString *const NSExpansionAttributeName = @"NSExpansion";
NSString *const NSCursorAttributeName = @"NSCursor";
NSString *const NSToolTipAttributeName = @"NSToolTip";
NSString *const NSBackgroundColorDocumentAttribute = @"BackgroundColor";
NSString *const NSCharacterEncodingDocumentOption = @"CharacterEncoding";
NSString *const NSDocumentTypeDocumentAttribute = @"DocumentType";
NSString *const NSRTFTextDocumentType = @"NSRTF";
NSString *const NSHTMLTextDocumentType = @"NSHTML";
NSString *const NSSpellingStateAttributeName = @"NSSpellingState"; // temporary attribute
NSString *const NSMarkedClauseSegmentAttributeName = @"NSMarkedClauseSegment";
NSString *const NSTextInputReplacementRangeAttributeName = @"NSTextInputReplacementRangeAttributeName";
NSString *const NSWritingDirectionAttributeName = @"NSWritingDirection";

static NSString *NSASDecodeHTMLData(NSData *data, NSDictionary *options) {
   if(data==nil)
    return nil;
   NSStringEncoding encoding=NSUTF8StringEncoding;
   NSNumber *encodingNumber=[options objectForKey:NSCharacterEncodingDocumentOption];
   if(encodingNumber!=nil)
    encoding=(NSStringEncoding)[encodingNumber unsignedIntegerValue];
   NSString *raw=[[[NSString alloc] initWithData:data encoding:encoding] autorelease];
   if(raw==nil)
    raw=[[[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding] autorelease];
   if(raw==nil)
    return nil;
   NSMutableString *result=[NSMutableString stringWithCapacity:[raw length]];
   NSUInteger i=0,length=[raw length];
   while(i<length){
    unichar c=[raw characterAtIndex:i];
    if(c=='<'){
     NSUInteger start=i;
     while(i<length && [raw characterAtIndex:i]!='>')
      i++;
     if(i<length)
      i++;
     NSString *tag=[[raw substringWithRange:NSMakeRange(start,i-start)] lowercaseString];
     if([tag hasPrefix:@"<br"] || [tag hasPrefix:@"</p"] || [tag hasPrefix:@"</div"] || [tag hasPrefix:@"</li"])
      [result appendString:@"\n"];
     else if([tag hasPrefix:@"<li"])
      [result appendString:@"- "];
     continue;
    }
    if(c=='&'){
     NSUInteger start=i;
     while(i<length && [raw characterAtIndex:i]!=';' && (i-start)<8)
      i++;
     if(i<length && [raw characterAtIndex:i]==';'){
      NSString *entity=[[raw substringWithRange:NSMakeRange(start+1,i-start-1)] lowercaseString];
      if([entity isEqualToString:@"amp"])
       [result appendString:@"&"];
      else if([entity isEqualToString:@"lt"])
       [result appendString:@"<"];
      else if([entity isEqualToString:@"gt"])
       [result appendString:@">"];
      else if([entity isEqualToString:@"quot"])
       [result appendString:@"\""];
      else if([entity isEqualToString:@"nbsp"])
       [result appendString:@" "];
      else if([entity isEqualToString:@"#39"] || [entity isEqualToString:@"apos"])
       [result appendString:@"'"];
      else
       [result appendString:[raw substringWithRange:NSMakeRange(start,i-start+1)]];
      i++;
      continue;
     }
     i=start;
    }
    [result appendFormat:@"%C",c];
    i++;
   }
   return result;
}

static NSString *NSASDecodeData(NSData *data, NSDictionary *options) {
   if(data==nil)
    return nil;
   NSStringEncoding encoding=NSUTF8StringEncoding;
   NSNumber *encodingNumber=[options objectForKey:NSCharacterEncodingDocumentOption];
   if(encodingNumber!=nil)
    encoding=(NSStringEncoding)[encodingNumber unsignedIntegerValue];
   NSString *result=[[NSString alloc] initWithData:data encoding:encoding];
   if(result==nil)
    result=[[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding];
   if(result==nil)
    result=[[NSString alloc] initWithData:data encoding:NSWindowsCP1252StringEncoding];
   return [result autorelease];
}

static BOOL NSASDataLooksLikeRTF(NSData *data) {
   if([data length]<5)
    return NO;
   const char *bytes=(const char *)[data bytes];
   return bytes[0]=='{' && bytes[1]=='\\' && bytes[2]=='r' && bytes[3]=='t' && bytes[4]=='f';
}

static BOOL NSASParagraphStyleContainsObject(NSParagraphStyle *style, id object, NSInteger kind) {
   if(style==nil || object==nil)
    return NO;
   if(kind==1){
    for(id item in [style textLists])
     if(item==object)
      return YES;
    return NO;
   }
   for(id block in [style textBlocks]){
    if(kind==0 && block==object)
     return YES;
    if(kind==2){
     if(block==object)
      return YES;
     if([block respondsToSelector:@selector(table)] && [block table]==object)
      return YES;
    }
   }
   return NO;
}

static NSRange NSASRangeForTextObject(NSAttributedString *string, id object, NSUInteger index, NSInteger kind) {
   NSUInteger length=[string length];
   if(object==nil || length==0)
    return NSMakeRange(0,0);
   if(index>=length)
    index=length-1;
   NSParagraphStyle *style=[string attribute:NSParagraphStyleAttributeName atIndex:index effectiveRange:NULL];
   if(!NSASParagraphStyleContainsObject(style,object,kind))
    return NSMakeRange(0,0);
   NSRange runRange;
   [string attribute:NSParagraphStyleAttributeName atIndex:index effectiveRange:&runRange];
   NSUInteger start=runRange.location;
   NSUInteger end=NSMaxRange(runRange);
   while(start>0){
    NSRange previousRange;
    NSParagraphStyle *previous=[string attribute:NSParagraphStyleAttributeName atIndex:start-1 effectiveRange:&previousRange];
    if(!NSASParagraphStyleContainsObject(previous,object,kind))
     break;
    start=previousRange.location;
   }
   while(end<length){
    NSRange nextRange;
    NSParagraphStyle *next=[string attribute:NSParagraphStyleAttributeName atIndex:end effectiveRange:&nextRange];
    if(!NSASParagraphStyleContainsObject(next,object,kind))
     break;
    end=NSMaxRange(nextRange);
   }
   return NSMakeRange(start,end-start);
}

@implementation NSAttributedString(NSAttributedString_AppKit)

#pragma mark -
#pragma mark Creating an NSAttributedString

+(NSAttributedString *)attributedStringWithAttachment:(NSTextAttachment *)attachment {
   unichar       unicode=NSAttachmentCharacter;
   NSString     *string=[NSString stringWithCharacters:&unicode length:1];
   NSDictionary *attributes=[NSDictionary dictionaryWithObject:attachment forKey:NSAttachmentAttributeName];
   
   return [[[self alloc] initWithString:string attributes:attributes] autorelease];
}

-(id)initWithData:(NSData *)data options:(NSDictionary *)options documentAttributes:(NSDictionary **)attributes error:(NSError **)error {
   if(data==nil){
    if(error!=NULL)
     *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnknownError userInfo:nil];
    [self release];
    return nil;
   }
   NSString *docType=[options objectForKey:NSDocumentTypeDocumentAttribute];
   if(docType==nil)
    docType=NSASDataLooksLikeRTF(data) ? NSRTFTextDocumentType : @"NSPlain";
   if([docType isEqualToString:NSRTFTextDocumentType] || [docType isEqualToString:@"NSRTFD"] || NSASDataLooksLikeRTF(data)){
    NSAttributedString *parsed=[NSRichTextReader attributedStringWithData:data];
    if(parsed!=nil){
     if(attributes!=NULL)
      *attributes=[NSDictionary dictionary];
     return [self initWithAttributedString:parsed];
    }
   }
   if([docType isEqualToString:NSHTMLTextDocumentType]){
    NSString *text=NSASDecodeHTMLData(data,options);
    if(text!=nil){
     if(attributes!=NULL)
      *attributes=[NSDictionary dictionaryWithObject:[NSNumber numberWithUnsignedInteger:[data length]] forKey:@"NSDocumentCharacters"];
     return [self initWithString:text attributes:nil];
    }
   }
   NSString *text=NSASDecodeData(data,options);
   if(text!=nil){
    if(attributes!=NULL)
     *attributes=[NSDictionary dictionary];
    return [self initWithString:text attributes:nil];
   }
   if(error!=NULL)
    *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSASFileReadInapplicableStringEncodingError userInfo:nil];
   [self release];
   return nil;
}

-(id)initWithDocFormat:(NSData *)werd documentAttributes:(NSDictionary **)attributes {
   if(werd==nil)
    return nil;
   if(NSASDataLooksLikeRTF(werd)){
    NSAttributedString *parsed=[NSRichTextReader attributedStringWithData:werd];
    if(parsed!=nil){
     if(attributes!=NULL)
      *attributes=[NSDictionary dictionary];
     return [self initWithAttributedString:parsed];
    }
   }
   NSString *text=NSASDecodeData(werd,nil);
   if(text==nil)
    return nil;
   if(attributes!=NULL)
    *attributes=[NSDictionary dictionary];
   return [self initWithString:text attributes:nil];
}

-(id)initWithHTML:(NSData *)html baseURL:(NSURL *)url documentAttributes:(NSDictionary **)attributes {
   (void)url;
   return [self initWithHTML:html options:nil documentAttributes:attributes];
}

-(id)initWithHTML:(NSData *)html documentAttributes:(NSDictionary **)attributes {
   return [self initWithHTML:html options:nil documentAttributes:attributes];
}

-(id)initWithHTML:(NSData *)html options:(NSDictionary *)options documentAttributes:(NSDictionary **)attributes {
   NSString *text=NSASDecodeHTMLData(html,options);
   if(text==nil)
    return nil;
   if(attributes!=NULL)
    *attributes=[NSDictionary dictionary];
   return [self initWithString:text attributes:nil];
}

-(id)initWithPath:(NSString *)path documentAttributes:(NSDictionary **)attributes {
   NSAttributedString *string=[NSRichTextReader attributedStringWithContentsOfFile:path];
   if(string==nil){
    [self release];
    return nil;
   }
   return [self initWithAttributedString:string];
}

-(id)initWithRTF:(NSData *)rtf documentAttributes:(NSDictionary **)attributes {
    NSAttributedString *string=[NSRichTextReader attributedStringWithData:rtf];
    if(string==nil){
        [self release];
        return nil;
    }
    return [self initWithAttributedString:string];
}

-(id)initWithRTFD:(NSData *)rtfd documentAttributes:(NSDictionary **)attributes {
   if(rtfd==nil)
    return nil;
   NSAttributedString *parsed=[NSRichTextReader attributedStringWithData:rtfd];
   if(parsed==nil){
    NSString *text=NSASDecodeData(rtfd,nil);
    if(text==nil)
     return nil;
    if(attributes!=NULL)
     *attributes=[NSDictionary dictionary];
    return [self initWithString:text attributes:nil];
   }
   if(attributes!=NULL)
    *attributes=[NSDictionary dictionary];
   return [self initWithAttributedString:parsed];
}

-(id)initWithRTFDFileWrapper:(NSFileWrapper *)wrapper documentAttributes:(NSDictionary **)attributes {
   if(wrapper==nil)
    return nil;
   NSData *contents=[wrapper regularFileContents];
   if(contents==nil){
    NSFileWrapper *rtfWrapper=[[wrapper fileWrappers] objectForKey:@"TXT.rtf"];
    contents=[rtfWrapper regularFileContents];
   }
   if(contents==nil)
    return nil;
   return [self initWithRTFD:contents documentAttributes:attributes];
}

-(id)initWithURL:(NSURL *)url documentAttributes:(NSDictionary **)attributes {
   return [self initWithURL:url options:nil documentAttributes:attributes error:NULL];
}

-(id)initWithURL:(NSURL *)url options:(NSDictionary *)options documentAttributes:(NSDictionary **)attributes error:(NSError **)error {
   if(url==nil){
    if(error!=NULL)
     *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
    [self release];
    return nil;
   }
   NSData *data=[NSData dataWithContentsOfURL:url];
   if(data==nil){
    if(error!=NULL)
     *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadNoSuchFileError userInfo:nil];
    [self release];
    return nil;
   }
   NSString *docType=[options objectForKey:NSDocumentTypeDocumentAttribute];
   if(docType==nil){
    NSString *extension=[[url pathExtension] lowercaseString];
    if([extension isEqualToString:@"rtf"] || [extension isEqualToString:@"rtfd"])
     docType=NSRTFTextDocumentType;
    else if([extension isEqualToString:@"html"] || [extension isEqualToString:@"htm"])
     docType=NSHTMLTextDocumentType;
   }
   NSMutableDictionary *merged=options!=nil ? [NSMutableDictionary dictionaryWithDictionary:options] : [NSMutableDictionary dictionary];
   if(docType!=nil)
    [merged setObject:docType forKey:NSDocumentTypeDocumentAttribute];
   return [self initWithData:data options:merged documentAttributes:attributes error:error];
}

#pragma mark -
#pragma mark Retrieving Font Attribute Information

-(BOOL)containsAttachments {
   NSUInteger length=[self length];
   for(NSUInteger i=0;i<length;i++){
    if([self attribute:NSAttachmentAttributeName atIndex:i effectiveRange:NULL]!=nil)
     return YES;
    if([[self string] characterAtIndex:i]==NSAttachmentCharacter)
     return YES;
   }
   return NO;
}

-(NSDictionary *)fontAttributesInRange:(NSRange)range {
   if(range.length==0 || range.location>=[self length])
    return nil;
   NSDictionary *attributes=[self attributesAtIndex:range.location effectiveRange:NULL];
   NSMutableDictionary *result=[NSMutableDictionary dictionary];
   NSArray *keys=[NSArray arrayWithObjects:
      NSFontAttributeName,NSForegroundColorAttributeName,NSBackgroundColorAttributeName,
      NSUnderlineStyleAttributeName,NSUnderlineColorAttributeName,
      NSStrikethroughStyleAttributeName,NSStrikethroughColorAttributeName,
      NSBaselineOffsetAttributeName,NSObliquenessAttributeName,NSKernAttributeName,
      NSLigatureAttributeName,NSStrokeWidthAttributeName,NSStrokeColorAttributeName,
      NSExpansionAttributeName,NSShadowAttributeName,NSSuperscriptAttributeName,
      NSCursorAttributeName,NSToolTipAttributeName,nil];
   for(NSString *key in keys){
    id value=[attributes objectForKey:key];
    if(value!=nil)
     [result setObject:value forKey:key];
   }
   return result;
}

-(NSDictionary *)rulerAttributesInRange:(NSRange)range {
   if(range.length==0 || range.location>=[self length])
    return nil;
   NSDictionary *attributes=[self attributesAtIndex:range.location effectiveRange:NULL];
   NSMutableDictionary *result=[NSMutableDictionary dictionary];
   id style=[attributes objectForKey:NSParagraphStyleAttributeName];
   if(style!=nil)
    [result setObject:style forKey:NSParagraphStyleAttributeName];
   id block=[attributes objectForKey:@"NSTextBlock"];
   if(block!=nil)
    [result setObject:block forKey:@"NSTextBlock"];
   return result;
}

#pragma mark -
#pragma mark Calculating Linguistic Units

-(NSRange)doubleClickAtIndex:(NSUInteger)location {
	NSRange   result=NSMakeRange(location,0);
	NSString *string=[self string];
	NSUInteger length=[string length];
	unichar   character=[string characterAtIndex:location];
	NSCharacterSet *set;
	BOOL      expand=NO;
	
	set=[NSCharacterSet alphanumericCharacterSet];
	if([set characterIsMember:character])
		expand=YES;
	else {
		set=[NSCharacterSet whitespaceCharacterSet];
		if([set characterIsMember:character])
			expand=YES;
	}
	
	if(expand){
		for(;result.location!=0;result.location--,result.length++) {
			if(![set characterIsMember:[string characterAtIndex:result.location-1]])
				break;
		}
		
		for(;NSMaxRange(result)<length;result.length++){
			if(![set characterIsMember:[string characterAtIndex:NSMaxRange(result)]])
				break;
		}
	}
	else if(location<length)
		result.length=1;
	
	return result;
}

-(NSUInteger)lineBreakBeforeIndex:(NSUInteger)index withinRange:(NSRange)range {
   NSUInteger length=[self length];
   if(range.location>length)
    return NSNotFound;
   NSUInteger max=NSMaxRange(range);
   if(max>length)
    max=length;
   if(index>max)
    index=max;
   if(index<=range.location)
    return range.location;
   NSRange search=NSMakeRange(range.location,index-range.location);
   NSRange found=[[self string] rangeOfCharacterFromSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]
                                               options:NSBackwardsSearch
                                                 range:search];
   if(found.location==NSNotFound)
    return range.location;
   return NSMaxRange(found);
}

-(NSUInteger)lineBreakByHyphenatingBeforeIndex:(NSUInteger)index withinRange:(NSRange)range {
   NSUInteger length=[self length];
   if(range.location>length)
    return NSNotFound;
   NSUInteger max=NSMaxRange(range);
   if(max>length)
    max=length;
   if(index>max)
    index=max;
   if(index<=range.location)
    return range.location;
   NSMutableCharacterSet *set=[[[NSCharacterSet whitespaceAndNewlineCharacterSet] mutableCopy] autorelease];
   [set addCharactersInString:@"-\u00AD"];
   NSRange search=NSMakeRange(range.location,index-range.location);
   NSRange found=[[self string] rangeOfCharacterFromSet:set
                                               options:NSBackwardsSearch
                                                 range:search];
   if(found.location==NSNotFound)
    return range.location;
   return NSMaxRange(found);
}

/* as usual, the documentation says one thing and the system behaves differently, this is the way i think it should work... (dwy 5/11/2003) */
-(NSUInteger)nextWordFromIndex:(NSUInteger)location forward:(BOOL)forward {
    NSCharacterSet *alpha = [NSCharacterSet alphanumericCharacterSet];
    NSString *string = [self string];
    NSInteger i = (NSInteger)location, length = (NSInteger)[self length];
    enum {
        STATE_INIT,	// skipping all whitespace
        STATE_ALNUM,	// body of word
        STATE_SPACE	// word delimiter
    } state = STATE_ALNUM;
	
    if (location == 0 && forward == NO) {
		//        NSLog(@"sanity check: location == 0 && forward == NO");
        return location;
    }
    if (location >= [self length]) {
		//        NSLog(@"sanity check: location >= [self length] && forward == YES");
        if (forward == YES)
            return [self length];
        else
            location = [self length]-1;
    }
	
    if (forward) {
        if (![alpha characterIsMember:[string characterAtIndex:location]])
            state = STATE_INIT;
        
        for (; i < length; ++i) {
            unichar ch = [string characterAtIndex:i];
            switch (state) {
                case STATE_INIT:
                    if (![alpha characterIsMember:ch])
                        state = STATE_ALNUM;
                    break;
                case STATE_ALNUM:
                    if ([alpha characterIsMember:ch])
                        state = STATE_SPACE;
                    break;
                case STATE_SPACE:
                    if (![alpha characterIsMember:ch])
                        return i;
            }
        }
		
        return length;
    }
    else {
        i--;
        if (![alpha characterIsMember:[string characterAtIndex:location]])
            state = STATE_INIT;
		
        for (; i >= 0; i--) {
            unichar ch = [string characterAtIndex:i];
            switch (state) {
                case STATE_INIT:
                    if (![alpha characterIsMember:ch])
                        state = STATE_ALNUM;
                    break;
                case STATE_ALNUM:
                    if ([alpha characterIsMember:ch])
                        state = STATE_SPACE;
                    break;
                case STATE_SPACE:
                    if (![alpha characterIsMember:ch])
                        return i+1;
            }
        }
		
        return 0;
    }
	
    return NSNotFound;
}

#pragma mark -
#pragma mark Calculating Ranges

-(NSInteger)itemNumberInTextList:(NSTextList *)list atIndex:(NSUInteger)index {
   if(list==nil || [self length]==0)
    return 0;
   if(index>=[self length])
    index=[self length]-1;
   NSParagraphStyle *style=[self attribute:NSParagraphStyleAttributeName atIndex:index effectiveRange:NULL];
   if(!NSASParagraphStyleContainsObject(style,list,1))
    return 0;
   NSRange listRange=[self rangeOfTextList:list atIndex:index];
   NSInteger count=0;
   NSUInteger i=listRange.location;
   while(i<index && i<NSMaxRange(listRange)){
    if([[self string] characterAtIndex:i]=='\n')
     count++;
    i++;
   }
   return [list startingItemNumber]+count;
}

-(NSRange)rangeOfTextBlock:(NSTextBlock *)block atIndex:(NSUInteger)index {
   return NSASRangeForTextObject(self,block,index,0);
}

-(NSRange)rangeOfTextList:(NSTextList *)list atIndex:(NSUInteger)index {
   return NSASRangeForTextObject(self,list,index,1);
}

-(NSRange)rangeOfTextTable:(NSTextTable *)table atIndex:(NSUInteger)index {
   return NSASRangeForTextObject(self,table,index,2);
}

#pragma mark -
#pragma mark Generating Data

-(NSFileWrapper *)RTFDFileWrapperFromRange:(NSRange)range documentAttributes:(NSDictionary *)attributes {
   NSData *data=[self RTFDFromRange:range documentAttributes:attributes];
   if(data==nil)
    return nil;
   NSFileWrapper *wrapper=[[NSFileWrapper alloc] initRegularFileWithContents:data];
   [wrapper setPreferredFilename:@"document.rtfd"];
   return [wrapper autorelease];
}

-(NSData *)RTFDFromRange:(NSRange)range documentAttributes:(NSDictionary *)attributes {
    return [NSRichTextWriter dataWithAttributedString: self range:range];
}

-(NSData *)RTFFromRange:(NSRange)range documentAttributes:(NSDictionary *)attributes {
    return [NSRichTextWriter dataWithAttributedString: self range:range];
}


-(NSData *)dataFromRange:(NSRange)range documentAttributes:(NSDictionary *)attributes error:(NSError **)error {
   NSString *docType = [attributes objectForKey:NSDocumentTypeDocumentAttribute];
   if (docType == nil || [docType isEqualToString:NSRTFTextDocumentType]) {
      NSData *data = [self RTFFromRange:range documentAttributes:attributes];
      if (data != nil) {
         return data;
      }
   }
   if (error != NULL) {
      *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileWriteUnknownError userInfo:nil];
   }
   return nil;
}

-(NSData *)docFormatFromRange:(NSRange)range documentAttributes:(NSDictionary *)attributes {
   return [self RTFFromRange:range documentAttributes:attributes];
}

-(NSFileWrapper *)fileWrapperFromRange:(NSRange)range documentAttributes:(NSDictionary *)attributes error:(NSError **)error {
   NSData *data=[self dataFromRange:range documentAttributes:attributes error:error];
   if(data==nil)
    return nil;
   NSFileWrapper *wrapper=[[NSFileWrapper alloc] initRegularFileWithContents:data];
   NSString *docType=[attributes objectForKey:NSDocumentTypeDocumentAttribute];
   NSString *extension=@"rtf";
   if([docType isEqualToString:NSHTMLTextDocumentType])
    extension=@"html";
   else if(docType!=nil && ![docType isEqualToString:NSRTFTextDocumentType])
    extension=@"txt";
   [wrapper setPreferredFilename:[NSString stringWithFormat:@"document.%@",extension]];
   return [wrapper autorelease];
}

#pragma mark -
#pragma mark Drawing the string

- (void)drawAtPoint:(NSPoint)point
{
	NSStringDrawer* drawer = [NSStringDrawer sharedStringDrawer];
	[drawer drawAttributedString: self atPoint: point inSize: NSZeroSize];
}

- (void)drawInRect:(NSRect)rect
{
	NSStringDrawer* drawer = [NSStringDrawer sharedStringDrawer];
	[drawer drawAttributedString: self inRect: rect];
}

- (void)drawWithRect:(NSRect)rect options:(NSStringDrawingOptions)options
{
   if((options & NSStringDrawingUsesLineFragmentOrigin) && rect.size.width>0.0 && rect.size.height>0.0){
    NSSize measured=[self size];
    if(measured.width>rect.size.width)
     rect.size.width=measured.width;
    if(measured.height>rect.size.height)
     rect.size.height=measured.height;
   }
   [self drawInRect:rect];
}

- (NSSize)size
{
	NSStringDrawer* drawer = [NSStringDrawer sharedStringDrawer];
	NSSize size = [drawer sizeOfAttributedString: self inSize:NSZeroSize];
	return size;
}

#pragma mark -
#pragma mark Getting the Bounding Rectangle of Rendered Strings

-(NSRect)boundingRectWithSize:(NSSize)size options:(NSStringDrawingOptions)options {
   (void)options;
   NSStringDrawer *drawer=[NSStringDrawer sharedStringDrawer];
   NSSize measured=[drawer sizeOfAttributedString:self inSize:size];
   return NSMakeRect(0,0,measured.width,measured.height);
}

#pragma mark -
#pragma mark Testing String Data Sources

+ (NSArray*)textTypes
{
   return [NSArray arrayWithObjects:
      NSRTFTextDocumentType,NSHTMLTextDocumentType,@"NSPlain",@"NSDocFormat",
      @"NSOfficeOpenXML",@"NSOpenDocument",@"NSWebArchive",nil];
}

+ (NSArray*)textUnfilteredTypes
{
   return [NSArray arrayWithObjects:
      NSRTFTextDocumentType,NSHTMLTextDocumentType,@"NSPlain",@"NSDocFormat",
      @"NSMacSimpleText",@"NSUTF8",@"NSOfficeOpenXML",@"NSOpenDocument",@"NSWebArchive",nil];
}

#pragma mark -
#pragma mark Deprecated in 10.5

+ (NSArray *)textFileTypes {
   return [NSArray arrayWithObjects:@"rtf",@"rtfd",@"html",@"htm",@"doc",@"docx",@"odt",@"txt",nil];
}

+ (NSArray *)textPasteboardTypes {
   return [NSArray arrayWithObjects:NSRTFPboardType,NSRTFDPboardType,NSStringPboardType,nil];
}

+ (NSArray *)textUnfilteredFileTypes {
   return [NSArray arrayWithObjects:@"rtf",@"rtfd",@"html",@"htm",@"doc",@"docx",@"odt",@"txt",@"text",nil];
}

+ (NSArray *)textUnfilteredPasteboardTypes {
   return [NSArray arrayWithObjects:NSRTFPboardType,NSRTFDPboardType,NSStringPboardType,nil];
}


@end

#pragma mark -
#pragma mark Private

NSFont *NSFontAttributeInDictionary(NSDictionary *dictionary) {
   NSFont *font=[dictionary objectForKey:NSFontAttributeName];

   if(font==nil)
    font=[NSFont fontWithName:@"Inter-Regular" size:12.0];

   return font;
}

NSColor *NSForegroundColorAttributeInDictionary(NSDictionary *dictionary) {
   NSColor *color=[dictionary objectForKey:NSForegroundColorAttributeName];

   if(color==nil)
    color=[NSColor blackColor];

   return color;
}

NSParagraphStyle *NSParagraphStyleAttributeInDictionary(NSDictionary *dictionary) {
   NSParagraphStyle  *style=[dictionary objectForKey:NSParagraphStyleAttributeName];

   if(style==nil)
    style=[NSParagraphStyle defaultParagraphStyle];

   return style;
}

