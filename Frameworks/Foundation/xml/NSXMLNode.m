/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Portions Copyright (c) 2026 EdenOS contributors (SPDX-License-Identifier: MPL-2.0)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSString.h>
#import <Foundation/NSXMLDTD.h>
#import <Foundation/NSXMLDTDNode.h>
#import <Foundation/NSXMLDocument.h>
#import <Foundation/NSXMLElement.h>
#import <Foundation/NSXMLNode.h>
#import <Foundation/NSXMLParser.h>

#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlerror.h>
#include <libxml/xpath.h>
#include <libxml/xpathInternals.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
   xmlNodePtr xmlNode;
   NSXMLNode *objcNode;
} EdenXMLNodeMapEntry;

typedef struct {
   EdenXMLNodeMapEntry *entries;
   size_t count;
   size_t capacity;
} EdenXMLNodeMap;

static void edenXMLNodeMapAdd(EdenXMLNodeMap *map, xmlNodePtr xmlNode, NSXMLNode *objcNode) {
   if (map == NULL || xmlNode == NULL || objcNode == NULL)
      return;
   if (map->count == map->capacity) {
      size_t newCap = (map->capacity == 0) ? 32 : map->capacity * 2;
      EdenXMLNodeMapEntry *next = realloc(map->entries, newCap * sizeof(EdenXMLNodeMapEntry));
      if (next == NULL)
         return;
      map->entries = next;
      map->capacity = newCap;
   }
   map->entries[map->count].xmlNode = xmlNode;
   map->entries[map->count].objcNode = objcNode;
   map->count++;
}

static NSXMLNode *edenXMLNodeMapLookup(const EdenXMLNodeMap *map, xmlNodePtr xmlNode) {
   if (map == NULL || xmlNode == NULL)
      return nil;
   for (size_t i = 0; i < map->count; i++) {
      if (map->entries[i].xmlNode == xmlNode)
         return map->entries[i].objcNode;
   }
   return nil;
}

static xmlNodePtr edenXMLNodeMapFindXML(const EdenXMLNodeMap *map, NSXMLNode *objcNode) {
   if (map == NULL || objcNode == NULL)
      return NULL;
   for (size_t i = 0; i < map->count; i++) {
      if (map->entries[i].objcNode == objcNode)
         return map->entries[i].xmlNode;
   }
   return NULL;
}

static void edenXMLNodeMapFree(EdenXMLNodeMap *map) {
   free(map->entries);
   map->entries = NULL;
   map->count = 0;
   map->capacity = 0;
}

static void edenXMLEscapeString(NSMutableString *result, NSString *string, BOOL isAttribute) {
   if (string == nil)
      return;
   NSUInteger length = [string length];
   if (length == 0)
      return;
   unichar *buffer = malloc(length * sizeof(unichar));
   if (buffer == NULL)
      return;
   [string getCharacters:buffer];
   NSUInteger location = 0;
   for (NSUInteger i = 0; i < length; i++) {
      unichar code = buffer[i];
      NSString *entity = nil;
      if (code == '<')
         entity = @"&lt;";
      else if (code == '&')
         entity = @"&amp;";
      else if (code == '>')
         entity = @"&gt;";
      else if (isAttribute && code == '"')
         entity = @"&quot;";
      if (entity != nil) {
         if (i > location) {
            NSString *chunk = [[NSString alloc] initWithCharacters:buffer + location length:i - location];
            [result appendString:chunk];
            [chunk release];
         }
         [result appendString:entity];
         location = i + 1;
      }
   }
   if (location == 0) {
      [result appendString:string];
   } else if (length > location) {
      NSString *chunk = [[NSString alloc] initWithCharacters:buffer + location length:length - location];
      [result appendString:chunk];
      [chunk release];
   }
   free(buffer);
}

@interface NSXMLNode (EdenXMLNodePrivate)
- (NSUInteger)_edenNodeOptions;
@end

static xmlNodePtr edenBuildXMLNode(NSXMLNode *node, xmlDocPtr doc, EdenXMLNodeMap *map);

