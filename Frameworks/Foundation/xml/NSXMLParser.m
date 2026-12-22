/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Portions Copyright (c) 2026 EdenOS contributors (SPDX-License-Identifier: MPL-2.0)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSString.h>
#import <Foundation/NSXMLParser.h>

#include <libxml/parser.h>
#include <libxml/xmlerror.h>
#include <string.h>

typedef struct {
   NSXMLParser *parser;
   xmlParserCtxtPtr ctxt;
   NSMutableArray *nsPrefixStack;
   BOOL aborted;
   BOOL failed;
} EdenXMLParserCtx;

static NSString *edenStrFromXML(const xmlChar *s) {
   if (s == NULL)
      return nil;
   return [NSString stringWithUTF8String:(const char *)s];
}

static void edenSAXStartDocument(void *ctx) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted)
      return;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parserDidStartDocument:)])
      [del parserDidStartDocument:pctx->parser];
}

static void edenSAXEndDocument(void *ctx) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted)
      return;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parserDidEndDocument:)])
      [del parserDidEndDocument:pctx->parser];
}

static void edenSAXStartElementNs(void *ctx,
                                  const xmlChar *localname,
                                  const xmlChar *prefix,
                                  const xmlChar *URI,
                                  int nb_namespaces,
                                  const xmlChar **namespaces,
                                  int nb_attributes,
                                  int nb_defaulted,
                                  const xmlChar **attributes) {
   (void)nb_defaulted;
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted)
      return;

   NSXMLParser *parser = pctx->parser;
   id del = [parser delegate];
   BOOL processNS = [parser shouldProcessNamespaces];
   BOOL reportPrefixes = [parser shouldReportNamespacePrefixes];

   NSMutableArray *prefixesHere = [NSMutableArray array];
   if (reportPrefixes && nb_namespaces > 0) {
      for (int i = 0; i < nb_namespaces; i++) {
         NSString *p = namespaces[i * 2] ? edenStrFromXML(namespaces[i * 2]) : @"";
         NSString *u = namespaces[i * 2 + 1] ? edenStrFromXML(namespaces[i * 2 + 1]) : @"";
         [prefixesHere addObject:p];
         if ([del respondsToSelector:@selector(parser:didStartMappingPrefix:toURI:)])
            [del parser:parser didStartMappingPrefix:p toURI:u];
      }
   }
   [pctx->nsPrefixStack addObject:prefixesHere];

   NSMutableDictionary *attrDict = [NSMutableDictionary dictionary];
   if (!processNS && nb_namespaces > 0) {
      for (int i = 0; i < nb_namespaces; i++) {
         NSString *p = namespaces[i * 2] ? edenStrFromXML(namespaces[i * 2]) : @"";
         NSString *u = namespaces[i * 2 + 1] ? edenStrFromXML(namespaces[i * 2 + 1]) : @"";
         NSString *key = ([p length] > 0) ? [NSString stringWithFormat:@"xmlns:%@", p] : @"xmlns";
         [attrDict setObject:u forKey:key];
      }
   }
   for (int i = 0; i < nb_attributes; i++) {
      const xmlChar *aLocal = attributes[i * 5 + 0];
      const xmlChar *aPrefix = attributes[i * 5 + 1];
      const xmlChar *aValStart = attributes[i * 5 + 3];
      const xmlChar *aValEnd = attributes[i * 5 + 4];

      NSString *aName = edenStrFromXML(aLocal);
      if (aPrefix != NULL)
         aName = [NSString stringWithFormat:@"%@:%@", edenStrFromXML(aPrefix), aName];
      NSString *aVal = @"";
      if (aValStart != NULL && aValEnd != NULL && aValEnd >= aValStart) {
         aVal = [[[NSString alloc] initWithBytes:aValStart
                                          length:(NSUInteger)(aValEnd - aValStart)
                                        encoding:NSUTF8StringEncoding] autorelease];
      }
      if (aName != nil)
         [attrDict setObject:(aVal ? aVal : @"") forKey:aName];
   }

   NSString *localStr = edenStrFromXML(localname);
   NSString *qName = (prefix != NULL) ? [NSString stringWithFormat:@"%@:%@", edenStrFromXML(prefix), localStr] : localStr;
   NSString *elemName = processNS ? localStr : qName;
   NSString *nsURI = processNS ? (URI ? edenStrFromXML(URI) : @"") : nil;
   NSString *passedQName = processNS ? qName : nil;

   if ([del respondsToSelector:@selector(parser:didStartElement:namespaceURI:qualifiedName:attributes:)]) {
      [del parser:parser
          didStartElement:elemName
             namespaceURI:nsURI
            qualifiedName:passedQName
               attributes:attrDict];
   }
}

