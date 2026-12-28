/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Portions Copyright (c) 2026 EdenOS contributors (SPDX-License-Identifier: MPL-2.0)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSString.h>
#import <Foundation/NSXMLDocument.h>
#import <Foundation/NSXMLElement.h>
#import <Foundation/NSXMLNode.h>

@implementation NSXMLElement

- initWithName:(NSString *)name {
   [super initWithKind:NSXMLElementKind options:NSXMLNodeOptionsNone];
   _name = [name copy];
   _attributes = [[NSMutableDictionary alloc] init];
   _namespaces = [[NSMutableDictionary alloc] init];
   return self;
}

- initWithName:(NSString *)name stringValue:(NSString *)string {
   [self initWithName:name];
   if (string != nil)
      [self setStringValue:string];
   return self;
}

- initWithName:(NSString *)name URI:(NSString *)uri {
   [self initWithName:name];
   if ([uri length] > 0) {
      NSString *prefix = [NSXMLNode prefixForName:name];
      NSXMLNode *ns = [NSXMLNode namespaceWithName:prefix stringValue:uri];
      [self addNamespace:ns];
   }
   return self;
}

- initWithXMLString:(NSString *)xml error:(NSError **)error {
   NSXMLDocument *doc = [[NSXMLDocument alloc] initWithXMLString:xml options:NSXMLNodeOptionsNone error:error];
   if (doc == nil) {
      [self release];
      return nil;
   }
   NSXMLElement *root = [[doc rootElement] retain];
   [root detach];
   [doc release];
   [self release];
   return root;
}

- (void)dealloc {
   [_attributes release];
   [_namespaces release];
   [super dealloc];
}

- copyWithZone:(NSZone *)zone {
   NSXMLElement *copy = [[NSXMLElement allocWithZone:zone] initWithName:_name];
   for (NSXMLNode *attr in [self attributes]) {
      NSXMLNode *attrCopy = [attr copyWithZone:zone];
      [copy addAttribute:attrCopy];
      [attrCopy release];
   }
   for (NSXMLNode *ns in [self namespaces]) {
      NSXMLNode *nsCopy = [ns copyWithZone:zone];
      [copy addNamespace:nsCopy];
      [nsCopy release];
   }
   for (NSXMLNode *child in _children) {
      NSXMLNode *childCopy = [child copyWithZone:zone];
      [copy addChild:childCopy];
      [childCopy release];
   }
   return copy;
}

- (NSArray *)attributes {
   return [_attributes allValues];
}

- (NSXMLNode *)attributeForLocalName:(NSString *)name URI:(NSString *)uri {
   for (NSXMLNode *attr in [_attributes allValues]) {
      if ([[attr localName] isEqualToString:name]) {
         if (uri == nil || [[attr URI] isEqualToString:uri])
            return attr;
      }
   }
   return nil;
}

- (NSXMLNode *)attributeForName:(NSString *)name {
   return [_attributes objectForKey:name];
}

- (NSArray *)elementsForLocalName:(NSString *)localName URI:(NSString *)uri {
   NSMutableArray *result = [NSMutableArray array];
   for (NSXMLNode *node in _children) {
      if ([node kind] == NSXMLElementKind && [[node localName] isEqualToString:localName]) {
         if (uri == nil || [[node URI] isEqualToString:uri])
            [result addObject:node];
      }
   }
   return result;
}

- (NSArray *)elementsForName:(NSString *)name {
   NSMutableArray *result = [NSMutableArray array];
   for (NSXMLNode *node in _children) {
      if ([node kind] == NSXMLElementKind && [[node name] isEqualToString:name])
         [result addObject:node];
   }
   return result;
}

- (NSArray *)namespaces {
   return [_namespaces allValues];
}

- (NSXMLNode *)namespaceForPrefix:(NSString *)prefix {
   NSString *key = prefix ? prefix : @"";
   return [_namespaces objectForKey:key];
}

- (void)setAttributes:(NSArray *)attributes {
   [_attributes removeAllObjects];
   for (NSXMLNode *add in attributes) {
      [self addAttribute:add];
   }
}

- (void)setAttributesAsDictionary:(NSDictionary *)attributes {
   [_attributes removeAllObjects];
   NSEnumerator *state = [attributes keyEnumerator];
   NSString *name;
   while ((name = [state nextObject]) != nil) {
      NSString *value = [[attributes objectForKey:name] description];
      NSXMLNode *node = [NSXMLNode attributeWithName:name stringValue:value];
      [self addAttribute:node];
   }
}

- (void)setChildren:(NSArray *)children {
   for (NSXMLNode *old in _children)
      old->_parent = nil;
   [_children removeAllObjects];
   for (NSXMLNode *child in children)
      [self addChild:child];
}

