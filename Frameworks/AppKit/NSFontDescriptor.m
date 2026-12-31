/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSFontDescriptor.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSValue.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSFontManager.h>

NSString * const NSFontNameAttribute=@"NSFontNameAttribute";
NSString * const NSFontFamilyAttribute=@"NSFontFamilyAttribute";
NSString * const NSFontSizeAttribute=@"NSFontSizeAttribute";
NSString * const NSFontMatrixAttribute=@"NSFontMatrixAttribute";
NSString * const NSFontCharacterSetAttribute=@"NSCTFontCharacterSetAttribute";
NSString * const NSFontTraitsAttribute=@"NSCTFontTraitsAttribute";
NSString * const NSFontFaceAttribute=@"NSFontFaceAttribute";
NSString * const NSFontFixedAdvanceAttribute=@"NSCTFontFixedAdvanceAttribute";
NSString * const NSFontVisibleNameAttribute=@"NSFontVisibleNameAttribute";
NSString * const NSFontFeatureSettingsAttribute = @"NSCTFontFeatureSettingsAttribute";
NSString * const NSFontFeatureTypeIdentifierKey = @"CTFeatureTypeIdentifier";
NSString * const NSFontFeatureSelectorIdentifierKey = @"CTFeatureSelectorIdentifier";

NSString * const NSFontSymbolicTrait = @"NSCTFontSymbolicTrait";
NSString * const NSFontWeightTrait = @"NSCTFontWeightTrait";
NSString * const NSFontWidthTrait = @"NSCTFontProportionTrait";
NSString * const NSFontSlantTrait = @"NSCTFontSlantTrait";

const NSFontWeight NSFontWeightUltraLight = (CGFloat)-0.8f;
const NSFontWeight NSFontWeightThin       = (CGFloat)-0.6f;
const NSFontWeight NSFontWeightLight      = (CGFloat)-0.4f;
const NSFontWeight NSFontWeightRegular    = (CGFloat)0.0f;
const NSFontWeight NSFontWeightMedium     = (CGFloat)0.23f;
const NSFontWeight NSFontWeightSemibold   = (CGFloat)0.3f;
const NSFontWeight NSFontWeightBold       = (CGFloat)0.4f;
const NSFontWeight NSFontWeightHeavy      = (CGFloat)0.56f;
const NSFontWeight NSFontWeightBlack      = (CGFloat)0.62f;

@implementation NSFontDescriptor : NSObject

-(id)initWithFontAttributes:(NSDictionary *)attributes {
   _attributes=[attributes copy];
   return self;
}

-(void)dealloc {
   [_attributes release];
   [super dealloc];
}

-(id)copyWithZone:(NSZone *)zone {
   return [self retain];
}


-(NSString *)description {
   return [NSString stringWithFormat:@"<%@ %@>",[self class],_attributes];
}

+(id)fontDescriptorWithFontAttributes:(NSDictionary *)attributes {
   return [[[self allocWithZone:NULL] initWithFontAttributes:attributes] autorelease];
}

+(id)fontDescriptorWithName:(NSString *)name matrix:(NSAffineTransform *)matrix {
   NSDictionary *attributes=[NSDictionary dictionaryWithObjectsAndKeys:
    name,NSFontNameAttribute,
    matrix,NSFontMatrixAttribute,
    nil];
   return [[[self allocWithZone:NULL] initWithFontAttributes:attributes] autorelease];
}

+(id)fontDescriptorWithName:(NSString *)name size:(CGFloat)pointSize {
   NSDictionary *attributes=[NSDictionary dictionaryWithObjectsAndKeys:
    name,NSFontNameAttribute,
    [[NSNumber numberWithDouble:pointSize] stringValue],NSFontSizeAttribute,
    nil];

   return [[[self allocWithZone:NULL] initWithFontAttributes:attributes] autorelease];
}

-(NSDictionary *)fontAttributes {
   return _attributes;
}

-(id)objectForKey:(NSString *)attributeKey {
   return [_attributes objectForKey:attributeKey];
}