static void edenSAXEndElementNs(void *ctx,
                                const xmlChar *localname,
                                const xmlChar *prefix,
                                const xmlChar *URI) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted)
      return;

   NSXMLParser *parser = pctx->parser;
   id del = [parser delegate];
   BOOL processNS = [parser shouldProcessNamespaces];
   BOOL reportPrefixes = [parser shouldReportNamespacePrefixes];

   NSString *localStr = edenStrFromXML(localname);
   NSString *qName = (prefix != NULL) ? [NSString stringWithFormat:@"%@:%@", edenStrFromXML(prefix), localStr] : localStr;
   NSString *elemName = processNS ? localStr : qName;
   NSString *nsURI = processNS ? (URI ? edenStrFromXML(URI) : @"") : nil;
   NSString *passedQName = processNS ? qName : nil;

   if ([del respondsToSelector:@selector(parser:didEndElement:namespaceURI:qualifiedName:)]) {
      [del parser:parser didEndElement:elemName namespaceURI:nsURI qualifiedName:passedQName];
   }

   if ([pctx->nsPrefixStack count] > 0) {
      NSArray *prefixesHere = [pctx->nsPrefixStack lastObject];
      if (reportPrefixes && [del respondsToSelector:@selector(parser:didEndMappingPrefix:)]) {
         for (NSString *p in [prefixesHere reverseObjectEnumerator]) {
            [del parser:parser didEndMappingPrefix:p];
         }
      }
      [pctx->nsPrefixStack removeLastObject];
   }
}

static void edenSAXCharacters(void *ctx, const xmlChar *ch, int len) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted || ch == NULL || len <= 0)
      return;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parser:foundCharacters:)]) {
      NSString *s = [[NSString alloc] initWithBytes:ch length:(NSUInteger)len encoding:NSUTF8StringEncoding];
      if (s != nil) {
         [del parser:pctx->parser foundCharacters:s];
         [s release];
      }
   }
}

static void edenSAXCDATABlock(void *ctx, const xmlChar *value, int len) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted || value == NULL || len < 0)
      return;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parser:foundCDATA:)]) {
      NSData *d = [NSData dataWithBytes:value length:(NSUInteger)len];
      [del parser:pctx->parser foundCDATA:d];
   } else if ([del respondsToSelector:@selector(parser:foundCharacters:)]) {
      NSString *s = [[NSString alloc] initWithBytes:value length:(NSUInteger)len encoding:NSUTF8StringEncoding];
      if (s != nil) {
         [del parser:pctx->parser foundCharacters:s];
         [s release];
      }
   }
}

static void edenSAXComment(void *ctx, const xmlChar *value) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted || value == NULL)
      return;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parser:foundComment:)]) {
      [del parser:pctx->parser foundComment:edenStrFromXML(value)];
   }
}

static void edenSAXProcessingInstruction(void *ctx, const xmlChar *target, const xmlChar *data) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   if (pctx->aborted)
      return;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parser:foundProcessingInstructionWithTarget:data:)]) {
      [del parser:pctx->parser
          foundProcessingInstructionWithTarget:edenStrFromXML(target)
                                          data:edenStrFromXML(data)];
   }
}