- (void)setNamespaces:(NSArray *)namespaces {
   [_namespaces removeAllObjects];
   for (NSXMLNode *ns in namespaces)
      [self addNamespace:ns];
}

- (void)addChild:(NSXMLNode *)node {
   if (node == nil)
      return;
   node->_parent = self;
   node->_index = [_children count];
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

- (void)addAttribute:(NSXMLNode *)attribute {
   if (attribute == nil || [attribute name] == nil)
      return;
   attribute->_parent = self;
   [_attributes setObject:attribute forKey:[attribute name]];
}

- (void)removeAttributeForName:(NSString *)name {
   NSXMLNode *attr = [_attributes objectForKey:name];
   if (attr != nil)
      attr->_parent = nil;
   [_attributes removeObjectForKey:name];
}

- (void)addNamespace:(NSXMLNode *)namespace {
   if (namespace == nil)
      return;
   NSString *key = [namespace name] ? [namespace name] : @"";
   namespace->_parent = self;
   [_namespaces setObject:namespace forKey:key];
}

- (void)removeNamespaceForPrefix:(NSString *)prefix {
   NSString *key = prefix ? prefix : @"";
   NSXMLNode *ns = [_namespaces objectForKey:key];
   if (ns != nil)
      ns->_parent = nil;
   [_namespaces removeObjectForKey:key];
}

- (NSXMLNode *)resolveNamespaceForName:(NSString *)name {
   if (name == nil)
      return nil;
   NSString *prefix = [NSXMLNode prefixForName:name];
   if (prefix == nil)
      prefix = @"";
   NSXMLNode *node = self;
   while (node != nil) {
      if ([node isKindOfClass:[NSXMLElement class]]) {
         NSXMLNode *ns = [((NSXMLElement *)node) namespaceForPrefix:prefix];
         if (ns != nil)
            return ns;
      }
      node = [node parent];
   }
   if ([prefix length] > 0)
      return [NSXMLNode predefinedNamespaceForPrefix:prefix];
   return nil;
}

- (NSString *)resolvePrefixForNamespaceURI:(NSString *)uri {
   if (uri == nil)
      return nil;
   NSXMLNode *node = self;
   while (node != nil) {
      if ([node isKindOfClass:[NSXMLElement class]]) {
         NSArray *namespaces = [((NSXMLElement *)node) namespaces];
         for (NSXMLNode *ns in namespaces) {
            if ([[ns stringValue] isEqualToString:uri])
               return [ns name] ? [ns name] : @"";
         }
      }
      node = [node parent];
   }
   return nil;
}

- (void)normalizeAdjacentTextNodesPreservingCDATA:(BOOL)preserve {
   NSMutableArray *merged = [NSMutableArray array];
   NSXMLNode *prevText = nil;
   for (NSXMLNode *child in _children) {
      BOOL isPlainText = ([child kind] == NSXMLTextKind) && (!preserve || !(child->_options & NSXMLNodeIsCDATA));
      if (isPlainText && prevText != nil) {
         NSString *combined = [[prevText stringValue] stringByAppendingString:[child stringValue]];
         [prevText setStringValue:combined];
         child->_parent = nil;
      } else {
         [merged addObject:child];
         prevText = isPlainText ? child : nil;
      }
   }
   [_children setArray:merged];
}

- (NSString *)XMLStringWithOptions:(NSUInteger)options {
   NSMutableString *result = [NSMutableString string];

   [result appendString:@"<"];
   [result appendString:_name ? _name : @""];

   NSArray *nsKeys = [[_namespaces allKeys] sortedArrayUsingSelector:@selector(compare:)];
   for (NSString *key in nsKeys) {
      NSXMLNode *ns = [_namespaces objectForKey:key];
      [result appendString:@" "];
      [result appendString:[ns XMLStringWithOptions:options]];
   }

   NSArray *attrKeys = [[_attributes allKeys] sortedArrayUsingSelector:@selector(compare:)];
   for (NSString *key in attrKeys) {
      NSXMLNode *attribute = [_attributes objectForKey:key];
      [result appendString:@" "];
      [result appendString:[attribute XMLStringWithOptions:options]];
   }

   if ([_children count] == 0) {
      if (options & NSXMLNodeCompactEmptyElement) {
         [result appendString:@"/>"];
      } else {
         [result appendString:@"></"];
         [result appendString:_name ? _name : @""];
         [result appendString:@">"];
      }
      return result;
   }

   [result appendString:@">"];
   for (NSXMLNode *child in _children) {
      [result appendString:[child XMLStringWithOptions:options]];
   }
   [result appendString:@"</"];
   [result appendString:_name ? _name : @""];
   [result appendString:@">"];

   return result;
}

@end