static void edenPopulateXMLElement(NSXMLElement *elem, xmlNodePtr xmlElem, xmlDocPtr doc, EdenXMLNodeMap *map) {
   NSArray *namespaces = [elem namespaces];
   for (NSXMLNode *nsNode in namespaces) {
      NSString *prefix = [nsNode name];
      NSString *href = [nsNode stringValue];
      const xmlChar *hrefPtr = (const xmlChar *)([href length] > 0 ? [href UTF8String] : "");
      const xmlChar *prefixPtr = ([prefix length] > 0) ? (const xmlChar *)[prefix UTF8String] : NULL;
      xmlNewNs(xmlElem, hrefPtr, prefixPtr);
   }

   NSString *elemName = [elem name];
   NSString *elemPrefix = [NSXMLNode prefixForName:elemName];
   if ([elemPrefix length] > 0) {
      xmlNsPtr ns = xmlSearchNs(doc, xmlElem, (const xmlChar *)[elemPrefix UTF8String]);
      if (ns != NULL) {
         xmlSetNs(xmlElem, ns);
         NSString *local = [NSXMLNode localNameForName:elemName];
         if ([local length] > 0)
            xmlNodeSetName(xmlElem, (const xmlChar *)[local UTF8String]);
      }
   } else {
      xmlNsPtr defaultNs = xmlSearchNs(doc, xmlElem, NULL);
      if (defaultNs != NULL)
         xmlSetNs(xmlElem, defaultNs);
   }

   for (NSXMLNode *attr in [elem attributes]) {
      NSString *attrName = [attr name];
      NSString *attrVal = [attr stringValue] ? [attr stringValue] : @"";
      if ([attrName length] == 0)
         continue;
      xmlAttrPtr xAttr = xmlNewProp(xmlElem, (const xmlChar *)[attrName UTF8String],
                                    (const xmlChar *)[attrVal UTF8String]);
      if (xAttr != NULL)
         edenXMLNodeMapAdd(map, (xmlNodePtr)xAttr, attr);
   }

   NSArray *children = [elem children];
   if ([children count] > 0) {
      for (NSXMLNode *child in children) {
         xmlNodePtr xChild = edenBuildXMLNode(child, doc, map);
         if (xChild != NULL)
            xmlAddChild(xmlElem, xChild);
      }
   } else if ([elem objectValue] != nil) {
      NSString *val = [[elem objectValue] description];
      if ([val length] > 0) {
         xmlNodePtr xText = xmlNewText((const xmlChar *)[val UTF8String]);
         if (xText != NULL)
            xmlAddChild(xmlElem, xText);
      }
   }
}

static xmlNodePtr edenBuildXMLNode(NSXMLNode *node, xmlDocPtr doc, EdenXMLNodeMap *map) {
   if (node == nil)
      return NULL;

   xmlNodePtr xNode = NULL;
   switch ([node kind]) {
      case NSXMLElementKind: {
         NSString *name = [node name] ? [node name] : @"element";
         xNode = xmlNewDocNode(doc, NULL, (const xmlChar *)[name UTF8String], NULL);
         if (xNode != NULL) {
            edenXMLNodeMapAdd(map, xNode, node);
            edenPopulateXMLElement((NSXMLElement *)node, xNode, doc, map);
         }
         break;
      }
      case NSXMLTextKind: {
         NSString *val = [node stringValue] ? [node stringValue] : @"";
         if ([node _edenNodeOptions] & NSXMLNodeIsCDATA) {
            const char *utf8 = [val UTF8String];
            xNode = xmlNewCDataBlock(doc, (const xmlChar *)utf8, (int)strlen(utf8));
         } else {
            xNode = xmlNewDocText(doc, (const xmlChar *)[val UTF8String]);
         }
         edenXMLNodeMapAdd(map, xNode, node);
         break;
      }
      case NSXMLCommentKind: {
         NSString *val = [node stringValue] ? [node stringValue] : @"";
         xNode = xmlNewDocComment(doc, (const xmlChar *)[val UTF8String]);
         edenXMLNodeMapAdd(map, xNode, node);
         break;
      }
      case NSXMLProcessingInstructionKind: {
         NSString *name = [node name] ? [node name] : @"";
         NSString *val = [node stringValue] ? [node stringValue] : @"";
         xNode = xmlNewDocPI(doc, (const xmlChar *)[name UTF8String], (const xmlChar *)[val UTF8String]);
         edenXMLNodeMapAdd(map, xNode, node);
         break;
      }
      default:
         break;
   }
   return xNode;
}

static void edenRegisterNamespacesRecursive(xmlXPathContextPtr ctx, NSXMLNode *node) {
   if (node == nil)
      return;
   if ([node kind] == NSXMLElementKind) {
      for (NSXMLNode *ns in [(NSXMLElement *)node namespaces]) {
         NSString *prefix = [ns name];
         NSString *href = [ns stringValue];
         if ([prefix length] > 0 && [href length] > 0) {
            xmlXPathRegisterNs(ctx, (const xmlChar *)[prefix UTF8String], (const xmlChar *)[href UTF8String]);
         }
      }
   }
   for (NSXMLNode *child in [node children]) {
      edenRegisterNamespacesRecursive(ctx, child);
   }
}