static xmlParserInputPtr edenSAXResolveEntity(void *ctx, const xmlChar *publicId, const xmlChar *systemId) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)ctx;
   (void)publicId;
   if (pctx == NULL || pctx->aborted || ![pctx->parser shouldResolveExternalEntities])
      return NULL;
   id del = [pctx->parser delegate];
   if ([del respondsToSelector:@selector(parser:resolveExternalEntityName:systemID:)]) {
      NSData *resolved = [del parser:pctx->parser
           resolveExternalEntityName:@""
                            systemID:edenStrFromXML(systemId)];
      if (resolved != nil && [resolved length] > 0) {
         xmlParserInputBufferPtr buf = xmlParserInputBufferCreateMem((const char *)[resolved bytes],
                                                                     (int)[resolved length],
                                                                     XML_CHAR_ENCODING_UTF8);
         if (buf != NULL)
            return xmlNewIOInputStream(pctx->ctxt, buf, XML_CHAR_ENCODING_UTF8);
      }
   }
   return NULL;
}

@interface NSXMLParser (EdenPrivate)
- (void)_edenRecordError:(const xmlError *)err;
@end

static void edenSAXStructuredError(void *userData, const xmlError *error) {
   EdenXMLParserCtx *pctx = (EdenXMLParserCtx *)userData;
   if (pctx == NULL || error == NULL)
      return;
   if (error->level < XML_ERR_ERROR)
      return;
   pctx->failed = YES;
   [pctx->parser _edenRecordError:error];
   if (pctx->ctxt != NULL)
      xmlStopParser(pctx->ctxt);
}

@implementation NSXMLParser

- (NSXMLParser *)initWithData:(NSData *)data {
   _data = [data retain];
   _bytes = [data bytes];
   _length = [data length];
   _range = NSMakeRange(0, 0);
   _state = 0;
   return self;
}

- (NSXMLParser *)initWithContentsOfURL:(NSURL *)url {
   NSData *data = [NSData dataWithContentsOfURL:url];
   if (data == nil) {
      [self release];
      return nil;
   }
   return [self initWithData:data];
}

- (NSXMLParser *)initWithContentsofURL:(NSURL *)url {
   return [self initWithContentsOfURL:url];
}

- (void)dealloc {
   [_data release];
   [_parserError release];
   [_systemID release];
   [_publicID release];
   [_entityRefContents release];
   [_elementNameStack release];
   [_currentAttributeName release];
   [_currentAttributes release];
   [super dealloc];
}

- (id)delegate {
   return _delegate;
}

- (BOOL)shouldProcessNamespaces {
   return _shouldProcessNamespaces;
}

- (BOOL)shouldReportNamespacePrefixes {
   return _shouldReportNamespacePrefixes;
}

- (BOOL)shouldResolveExternalEntities {
   return _shouldResolveExternalEntities;
}

- (void)setDelegate:delegate {
   _delegate = delegate;
}

- (void)setShouldProcessNamespaces:(BOOL)flag {
   _shouldProcessNamespaces = flag;
}

- (void)setShouldReportNamespacePrefixes:(BOOL)flag {
   _shouldReportNamespacePrefixes = flag;
}

- (void)setShouldResolveExternalEntities:(BOOL)flag {
   _shouldResolveExternalEntities = flag;
}

- (void)_edenRecordError:(const xmlError *)err {
   if (err == NULL)
      return;
   _lineNumber = err->line;
   _columnNumber = err->int2;
   NSString *msg = err->message ? [NSString stringWithUTF8String:err->message] : @"XML parse error";
   NSError *nsErr = [NSError errorWithDomain:NSXMLParserErrorDomain
                                        code:(err->code != 0 ? err->code : 1)
                                    userInfo:[NSDictionary dictionaryWithObject:msg
                                                                         forKey:NSLocalizedDescriptionKey]];
   [_parserError release];
   _parserError = [nsErr retain];
   if ([_delegate respondsToSelector:@selector(parser:parseErrorOccurred:)])
      [_delegate parser:self parseErrorOccurred:_parserError];
}

