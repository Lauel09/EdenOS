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
#import <Foundation/NSXMLDocument.h>
#import <Foundation/NSXMLElement.h>
#import <Foundation/NSXMLParser.h>

#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlerror.h>
#include <libxml/xmlsave.h>
#include <string.h>

typedef struct {
   NSMutableString *message;
   int code;
   int line;
   int column;
} EdenXMLDocErrorState;

static void edenXMLDocStructuredError(void *userData, const xmlError *error) {
   EdenXMLDocErrorState *state = (EdenXMLDocErrorState *)userData;
   if (state == NULL || error == NULL)
      return;
   if (state->code == 0) {
      state->code = error->code;
      state->line = error->line;
      state->column = error->int2;
   }
   if (error->message != NULL && state->message != nil) {
      [state->message appendString:[NSString stringWithUTF8String:error->message]];
   }
}

static NSString *edenNSStringFromXMLChar(const xmlChar *s) {
   if (s == NULL)
      return nil;
   return [NSString stringWithUTF8String:(const char *)s];
}

static NSXMLNode *edenConvertXMLNode(xmlNodePtr xNode, NSUInteger options) {
   if (xNode == NULL)
      return nil;

   switch (xNode->type) {
      case XML_ELEMENT_NODE: {
         NSString *localName = edenNSStringFromXMLChar(xNode->name);
         NSString *fullName = localName;
         if (xNode->ns != NULL && xNode->ns->prefix != NULL) {
            NSString *prefix = edenNSStringFromXMLChar(xNode->ns->prefix);
            fullName = [NSString stringWithFormat:@"%@:%@", prefix, localName];
         }
         NSXMLElement *elem = [[[NSXMLElement alloc] initWithName:fullName] autorelease];

         for (xmlNsPtr ns = xNode->nsDef; ns != NULL; ns = ns->next) {
            NSString *prefix = ns->prefix ? edenNSStringFromXMLChar(ns->prefix) : @"";
            NSString *href = ns->href ? edenNSStringFromXMLChar(ns->href) : @"";
            NSXMLNode *nsNode = [NSXMLNode namespaceWithName:prefix stringValue:href];
            [elem addNamespace:nsNode];
         }

         for (xmlAttrPtr attr = xNode->properties; attr != NULL; attr = attr->next) {
            NSString *attrLocal = edenNSStringFromXMLChar(attr->name);
            NSString *attrName = attrLocal;
            if (attr->ns != NULL && attr->ns->prefix != NULL) {
               NSString *prefix = edenNSStringFromXMLChar(attr->ns->prefix);
               attrName = [NSString stringWithFormat:@"%@:%@", prefix, attrLocal];
            }
            xmlChar *valChars = xmlNodeListGetString(xNode->doc, attr->children, 1);
            NSString *attrVal = valChars ? edenNSStringFromXMLChar(valChars) : @"";
            if (valChars != NULL)
               xmlFree(valChars);
            NSXMLNode *attrNode = [NSXMLNode attributeWithName:attrName stringValue:attrVal];
            [elem addAttribute:attrNode];
         }

         for (xmlNodePtr child = xNode->children; child != NULL; child = child->next) {
            NSXMLNode *childNode = edenConvertXMLNode(child, options);
            if (childNode != nil)
               [elem addChild:childNode];
         }
         return elem;
      }

      case XML_TEXT_NODE: {
         NSString *text = edenNSStringFromXMLChar(xNode->content);
         if (text == nil)
            text = @"";
         if ((options & NSXMLDocumentTidyXML) && xmlIsBlankNode(xNode))
            return nil;
         return [NSXMLNode textWithStringValue:text];
      }

      case XML_CDATA_SECTION_NODE: {
         NSString *text = edenNSStringFromXMLChar(xNode->content);
         if (text == nil)
            text = @"";
         NSUInteger textOpts = (options & NSXMLNodePreserveCDATA) ? NSXMLNodeIsCDATA : NSXMLNodeOptionsNone;
         NSXMLNode *node = [[[NSXMLNode alloc] initWithKind:NSXMLTextKind options:textOpts] autorelease];
         [node setStringValue:text];
         return node;
      }

      case XML_COMMENT_NODE: {
         NSString *text = edenNSStringFromXMLChar(xNode->content);
         return [NSXMLNode commentWithStringValue:(text ? text : @"")];
      }

      case XML_PI_NODE: {
         NSString *name = edenNSStringFromXMLChar(xNode->name);
         NSString *content = edenNSStringFromXMLChar(xNode->content);
         return [NSXMLNode processingInstructionWithName:(name ? name : @"")
                                             stringValue:(content ? content : @"")];
      }

      case XML_ENTITY_REF_NODE: {
         /* When external entities are blocked (XML_PARSE_NONET, no XML_PARSE_NOENT),
          * unexpanded external entity references produce no leaked content. */
         return nil;
      }

      default:
         return nil;
   }
}