typedef struct {
   NSMutableString *message;
   int code;
} EdenXPathErrorState;

static void edenXPathStructuredError(void *userData, const xmlError *error) {
   EdenXPathErrorState *state = (EdenXPathErrorState *)userData;
   if (state == NULL || error == NULL)
      return;
   state->code = error->code;
   if (error->message != NULL && state->message != nil) {
      [state->message appendString:[NSString stringWithUTF8String:error->message]];
   }
}

@implementation NSXMLNode

+ document {
   return [[[NSXMLDocument alloc] init] autorelease];
}

+ documentWithRootElement:(NSXMLElement *)element {
   return [[[NSXMLDocument alloc] initWithRootElement:element] autorelease];
}

+ elementWithName:(NSString *)name {
   return [[[NSXMLElement alloc] initWithName:name] autorelease];
}

+ elementWithName:(NSString *)name children:(NSArray *)children attributes:(NSArray *)attributes {
   NSXMLElement *result = [[[NSXMLElement alloc] initWithName:name] autorelease];
   [result setChildren:children];
   [result setAttributes:attributes];
   return result;
}

+ elementWithName:(NSString *)name stringValue:(NSString *)string {
   return [[[NSXMLElement alloc] initWithName:name stringValue:string] autorelease];
}

+ attributeWithName:(NSString *)name stringValue:(NSString *)string {
   NSXMLNode *result = [[[self alloc] initWithKind:NSXMLAttributeKind] autorelease];
   [result setName:name];
   [result setStringValue:string];
   return result;
}

+ commentWithStringValue:(NSString *)string {
   NSXMLNode *result = [[[self alloc] initWithKind:NSXMLCommentKind] autorelease];
   [result setStringValue:string];
   return result;
}

+ textWithStringValue:(NSString *)string {
   NSXMLNode *result = [[[self alloc] initWithKind:NSXMLTextKind] autorelease];
   [result setStringValue:string];
   return result;
}

+ processingInstructionWithName:(NSString *)name stringValue:(NSString *)string {
   NSXMLNode *result = [[[self alloc] initWithKind:NSXMLProcessingInstructionKind] autorelease];
   [result setName:name];
   [result setStringValue:string];
   return result;
}

+ DTDNodeWithXMLString:(NSString *)string {
   return [[[NSXMLDTDNode alloc] initWithXMLString:string] autorelease];
}

+ namespaceWithName:(NSString *)name stringValue:(NSString *)string {
   NSXMLNode *result = [[[self alloc] initWithKind:NSXMLNamespaceKind] autorelease];
   [result setName:name];
   [result setStringValue:string];
   return result;
}

+ (NSXMLNode *)predefinedNamespaceForPrefix:(NSString *)prefix {
   if ([prefix isEqualToString:@"xml"])
      return [self namespaceWithName:@"xml" stringValue:@"http://www.w3.org/XML/1998/namespace"];
   if ([prefix isEqualToString:@"xs"] || [prefix isEqualToString:@"xsd"])
      return [self namespaceWithName:prefix stringValue:@"http://www.w3.org/2001/XMLSchema"];
   if ([prefix isEqualToString:@"xsi"])
      return [self namespaceWithName:@"xsi" stringValue:@"http://www.w3.org/2001/XMLSchema-instance"];
   return nil;
}

+ (NSString *)prefixForName:(NSString *)name {
   if (name == nil)
      return @"";
   NSRange colon = [name rangeOfString:@":"];
   if (colon.location == NSNotFound)
      return @"";
   return [name substringToIndex:colon.location];
}

+ (NSString *)localNameForName:(NSString *)name {
   if (name == nil)
      return @"";
   NSRange colon = [name rangeOfString:@":"];
   if (colon.location == NSNotFound)
      return name;
   return [name substringFromIndex:colon.location + 1];
}

- initWithKind:(NSXMLNodeKind)kind {
   return [self initWithKind:kind options:NSXMLNodeOptionsNone];
}

- initWithKind:(NSXMLNodeKind)kind options:(NSUInteger)options {
   _parent = nil;
   _children = [[NSMutableArray alloc] init];
   _index = 0;
   _kind = kind;
   _options = options;
   _name = nil;
   _value = @"";
   return self;
}