- (BOOL)parse {
   [_parserError release];
   _parserError = nil;
   _lineNumber = 0;
   _columnNumber = 0;
   _state = 0; /* 0 = active, 1 = aborted */

   if (_data == nil || [_data length] == 0) {
      _parserError = [[NSError errorWithDomain:NSXMLParserErrorDomain
                                          code:5
                                      userInfo:[NSDictionary dictionaryWithObject:@"Empty XML data"
                                                                           forKey:NSLocalizedDescriptionKey]] retain];
      if ([_delegate respondsToSelector:@selector(parser:parseErrorOccurred:)])
         [_delegate parser:self parseErrorOccurred:_parserError];
      return NO;
   }

   xmlSAXHandler sax;
   memset(&sax, 0, sizeof(sax));
   sax.initialized = XML_SAX2_MAGIC;
   sax.startDocument = edenSAXStartDocument;
   sax.endDocument = edenSAXEndDocument;
   sax.startElementNs = edenSAXStartElementNs;
   sax.endElementNs = edenSAXEndElementNs;
   sax.characters = edenSAXCharacters;
   sax.cdataBlock = edenSAXCDATABlock;
   sax.comment = edenSAXComment;
   sax.processingInstruction = edenSAXProcessingInstruction;
   sax.resolveEntity = edenSAXResolveEntity;
   sax.serror = edenSAXStructuredError;

   EdenXMLParserCtx pctx;
   memset(&pctx, 0, sizeof(pctx));
   pctx.parser = self;
   pctx.nsPrefixStack = [[NSMutableArray alloc] init];

   xmlParserCtxtPtr ctxt = xmlCreatePushParserCtxt(&sax, &pctx, NULL, 0, NULL);
   if (ctxt == NULL) {
      [pctx.nsPrefixStack release];
      return NO;
   }
   pctx.ctxt = ctxt;

   /* Security default: XML_PARSE_NONET always enabled; no external entity loading unless opted in. */
   int xmlOpts = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
   if (_shouldResolveExternalEntities)
      xmlOpts |= XML_PARSE_NOENT;
   xmlCtxtUseOptions(ctxt, xmlOpts);

   /* Store active context pointer in _currentAttributeName? No, keep local and check _state. */
   const char *bytes = (const char *)[_data bytes];
   NSUInteger total = [_data length];
   NSUInteger offset = 0;
   const NSUInteger chunkSize = 4096;

   while (offset < total && !pctx.failed && _state == 0) {
      NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
      NSUInteger remaining = total - offset;
      int len = (int)(remaining < chunkSize ? remaining : chunkSize);
      int rc = xmlParseChunk(ctxt, bytes + offset, len, 0);
      offset += (NSUInteger)len;
      if (_state != 0) {
         pctx.aborted = YES;
         xmlStopParser(ctxt);
      }
      if (rc != 0 && !pctx.failed && !pctx.aborted) {
         pctx.failed = YES;
         const xmlError *lastErr = xmlCtxtGetLastError(ctxt);
         if (lastErr != NULL)
            [self _edenRecordError:lastErr];
      }
      [pool release];
   }

   if (!pctx.failed && !pctx.aborted && _state == 0) {
      int rc = xmlParseChunk(ctxt, "", 0, 1);
      if (rc != 0 && !pctx.failed) {
         pctx.failed = YES;
         const xmlError *lastErr = xmlCtxtGetLastError(ctxt);
         if (lastErr != NULL)
            [self _edenRecordError:lastErr];
      }
   }

   if (ctxt->input != NULL && _lineNumber == 0) {
      _lineNumber = ctxt->input->line;
      _columnNumber = ctxt->input->col;
   }

   BOOL ok = (!pctx.failed && !pctx.aborted && _state == 0 && _parserError == nil);
   xmlFreeParserCtxt(ctxt);
   [pctx.nsPrefixStack release];
   return ok;
}

- (void)abortParsing {
   _state = 1;
}

- (NSError *)parserError {
   return _parserError;
}

- (NSString *)systemID {
   return _systemID;
}

- (NSString *)publicID {
   return _publicID;
}

- (NSInteger)columnNumber {
   return _columnNumber;
}

- (NSInteger)lineNumber {
   return _lineNumber;
}

@end
