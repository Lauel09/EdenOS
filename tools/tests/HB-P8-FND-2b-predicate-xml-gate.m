// SPDX-License-Identifier: MPL-2.0
// HB-P8-FND-2b-predicate-xml-gate.m
// Host-clean differential parity probe for P8-FND-2b:
//   - NSPredicate / NSExpression NSSecureCoding + allowEvaluation + ICU [c]/[d]/[cd] + SUBQUERY
//   - libxml2-backed NSXMLDocument / NSXMLElement / NSXMLNode / NSXMLParser + XPath + XML_PARSE_NONET

#import <Foundation/Foundation.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *key, const char *val, int pass) {
    g_checks++;
    if (!pass) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, val);
}

static void emit_bool(const char *key, BOOL actual, BOOL expected) {
    emit_check(key, actual ? "1" : "0", actual == expected);
}

static void emit_int(const char *key, long long actual, long long expected) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%lld", actual);
    emit_check(key, buf, actual == expected);
}

static void emit_str(const char *key, NSString *actual, NSString *expected) {
    const char *s = actual ? [actual UTF8String] : "(null)";
    BOOL ok = (actual == nil && expected == nil) || (actual != nil && expected != nil && [actual isEqualToString:expected]);
    emit_check(key, s, ok);
}

@interface ProbeXMLDelegate : NSObject <NSXMLParserDelegate>
@property (nonatomic, assign) BOOL startedDoc;
@property (nonatomic, assign) BOOL endedDoc;
@property (nonatomic, assign) BOOL sawParseError;
@property (nonatomic, strong) NSMutableArray<NSString *> *events;
@property (nonatomic, strong) NSMutableString *cdataText;
@property (nonatomic, strong) NSMutableString *charText;
@end

@implementation ProbeXMLDelegate

- (instancetype)init {
    self = [super init];
    if (self) {
        _events = [NSMutableArray array];
        _cdataText = [NSMutableString string];
        _charText = [NSMutableString string];
    }
    return self;
}

- (void)parserDidStartDocument:(NSXMLParser *)parser {
    (void)parser;
    self.startedDoc = YES;
}

- (void)parserDidEndDocument:(NSXMLParser *)parser {
    (void)parser;
    self.endedDoc = YES;
}

- (void)parser:(NSXMLParser *)parser didStartMappingPrefix:(NSString *)prefix toURI:(NSString *)namespaceURI {
    (void)parser;
    [self.events addObject:[NSString stringWithFormat:@"ns+%@=%@", prefix ?: @"", namespaceURI ?: @""]];
}

- (void)parser:(NSXMLParser *)parser didEndMappingPrefix:(NSString *)prefix {
    (void)parser;
    [self.events addObject:[NSString stringWithFormat:@"ns-%@", prefix ?: @""]];
}

- (void)parser:(NSXMLParser *)parser
    didStartElement:(NSString *)elementName
       namespaceURI:(NSString *)namespaceURI
      qualifiedName:(NSString *)qName
         attributes:(NSDictionary<NSString *, NSString *> *)attributeDict {
    (void)parser;
    NSString *idVal = attributeDict[@"id"] ?: @"";
    [self.events addObject:[NSString stringWithFormat:@"<%@|%@|%@|id=%@>",
                            elementName ?: @"",
                            namespaceURI ?: @"",
                            qName ?: @"",
                            idVal]];
}

- (void)parser:(NSXMLParser *)parser
    didEndElement:(NSString *)elementName
     namespaceURI:(NSString *)namespaceURI
    qualifiedName:(NSString *)qName {
    (void)parser;
    [self.events addObject:[NSString stringWithFormat:@"</%@|%@|%@>",
                            elementName ?: @"",
                            namespaceURI ?: @"",
                            qName ?: @""]];
}

- (void)parser:(NSXMLParser *)parser foundCharacters:(NSString *)string {
    (void)parser;
    if (string) {
        [self.charText appendString:string];
    }
}