- (void)dealloc {
   _parent = nil;
   [_children release];
   [_name release];
   [_value release];
   [super dealloc];
}

- copyWithZone:(NSZone *)zone {
   NSXMLNode *copy = [[self class] allocWithZone:zone];
   copy = [copy initWithKind:_kind options:_options];
   [copy setName:_name];
   [copy setObjectValue:_value];
   for (NSXMLNode *child in _children) {
      NSXMLNode *childCopy = [child copyWithZone:zone];
      childCopy->_parent = copy;
      [copy->_children addObject:childCopy];
      [childCopy release];
   }
   return copy;
}

- (NSUInteger)index {
   if (_parent != nil) {
      NSUInteger idx = [[_parent children] indexOfObjectIdenticalTo:self];
      if (idx != NSNotFound)
         return idx;
   }
   return _index;
}

- (NSUInteger)_edenNodeOptions {
   return _options;
}

- (NSXMLNodeKind)kind {
   return _kind;
}

- (NSUInteger)level {
   NSUInteger depth = 0;
   NSXMLNode *p = _parent;
   while (p != nil) {
      depth++;
      p = [p parent];
   }
   return depth;
}

- (NSString *)localName {
   return [NSXMLNode localNameForName:_name];
}

- (NSString *)name {
   return _name;
}

- (NSXMLNode *)nextNode {
   if ([_children count] > 0)
      return [_children objectAtIndex:0];
   NSXMLNode *cur = self;
   while (cur != nil) {
      NSXMLNode *sib = [cur nextSibling];
      if (sib != nil)
         return sib;
      cur = [cur parent];
   }
   return nil;
}

- (NSXMLNode *)nextSibling {
   if (_parent == nil)
      return nil;
   NSArray *siblings = [_parent children];
   NSUInteger idx = [siblings indexOfObjectIdenticalTo:self];
   if (idx == NSNotFound || idx + 1 >= [siblings count])
      return nil;
   return [siblings objectAtIndex:idx + 1];
}

- (NSString *)stringValue {
   if ((_kind == NSXMLElementKind || _kind == NSXMLDocumentKind) && [_children count] > 0) {
      NSMutableString *result = [NSMutableString string];
      for (NSXMLNode *child in _children) {
         NSXMLNodeKind ck = [child kind];
         if (ck == NSXMLTextKind || ck == NSXMLElementKind) {
            NSString *sv = [child stringValue];
            if (sv != nil)
               [result appendString:sv];
         }
      }
      return result;
   }
   return _value ? [_value description] : @"";
}

- (NSString *)URI {
   if (_kind == NSXMLNamespaceKind)
      return [self stringValue];
   NSString *prefix = [self prefix];
   NSXMLNode *cur = (_kind == NSXMLElementKind) ? self : _parent;
   while (cur != nil) {
      if ([cur kind] == NSXMLElementKind) {
         NSXMLNode *ns = [(NSXMLElement *)cur namespaceForPrefix:prefix];
         if (ns != nil)
            return [ns stringValue];
      }
      cur = [cur parent];
   }
   return nil;
}

- objectValue {
   return _value;
}

- (NSXMLNode *)parent {
   return _parent;
}

- (NSString *)prefix {
   if (_kind == NSXMLNamespaceKind)
      return _name ? _name : @"";
   return [NSXMLNode prefixForName:_name];
}

- (NSXMLNode *)previousNode {
   NSXMLNode *sib = [self previousSibling];
   if (sib == nil)
      return _parent;
   while ([[sib children] count] > 0)
      sib = [[sib children] lastObject];
   return sib;
}

- (NSXMLNode *)previousSibling {
   if (_parent == nil)
      return nil;
   NSArray *siblings = [_parent children];
   NSUInteger idx = [siblings indexOfObjectIdenticalTo:self];
   if (idx == NSNotFound || idx == 0)
      return nil;
   return [siblings objectAtIndex:idx - 1];
}

- (NSXMLDocument *)rootDocument {
   NSXMLNode *cur = self;
   while (cur != nil) {
      if ([cur kind] == NSXMLDocumentKind)
         return (NSXMLDocument *)cur;
      cur = [cur parent];
   }
   return nil;
}

- (NSUInteger)childCount {
   return [_children count];
}

- (NSArray *)children {
   return _children;
}

- (NSXMLNode *)childAtIndex:(NSUInteger)index {
   return [_children objectAtIndex:index];
}

- (void)setName:(NSString *)name {
   name = [name copy];
   [_name release];
   _name = name;
}