@implementation NSXMLDocument

+ (Class)replacementClassForClass:(Class)aClass {
   return aClass;
}

- init {
   [super initWithKind:NSXMLDocumentKind options:NSXMLNodeOptionsNone];
   _contentKind = NSXMLDocumentXMLKind;
   _version = [@"1.0" copy];
   _characterEncoding = [@"UTF-8" copy];
   return self;
}

- initWithRootElement:(NSXMLElement *)element {
   self = [self init];
   if (self == nil)
      return nil;
   if (element != nil)
      [self setRootElement:element];
   return self;
}

- initWithXMLString:(NSString *)string options:(NSUInteger)options error:(NSError **)error {
   if (string == nil) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:1
                                  userInfo:[NSDictionary dictionaryWithObject:@"XML string is nil"
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      [self release];
      return nil;
   }
   NSData *data = [string dataUsingEncoding:NSUTF8StringEncoding];
   return [self initWithData:data options:options error:error];
}

- initWithData:(NSData *)data options:(NSUInteger)options error:(NSError **)error {
   self = [self init];
   if (self == nil)
      return nil;

   _options = options;

   if (data == nil || [data length] == 0) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:5
                                  userInfo:[NSDictionary dictionaryWithObject:@"Empty XML document"
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      [self release];
      return nil;
   }

   /* Security default: XML_PARSE_NONET is ALWAYS enabled unless the caller
    * explicitly opts in with NSXMLNodeLoadExternalEntitiesAlways (and did not
    * also set NSXMLNodeLoadExternalEntitiesNever). */
   int xmlOpts = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
   if ((options & NSXMLNodeLoadExternalEntitiesAlways) != 0 &&
       (options & NSXMLNodeLoadExternalEntitiesNever) == 0) {
      xmlOpts &= ~XML_PARSE_NONET;
      xmlOpts |= XML_PARSE_NOENT | XML_PARSE_DTDLOAD;
   }
   if (options & NSXMLDocumentValidate)
      xmlOpts |= XML_PARSE_DTDVALID;
   if (options & NSXMLDocumentTidyXML)
      xmlOpts |= XML_PARSE_NOBLANKS;

   EdenXMLDocErrorState errState;
   errState.message = [NSMutableString string];
   errState.code = 0;
   errState.line = 0;
   errState.column = 0;
   xmlSetStructuredErrorFunc(&errState, edenXMLDocStructuredError);

   xmlDocPtr doc = xmlReadMemory((const char *)[data bytes], (int)[data length], NULL, NULL, xmlOpts);

   xmlSetStructuredErrorFunc(NULL, NULL);

   if (doc == NULL) {
      if (error != NULL) {
         NSString *msg = ([errState.message length] > 0) ? errState.message : @"XML parse error";
         *error = [NSError errorWithDomain:NSXMLParserErrorDomain
                                      code:(errState.code != 0 ? errState.code : 1)
                                  userInfo:[NSDictionary dictionaryWithObject:msg
                                                                       forKey:NSLocalizedDescriptionKey]];
      }
      [self release];
      return nil;
   }

   if (doc->version != NULL)
      [self setVersion:edenNSStringFromXMLChar(doc->version)];
   if (doc->encoding != NULL)
      [self setCharacterEncoding:edenNSStringFromXMLChar(doc->encoding)];
   _isStandalone = (doc->standalone == 1);

   if (doc->intSubset != NULL) {
      NSXMLDTD *dtd = [[NSXMLDTD alloc] initWithKind:NSXMLDTDKind options:options];
      if (doc->intSubset->name != NULL)
         [dtd setName:edenNSStringFromXMLChar(doc->intSubset->name)];
      if (doc->intSubset->ExternalID != NULL)
         [dtd setPublicID:edenNSStringFromXMLChar(doc->intSubset->ExternalID)];
      if (doc->intSubset->SystemID != NULL)
         [dtd setSystemID:edenNSStringFromXMLChar(doc->intSubset->SystemID)];
      [self setDTD:dtd];
      [dtd release];
   }

   for (xmlNodePtr child = doc->children; child != NULL; child = child->next) {
      if (child->type == XML_DTD_NODE)
         continue;
      NSXMLNode *node = edenConvertXMLNode(child, options);
      if (node != nil) {
         [self addChild:node];
         if ([node kind] == NSXMLElementKind && _rootElement == nil) {
            _rootElement = [(NSXMLElement *)node retain];
         }
      }
   }

   xmlFreeDoc(doc);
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
   [_elementStack release];
   [_rootElement release];
   [_version release];
   [_characterEncoding release];
   [_mimeType release];
   [_dtd release];
   [_uri release];
   [super dealloc];
}

- (NSXMLDocumentContentKind)documentContentKind {
   return _contentKind;
}

- (NSString *)version {
   return _version;
}

- (NSString *)characterEncoding {
   return _characterEncoding;
}