- (void)parser:(NSXMLParser *)parser foundCDATA:(NSData *)CDATABlock {
    (void)parser;
    if (CDATABlock) {
        NSString *s = [[NSString alloc] initWithData:CDATABlock encoding:NSUTF8StringEncoding];
        if (s) {
            [self.cdataText appendString:s];
        }
    }
}

- (void)parser:(NSXMLParser *)parser parseErrorOccurred:(NSError *)parseError {
    (void)parser;
    if (parseError) {
        self.sawParseError = YES;
    }
}

@end

static void test_predicate_secure_coding_and_icu(void) {
    emit_bool("pred_supports_secure_coding",
              [NSPredicate supportsSecureCoding] &&
              [NSCompoundPredicate supportsSecureCoding] &&
              [NSComparisonPredicate supportsSecureCoding] &&
              [NSExpression supportsSecureCoding],
              YES);

    // 1. Secure coding round-trip: compound + comparison + keypath + constant
    NSPredicate *orig = [NSPredicate predicateWithFormat:@"name ==[cd] %@ AND score >= %d", @"cafe", 10];
    NSError *err = nil;
    NSData *data = [NSKeyedArchiver archivedDataWithRootObject:orig requiringSecureCoding:YES error:&err];
    emit_bool("pred_archive_ok", data != nil && [data length] > 0 && err == nil, YES);

    err = nil;
    NSPredicate *decoded = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSPredicate class] fromData:data error:&err];
    emit_bool("pred_unarchive_ok", decoded != nil && err == nil, YES);
    [decoded allowEvaluation];

    NSDictionary *matchObj = @{@"name": @"Caf\u00e9", @"score": @15};
    NSDictionary *missObj = @{@"name": @"Caf\u00e9", @"score": @5};
    emit_bool("pred_roundtrip_match", [decoded evaluateWithObject:matchObj], YES);
    emit_bool("pred_roundtrip_miss", [decoded evaluateWithObject:missObj], NO);

    // 2. Boolean predicate secure coding round-trip
    NSPredicate *boolTrue = [NSPredicate predicateWithValue:YES];
    NSData *boolData = [NSKeyedArchiver archivedDataWithRootObject:boolTrue requiringSecureCoding:YES error:&err];
    NSPredicate *boolDecoded = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSPredicate class] fromData:boolData error:&err];
    [boolDecoded allowEvaluation];
    emit_bool("pred_bool_roundtrip", boolDecoded != nil && [boolDecoded evaluateWithObject:@{}], YES);

    // 3. ICU Unicode [c], [d], [cd] string operators
    NSString *cafe = @"Caf\u00e9";
    emit_bool("icu_eq_exact_diff", [[NSPredicate predicateWithFormat:@"SELF == 'cafe'"] evaluateWithObject:cafe], NO);
    emit_bool("icu_eq_c_upper", [[NSPredicate predicateWithFormat:@"SELF ==[c] 'CAF\u00c9'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_eq_d_diacritic", [[NSPredicate predicateWithFormat:@"SELF ==[d] 'Cafe'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_eq_cd_both", [[NSPredicate predicateWithFormat:@"SELF ==[cd] 'cafe'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_ne_cd_both", [[NSPredicate predicateWithFormat:@"SELF !=[cd] 'cafe'"] evaluateWithObject:cafe], NO);
    emit_bool("icu_contains_cd", [[NSPredicate predicateWithFormat:@"SELF CONTAINS[cd] 'afe'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_beginswith_cd", [[NSPredicate predicateWithFormat:@"SELF BEGINSWITH[cd] 'caf'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_endswith_cd", [[NSPredicate predicateWithFormat:@"SELF ENDSWITH[cd] 'fe'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_like_cd", [[NSPredicate predicateWithFormat:@"SELF LIKE[cd] 'c*fe'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_matches_cd", [[NSPredicate predicateWithFormat:@"SELF MATCHES[cd] 'c.f.'"] evaluateWithObject:cafe], YES);
    emit_bool("icu_nonascii_case", [[NSPredicate predicateWithFormat:@"SELF ==[c] '\u00fcber'"] evaluateWithObject:@"\u00dcBER"], YES);

    // 4. Compound (AND) & SUBQUERY evaluation + NSSecureCoding round-trip
    NSPredicate *subq = [NSPredicate predicateWithFormat:
        @"SUBQUERY(items, $x, $x.price > 50 AND $x.tag ==[cd] 'pro').@count > 0"];
    NSDictionary *cartHit = @{@"items": @[
        @{@"price": @20, @"tag": @"basic"},
        @{@"price": @80, @"tag": @"Pr\u00f6"}
    ]};
    NSDictionary *cartMiss = @{@"items": @[
        @{@"price": @20, @"tag": @"pro"},
        @{@"price": @90, @"tag": @"basic"}
    ]};
    emit_bool("pred_subquery_hit", [subq evaluateWithObject:cartHit], YES);
    emit_bool("pred_subquery_miss", [subq evaluateWithObject:cartMiss], NO);

    err = nil;
    NSData *subqData = [NSKeyedArchiver archivedDataWithRootObject:subq requiringSecureCoding:YES error:&err];
    NSPredicate *subqDecoded = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSPredicate class] fromData:subqData error:&err];
    [subqDecoded allowEvaluation];
    emit_bool("pred_subquery_roundtrip",
              subqDecoded != nil && [subqDecoded evaluateWithObject:cartHit] && ![subqDecoded evaluateWithObject:cartMiss],
              YES);

    // 5. NSExpression secure coding round-trip (variable)
    NSExpression *varExpr = [NSExpression expressionForVariable:@"threshold"];
    NSData *varData = [NSKeyedArchiver archivedDataWithRootObject:varExpr requiringSecureCoding:YES error:&err];
    NSExpression *varDecoded = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSExpression class] fromData:varData error:&err];
    [varDecoded allowEvaluation];
    id varVal = [varDecoded expressionValueWithObject:nil context:[@{@"threshold": @42} mutableCopy]];
    emit_int("expr_var_roundtrip", [varVal longLongValue], 42);
}

static void test_xml_document_xpath_and_nonet(void) {
    NSString *xmlStr =
        @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<catalog xmlns:bk=\"urn:eden:books\">"
         "<book id=\"1\"><title>Systems</title></book>"
         "<book id=\"2\"><title>Design</title><note><![CDATA[a < b & c]]></note></book>"
         "</catalog>";

    NSError *err = nil;
    NSXMLDocument *doc = [[NSXMLDocument alloc] initWithXMLString:xmlStr options:NSXMLNodeOptionsNone error:&err];
    emit_bool("xmldoc_parse_ok", doc != nil && err == nil, YES);
    emit_str("xmldoc_root_name", [[doc rootElement] name], @"catalog");

    // Round-trip via XMLDataWithOptions:
    NSData *rtData = [doc XMLDataWithOptions:NSXMLNodeOptionsNone];
    err = nil;
    NSXMLDocument *doc2 = [[NSXMLDocument alloc] initWithData:rtData options:NSXMLNodeOptionsNone error:&err];
    emit_bool("xmldoc_roundtrip_ok", doc2 != nil && err == nil, YES);
    emit_str("xmldoc_roundtrip_root", [[doc2 rootElement] name], @"catalog");

    // XPath queries
    err = nil;
    NSArray<NSXMLNode *> *titles = [doc2 nodesForXPath:@"//book[@id='2']/title" error:&err];
    emit_int("xpath_book2_count", (long long)[titles count], 1);
    emit_str("xpath_book2_title", [titles count] > 0 ? [titles[0] stringValue] : nil, @"Design");

    err = nil;
    NSArray<NSXMLNode *> *noteNodes = [doc2 nodesForXPath:@"//book[@id='2']/note" error:&err];
    emit_str("xpath_cdata_value", [noteNodes count] > 0 ? [noteNodes[0] stringValue] : nil, @"a < b & c");

    err = nil;
    NSArray<NSXMLNode *> *allBooks = [doc2 nodesForXPath:@"//book" error:&err];
    emit_int("xpath_count_books", (long long)[allBooks count], 2);

    // Invalid XPath produces error
    err = nil;
    NSArray<NSXMLNode *> *badXPath = [doc2 nodesForXPath:@"//book[[[" error:&err];
    emit_bool("xpath_invalid_error", badXPath == nil && err != nil, YES);

    // XML_PARSE_NONET external entity blocking (network URI under default options)
    NSString *netScheme = @"http";
    NSString *xxeNet = [NSString stringWithFormat:
        @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<!DOCTYPE foo [<!ENTITY ext SYSTEM \"%@://127.0.0.1:1/xxe\">]>"
         "<foo>&ext;</foo>", netScheme];
    err = nil;
    NSXMLDocument *xxeDoc = [[NSXMLDocument alloc] initWithXMLString:xxeNet options:NSXMLNodeOptionsNone error:&err];
    NSString *xxeVal = xxeDoc ? [[xxeDoc rootElement] stringValue] : @"";
    emit_bool("xml_nonet_blocks_http", [xxeVal length] == 0, YES);

    // External entity blocking (local file under NSXMLNodeLoadExternalEntitiesNever)
    NSString *fileScheme = @"file";
    NSString *xxeFile = [NSString stringWithFormat:
        @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<!DOCTYPE foo [<!ENTITY secret SYSTEM \"%@:///etc/hosts\">]>"
         "<foo>&secret;</foo>", fileScheme];
    err = nil;
    NSXMLDocument *xxeFileDoc = [[NSXMLDocument alloc] initWithXMLString:xxeFile
                                                                 options:NSXMLNodeLoadExternalEntitiesNever
                                                                   error:&err];
    NSString *xxeFileVal = xxeFileDoc ? [[xxeFileDoc rootElement] stringValue] : @"";
    BOOL leakedLocalhost = [xxeFileVal rangeOfString:@"localhost"].location != NSNotFound;
    emit_bool("xml_never_blocks_file", !leakedLocalhost, YES);
}

static void test_xml_parser_sax(void) {
    NSString *saxXML =
        @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<bk:shelf xmlns:bk=\"urn:eden:books\">"
         "<bk:item id=\"7\">Hello<![CDATA[<raw>&1]]></bk:item>"
         "</bk:shelf>";
    NSData *saxData = [saxXML dataUsingEncoding:NSUTF8StringEncoding];

    NSXMLParser *parser = [[NSXMLParser alloc] initWithData:saxData];
    ProbeXMLDelegate *del = [[ProbeXMLDelegate alloc] init];
    [parser setDelegate:del];
    [parser setShouldProcessNamespaces:YES];
    [parser setShouldReportNamespacePrefixes:YES];
    BOOL ok = [parser parse];

    emit_bool("xmlparser_valid_ok", ok && del.startedDoc && del.endedDoc && !del.sawParseError, YES);
    emit_str("xmlparser_events",
             [del.events componentsJoinedByString:@","],
             @"ns+bk=urn:eden:books,"
              "<shelf|urn:eden:books|bk:shelf|id=>,"
              "<item|urn:eden:books|bk:item|id=7>,"
              "</item|urn:eden:books|bk:item>,"
              "</shelf|urn:eden:books|bk:shelf>,"
              "ns-bk");
    emit_str("xmlparser_chars", del.charText, @"Hello");
    emit_str("xmlparser_cdata", del.cdataText, @"<raw>&1");

    // Malformed XML error + line/column reporting
    NSString *badXML = @"<root>\n  <unclosed></root>";
    NSXMLParser *badParser = [[NSXMLParser alloc] initWithData:[badXML dataUsingEncoding:NSUTF8StringEncoding]];
    ProbeXMLDelegate *badDel = [[ProbeXMLDelegate alloc] init];
    [badParser setDelegate:badDel];
    BOOL badOK = [badParser parse];
    emit_bool("xmlparser_malformed_fails",
              !badOK && badDel.sawParseError && [badParser parserError] != nil,
              YES);
    emit_bool("xmlparser_error_pos",
              [badParser lineNumber] >= 2 && [badParser columnNumber] > 0,
              YES);
}

int main(void) {
    @autoreleasepool {
        test_predicate_secure_coding_and_icu();
        test_xml_document_xpath_and_nonet();
        test_xml_parser_sax();
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-P8-FND-2B-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
