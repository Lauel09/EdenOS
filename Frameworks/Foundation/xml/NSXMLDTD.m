/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Portions Copyright (c) 2026 EdenOS contributors (SPDX-License-Identifier: MPL-2.0)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSString.h>
#import <Foundation/NSXMLDTD.h>
#import <Foundation/NSXMLDTDNode.h>
#import <Foundation/NSXMLParser.h>

#include <libxml/parser.h>
#include <libxml/tree.h>

@implementation NSXMLDTD

+ (NSXMLDTDNode *)predefinedEntityDeclarationForName:(NSString *)name {
   NSString *val = nil;
   if ([name isEqualToString:@"amp"])
      val = @"&";
   else if ([name isEqualToString:@"lt"])
      val = @"<";
   else if ([name isEqualToString:@"gt"])
      val = @">";
   else if ([name isEqualToString:@"apos"])
      val = @"'";
   else if ([name isEqualToString:@"quot"])
      val = @"\"";
   if (val == nil)
      return nil;
   NSXMLDTDNode *node = [[[NSXMLDTDNode alloc] initWithKind:NSXMLEntityDeclarationKind] autorelease];
   [node setName:name];
   [node setStringValue:val];
   return node;
}

- initWithData:(NSData *)data options:(NSUInteger)options error:(NSError **)error {
   self = [super initWithKind:NSXMLDTDKind options:options];
   if (self == nil)
      return nil;
   if (data == nil || [data length] == 0) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:5
                                  userInfo:[NSDictionary dictionaryWithObject:@"Empty DTD data"
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      [self release];
      return nil;
   }
   xmlParserInputBufferPtr buf = xmlParserInputBufferCreateMem((const char *)[data bytes], (int)[data length],
                                                               XML_CHAR_ENCODING_UTF8);
   if (buf == NULL) {
      [self release];
      return nil;
   }
   xmlDtdPtr dtd = xmlIOParseDTD(NULL, buf, XML_CHAR_ENCODING_UTF8);
   if (dtd == NULL) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:1
                                  userInfo:[NSDictionary dictionaryWithObject:@"Failed to parse DTD"
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      [self release];
      return nil;
   }
   if (dtd->name != NULL)
      [self setName:[NSString stringWithUTF8String:(const char *)dtd->name]];
   if (dtd->ExternalID != NULL)
      [self setPublicID:[NSString stringWithUTF8String:(const char *)dtd->ExternalID]];
   if (dtd->SystemID != NULL)
      [self setSystemID:[NSString stringWithUTF8String:(const char *)dtd->SystemID]];
   xmlFreeDtd(dtd);
   return self;
}

- initWithContentsOfURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)error {
   NSData *data = [NSData dataWithContentsOfURL:url options:0 error:error];
   if (data == nil) {
      [self release];
      return nil;
   }
   return [self initWithData:data options:options error:error];
}

- (void)dealloc {
   [_publicID release];
   [_systemID release];
   [super dealloc];
}

- (NSString *)publicID {
   return _publicID;
}

- (NSString *)systemID {
   return _systemID;
}

- (NSXMLDTDNode *)attributeDeclarationForName:(NSString *)attributeName elementName:(NSString *)elementName {
   (void)elementName;
   for (NSXMLNode *child in _children) {
      if ([child kind] == NSXMLAttributeDeclarationKind && [[child name] isEqualToString:attributeName])
         return (NSXMLDTDNode *)child;
   }
   return nil;
}

- (NSXMLDTDNode *)elementDeclarationForName:(NSString *)name {
   for (NSXMLNode *child in _children) {
      if ([child kind] == NSXMLElementDeclarationKind && [[child name] isEqualToString:name])
         return (NSXMLDTDNode *)child;
   }
   return nil;
}

- (NSXMLDTDNode *)entityDeclarationForName:(NSString *)name {
   for (NSXMLNode *child in _children) {
      if ([child kind] == NSXMLEntityDeclarationKind && [[child name] isEqualToString:name])
         return (NSXMLDTDNode *)child;
   }
   return [NSXMLDTD predefinedEntityDeclarationForName:name];
}

- (NSXMLDTDNode *)notationDeclarationForName:(NSString *)name {
   for (NSXMLNode *child in _children) {
      if ([child kind] == NSXMLNotationDeclarationKind && [[child name] isEqualToString:name])
         return (NSXMLDTDNode *)child;
   }
   return nil;
}

- (void)setPublicID:(NSString *)publicID {
   publicID = [publicID copy];
   [_publicID release];
   _publicID = publicID;
}

- (void)setSystemID:(NSString *)systemID {
   systemID = [systemID copy];
   [_systemID release];
   _systemID = systemID;
}

- (void)setChildren:(NSArray *)children {
   for (NSXMLNode *old in _children)
      old->_parent = nil;
   [_children removeAllObjects];
   for (NSXMLNode *child in children)
      [self addChild:child];
}

- (void)addChild:(NSXMLNode *)node {
   if (node == nil)
      return;
   node->_parent = self;
   [_children addObject:node];
}

- (void)insertChild:(NSXMLNode *)child atIndex:(NSUInteger)index {
   if (child == nil)
      return;
   child->_parent = self;
   [_children insertObject:child atIndex:index];
}

- (void)insertChildren:(NSArray *)children atIndex:(NSUInteger)index {
   NSUInteger count = [children count];
   for (NSUInteger i = 0; i < count; i++) {
      NSXMLNode *child = [children objectAtIndex:i];
      child->_parent = self;
      [_children insertObject:child atIndex:index + i];
   }
}

- (void)removeChildAtIndex:(NSUInteger)index {
   NSXMLNode *child = [_children objectAtIndex:index];
   child->_parent = nil;
   [_children removeObjectAtIndex:index];
}

- (void)replaceChildAtIndex:(NSUInteger)index withNode:(NSXMLNode *)node {
   NSXMLNode *old = [_children objectAtIndex:index];
   old->_parent = nil;
   node->_parent = self;
   [_children replaceObjectAtIndex:index withObject:node];
}

- (NSString *)XMLStringWithOptions:(NSUInteger)options {
   (void)options;
   if ([_name length] == 0)
      return @"";
   NSMutableString *result = [NSMutableString stringWithFormat:@"<!DOCTYPE %@", _name];
   if ([_publicID length] > 0) {
      [result appendFormat:@" PUBLIC \"%@\"", _publicID];
      if ([_systemID length] > 0)
         [result appendFormat:@" \"%@\"", _systemID];
   } else if ([_systemID length] > 0) {
      [result appendFormat:@" SYSTEM \"%@\"", _systemID];
   }
   [result appendString:@">"];
   return result;
}

@end