-(CGFloat)pointSize {
   return [[_attributes objectForKey:NSFontSizeAttribute] doubleValue];
}

-(NSAffineTransform *)matrix {
   return [_attributes objectForKey:NSFontMatrixAttribute];
}

-(NSFontSymbolicTraits)symbolicTraits {
   NSDictionary* fontTraits = [_attributes objectForKey:NSFontTraitsAttribute];
   return [[fontTraits objectForKey: NSFontSymbolicTrait] unsignedIntValue];
}

-(NSFontDescriptor *)fontDescriptorByAddingAttributes:(NSDictionary *)attributes {
   NSMutableDictionary *copy=[NSMutableDictionary dictionaryWithDictionary:_attributes];

   [copy addEntriesFromDictionary:attributes];

   return [[self class] fontDescriptorWithFontAttributes:copy];
}

-(NSFontDescriptor *)fontDescriptorWithFace:(NSString *)face {
   NSMutableDictionary *copy=[NSMutableDictionary dictionaryWithDictionary:_attributes];

   [copy setObject:face forKey:NSFontFaceAttribute];

   return [[self class] fontDescriptorWithFontAttributes:copy];
}

-(NSFontDescriptor *)fontDescriptorWithFamily:(NSString *)family {
   NSMutableDictionary *copy=[NSMutableDictionary dictionaryWithDictionary:_attributes];

   [copy setObject:family forKey:NSFontFamilyAttribute];

   return [[self class] fontDescriptorWithFontAttributes:copy];
}

-(NSFontDescriptor *)fontDescriptorWithMatrix:(NSAffineTransform *)matrix {
   NSMutableDictionary *copy=[NSMutableDictionary dictionaryWithDictionary:_attributes];

   [copy setObject:matrix forKey:NSFontMatrixAttribute];

   return [[self class] fontDescriptorWithFontAttributes:copy];
}

-(NSFontDescriptor *)fontDescriptorWithSize:(CGFloat)pointSize {
   NSMutableDictionary *copy=[NSMutableDictionary dictionaryWithDictionary:_attributes];

   [copy setObject:[NSNumber numberWithDouble:pointSize] forKey:NSFontSizeAttribute];

   return [[self class] fontDescriptorWithFontAttributes:copy];
}

-(NSFontDescriptor *)fontDescriptorWithSymbolicTraits:(NSFontSymbolicTraits)traits {
   NSMutableDictionary *copy=[NSMutableDictionary dictionaryWithDictionary:_attributes];

   NSMutableDictionary *traitsCopy = [NSMutableDictionary dictionaryWithDictionary: [_attributes objectForKey: NSFontTraitsAttribute]];
   [traitsCopy setObject: [NSNumber numberWithUnsignedInt: traits] forKey: NSFontSymbolicTrait];
   [copy setObject:traitsCopy forKey:NSFontTraitsAttribute];

   return [[self class] fontDescriptorWithFontAttributes:copy];
}

-(NSArray *)matchingFontDescriptorsWithMandatoryKeys:(NSSet *)keys {
   NSArray *names=[[NSFontManager sharedFontManager] availableFontNamesMatchingFontDescriptor:self];
   NSMutableArray *result=[NSMutableArray array];
   for(NSString *name in names){
      NSFontDescriptor *descriptor=[NSFontDescriptor fontDescriptorWithName:name size:0.0];
      if(descriptor==nil)
         continue;
      BOOL matches=YES;
      for(NSString *key in keys){
         if([descriptor objectForKey:key]==nil){
            matches=NO;
            break;
         }
      }
      if(matches)
         [result addObject:descriptor];
   }
   return result;
}

-(NSFontDescriptor *)matchingFontDescriptorWithMandatoryKeys:(NSSet *)keys {
   NSArray *matching=[self matchingFontDescriptorsWithMandatoryKeys:keys];
   return [matching count]>0 ? [matching objectAtIndex:0] : nil;
}

@end