- (void)setObjectValue:object {
   object = [object retain];
   [_value release];
   _value = object;
}

- (void)setStringValue:(NSString *)string {
   string = string ? [string copy] : [@"" copy];
   [_value release];
   _value = string;
   if (_kind == NSXMLElementKind) {
      for (NSXMLNode *child in _children)
         child->_parent = nil;
      [_children removeAllObjects];
      if ([string length] > 0) {
         NSXMLNode *textNode = [[NSXMLNode alloc] initWithKind:NSXMLTextKind];
         [textNode setStringValue:string];
         textNode->_parent = self;
         [_children addObject:textNode];
         [textNode release];
      }
   }
}

- (void)setStringValue:(NSString *)string resolvingEntities:(BOOL)resolveEntities {
   (void)resolveEntities;
   [self setStringValue:string];
}

- (void)detach {
   if (_parent != nil) {
      NSUInteger idx = [_parent->_children indexOfObjectIdenticalTo:self];
      if (idx != NSNotFound)
         [_parent->_children removeObjectAtIndex:idx];
      _parent = nil;
   }
}

- (NSArray *)nodesForXPath:(NSString *)xpath error:(NSError **)error {
   if (xpath == nil) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:1
                                  userInfo:[NSDictionary dictionaryWithObject:@"XPath expression is nil"
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      return nil;
   }

   NSXMLDocument *rootDoc = [self rootDocument];
   EdenXMLNodeMap map;
   memset(&map, 0, sizeof(map));

   xmlDocPtr doc = xmlNewDoc((const xmlChar *)"1.0");
   if (doc == NULL) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:1
                                  userInfo:[NSDictionary dictionaryWithObject:@"Failed to allocate libxml2 document"
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      return nil;
   }

   if (rootDoc != nil) {
      edenXMLNodeMapAdd(&map, (xmlNodePtr)doc, rootDoc);
      for (NSXMLNode *child in [rootDoc children]) {
         xmlNodePtr xChild = edenBuildXMLNode(child, doc, &map);
         if (xChild != NULL) {
            if ([child kind] == NSXMLElementKind && xmlDocGetRootElement(doc) == NULL)
               xmlDocSetRootElement(doc, xChild);
            else
               xmlAddChild((xmlNodePtr)doc, xChild);
         }
      }
   } else if (_kind == NSXMLElementKind) {
      xmlNodePtr xRoot = edenBuildXMLNode(self, doc, &map);
      if (xRoot != NULL)
         xmlDocSetRootElement(doc, xRoot);
   } else {
      xmlNodePtr xChild = edenBuildXMLNode(self, doc, &map);
      if (xChild != NULL)
         xmlAddChild((xmlNodePtr)doc, xChild);
   }

   xmlXPathContextPtr ctx = xmlXPathNewContext(doc);
   if (ctx == NULL) {
      xmlFreeDoc(doc);
      edenXMLNodeMapFree(&map);
      return nil;
   }

   xmlNodePtr contextNode = edenXMLNodeMapFindXML(&map, self);
   ctx->node = (contextNode != NULL) ? contextNode : (xmlNodePtr)doc;

   edenRegisterNamespacesRecursive(ctx, rootDoc != nil ? (NSXMLNode *)rootDoc : self);

   EdenXPathErrorState errState;
   errState.message = [NSMutableString string];
   errState.code = 0;
   xmlSetStructuredErrorFunc(&errState, edenXPathStructuredError);

   xmlXPathObjectPtr xpathObj = xmlXPathEvalExpression((const xmlChar *)[xpath UTF8String], ctx);

   xmlSetStructuredErrorFunc(NULL, NULL);

   NSMutableArray *result = nil;
   if (xpathObj == NULL) {
      if (error != NULL) {
         NSString *msg = ([errState.message length] > 0) ? errState.message : @"Invalid XPath expression";
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:(errState.code != 0 ? errState.code : 1)
                                  userInfo:[NSDictionary dictionaryWithObject:msg
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
   } else {
      result = [NSMutableArray array];
      switch (xpathObj->type) {
         case XPATH_NODESET: {
            xmlNodeSetPtr nodes = xpathObj->nodesetval;
            if (nodes != NULL) {
               for (int i = 0; i < nodes->nodeNr; i++) {
                  xmlNodePtr xn = nodes->nodeTab[i];
                  NSXMLNode *matched = edenXMLNodeMapLookup(&map, xn);
                  if (matched != nil) {
                     [result addObject:matched];
                  } else if (xn != NULL && xn->type == XML_TEXT_NODE && xn->content != NULL) {
                     NSString *txt = [NSString stringWithUTF8String:(const char *)xn->content];
                     [result addObject:[NSXMLNode textWithStringValue:txt]];
                  }
               }
            }
            break;
         }
         case XPATH_STRING:
            if (xpathObj->stringval != NULL) {
               NSString *s = [NSString stringWithUTF8String:(const char *)xpathObj->stringval];
               [result addObject:[NSXMLNode textWithStringValue:s]];
            }
            break;
         case XPATH_NUMBER:
            [result addObject:[NSXMLNode textWithStringValue:[NSString stringWithFormat:@"%g", xpathObj->floatval]]];
            break;
         case XPATH_BOOLEAN:
            [result addObject:[NSXMLNode textWithStringValue:(xpathObj->boolval ? @"true" : @"false")]];
            break;
         default:
            break;
      }
      xmlXPathFreeObject(xpathObj);
   }

   xmlXPathFreeContext(ctx);
   xmlFreeDoc(doc);
   edenXMLNodeMapFree(&map);

   return result;
}

- (NSArray *)objectsForXQuery:(NSString *)xquery constants:(NSDictionary *)constants error:(NSError **)error {
   (void)xquery;
   (void)constants;
   (void)error;
   NSUnimplementedMethod();
   return nil;
}

- (NSArray *)objectsForXQuery:(NSString *)xquery error:(NSError **)error {
   return [self objectsForXQuery:xquery constants:nil error:error];
}

- (NSString *)XMLString {
   return [self XMLStringWithOptions:NSXMLNodeOptionsNone];
}

- (NSString *)XMLStringWithOptions:(NSUInteger)options {
   NSMutableString *result = [NSMutableString string];

   switch ([self kind]) {
      case NSXMLAttributeKind: {
         NSString *quote = (options & NSXMLNodeUseSingleQuotes) ? @"'" : @"\"";
         [result appendString:_name ? _name : @""];
         [result appendString:@"="];
         [result appendString:quote];
         edenXMLEscapeString(result, [self stringValue], YES);
         [result appendString:quote];
         break;
      }
      case NSXMLNamespaceKind: {
         NSString *quote = (options & NSXMLNodeUseSingleQuotes) ? @"'" : @"\"";
         if ([_name length] > 0) {
            [result appendString:@"xmlns:"];
            [result appendString:_name];
         } else {
            [result appendString:@"xmlns"];
         }
         [result appendString:@"="];
         [result appendString:quote];
         edenXMLEscapeString(result, [self stringValue], YES);
         [result appendString:quote];
         break;
      }
      case NSXMLProcessingInstructionKind:
         [result appendString:@"<?"];
         [result appendString:_name ? _name : @""];
         if ([[self stringValue] length] > 0) {
            [result appendString:@" "];
            [result appendString:[self stringValue]];
         }
         [result appendString:@"?>"];
         break;

      case NSXMLCommentKind:
         [result appendString:@"<!--"];
         [result appendString:[self stringValue]];
         [result appendString:@"-->"];
         break;

      case NSXMLTextKind:
         if ((_options & NSXMLNodeIsCDATA) || (options & NSXMLNodeIsCDATA)) {
            [result appendString:@"<![CDATA["];
            [result appendString:[self stringValue]];
            [result appendString:@"]]>"];
         } else if (options & NSXMLNodeNeverEscapeContents) {
            [result appendString:[self stringValue]];
         } else {
            edenXMLEscapeString(result, [self stringValue], NO);
         }
         break;

      default:
         break;
   }

   return result;
}

- (NSString *)XPath {
   if (_kind == NSXMLDocumentKind)
      return @"/";
   if (_parent == nil)
      return _name ? _name : @"";
   NSString *parentPath = [_parent XPath];
   NSString *sep = [parentPath isEqualToString:@"/"] ? @"" : @"/";
   if (_kind == NSXMLAttributeKind)
      return [NSString stringWithFormat:@"%@%@@%@", parentPath, sep, _name];
   if (_kind == NSXMLElementKind)
      return [NSString stringWithFormat:@"%@%@%@", parentPath, sep, _name];
   return parentPath;
}

- (NSString *)canonicalXMLStringPreservingComments:(BOOL)comments {
   (void)comments;
   return [self XMLStringWithOptions:NSXMLNodeOptionsNone];
}

- (NSString *)description {
   return [self XMLString];
}

@end