- (NSString *)MIMEType {
   return _mimeType;
}

- (BOOL)isStandalone {
   return _isStandalone;
}

- (NSXMLElement *)rootElement {
   if (_rootElement != nil)
      return _rootElement;
   for (NSXMLNode *child in _children) {
      if ([child kind] == NSXMLElementKind)
         return (NSXMLElement *)child;
   }
   return nil;
}

- (NSXMLDTD *)DTD {
   return _dtd;
}

- (NSString *)URI {
   return _uri;
}

- (void)setDocumentContentKind:(NSXMLDocumentContentKind)kind {
   _contentKind = kind;
}

- (void)setCharacterEncoding:(NSString *)encoding {
   encoding = [encoding copy];
   [_characterEncoding release];
   _characterEncoding = encoding;
}

- (void)setVersion:(NSString *)version {
   version = [version copy];
   [_version release];
   _version = version;
}

- (void)setMIMEType:(NSString *)mimeType {
   mimeType = [mimeType copy];
   [_mimeType release];
   _mimeType = mimeType;
}

- (void)setStandalone:(BOOL)flag {
   _isStandalone = flag;
}

- (void)setRootElement:(NSXMLNode *)element {
   if (_rootElement != nil) {
      [_rootElement detach];
      [_rootElement release];
      _rootElement = nil;
   }
   if (element != nil) {
      _rootElement = [(NSXMLElement *)element retain];
      [self addChild:element];
   }
}

- (void)setDTD:(NSXMLDTD *)dtd {
   dtd = [dtd retain];
   [_dtd release];
   _dtd = dtd;
}

- (void)setURI:(NSString *)uri {
   uri = [uri copy];
   [_uri release];
   _uri = uri;
}

- (void)setChildren:(NSArray *)children {
   for (NSXMLNode *old in _children)
      old->_parent = nil;
   [_children removeAllObjects];
   [_rootElement release];
   _rootElement = nil;
   for (NSXMLNode *child in children) {
      [self addChild:child];
      if ([child kind] == NSXMLElementKind && _rootElement == nil)
         _rootElement = [(NSXMLElement *)child retain];
   }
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
   if (child == _rootElement) {
      [_rootElement release];
      _rootElement = nil;
   }
   child->_parent = nil;
   [_children removeObjectAtIndex:index];
}

- (void)replaceChildAtIndex:(NSUInteger)index withNode:(NSXMLNode *)node {
   NSXMLNode *old = [_children objectAtIndex:index];
   if (old == _rootElement) {
      [_rootElement release];
      _rootElement = ([node kind] == NSXMLElementKind) ? [(NSXMLElement *)node retain] : nil;
   }
   old->_parent = nil;
   node->_parent = self;
   [_children replaceObjectAtIndex:index withObject:node];
}

- (BOOL)validateAndReturnError:(NSError **)error {
   (void)error;
   return YES;
}

- (NSString *)XMLStringWithOptions:(NSUInteger)options {
   NSMutableString *result = [NSMutableString string];
   NSString *ver = [_version length] > 0 ? _version : @"1.0";
   NSString *enc = [_characterEncoding length] > 0 ? _characterEncoding : @"UTF-8";

   [result appendFormat:@"<?xml version=\"%@\" encoding=\"%@\"", ver, enc];
   if (_isStandalone)
      [result appendString:@" standalone=\"yes\""];
   [result appendString:@"?>"];

   if (options & NSXMLNodePrettyPrint)
      [result appendString:@"\n"];

   if (_dtd != nil) {
      NSString *dtdStr = [_dtd XMLStringWithOptions:options];
      if ([dtdStr length] > 0) {
         [result appendString:dtdStr];
         if (options & NSXMLNodePrettyPrint)
            [result appendString:@"\n"];
      }
   }

   for (NSXMLNode *node in _children)
      [result appendString:[node XMLStringWithOptions:options]];

   return result;
}

- (NSData *)XMLData {
   return [self XMLDataWithOptions:NSXMLNodeOptionsNone];
}

- (NSData *)XMLDataWithOptions:(NSUInteger)options {
   NSString *string = [self XMLStringWithOptions:options];
   return [string dataUsingEncoding:NSUTF8StringEncoding];
}

- objectByApplyingXSLT:(NSData *)xslt arguments:(NSDictionary *)arguments error:(NSError **)error {
   (void)xslt;
   (void)arguments;
   (void)error;
   NSUnimplementedMethod();
   return nil;
}

- objectByApplyingXSLTAtURL:(NSURL *)url arguments:(NSDictionary *)arguments error:(NSError **)error {
   (void)url;
   (void)arguments;
   (void)error;
   NSUnimplementedMethod();
   return nil;
}

- objectByApplyingXSLTString:(NSString *)string arguments:(NSDictionary *)arguments error:(NSError **)error {
   (void)string;
   (void)arguments;
   (void)error;
   NSUnimplementedMethod();
   return nil;
}

@end
