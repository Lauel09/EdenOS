// SPDX-License-Identifier: MPL-2.0
// F47 differential probe: NSAppleEventDescriptor full public API behaviour.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdarg.h>

static NSString *norm(NSString *s) {
    NSMutableString *m = [s mutableCopy];
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"0x[0-9a-f]+" options:0 error:NULL];
    [re replaceMatchesInString:m options:0 range:NSMakeRange(0, [m length]) withTemplate:@"0xADDR"];
    return m;
}

static void out(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSString *s = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    printf("%s\n", [norm(s) UTF8String]);
    fflush(stdout);
}

static void tryOut(NSString *tag, void (^b)(void)) {
    @try {
        b();
    } @catch (NSException *e) {
        out(@"%@ EXC %@: %@", tag, [e name], [e reason]);
    }
}

static NSString *code4(OSType c) {
    unsigned char b[4] = {(unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c};
    BOOL printable = YES;
    for (int i = 0; i < 4; i++) if (b[i] < 32 || b[i] > 126) printable = NO;
    if (printable)
        return [NSString stringWithFormat:@"'%c%c%c%c'", b[0], b[1], b[2], b[3]];
    return [NSString stringWithFormat:@"code:%u", (unsigned)c];
}

static NSString *hex(NSData *d) {
    const unsigned char *p = [d bytes];
    NSMutableString *s = [NSMutableString string];
    for (NSUInteger i = 0; i < [d length]; i++)
        [s appendFormat:@"%02x", p[i]];
    return s;
}

static BOOL structural(DescType t) {
    return t == 'list' || t == 'reco' || t == 'aevt' || t == 'psn ' || t == 'obj ';
}

static void dump(NSString *tag, NSAppleEventDescriptor *d) {
    if (d == nil) {
        out(@"%@ nil", tag);
        return;
    }
    DescType t = [d descriptorType];
    NSData *data = [d data];
    if (structural(t))
        out(@"%@ type=%@ nitems=%ld data=<structural> desc=%@", tag, code4(t), (long)[d numberOfItems], d);
    else
        out(@"%@ type=%@ nitems=%ld datalen=%lu data=%@ desc=%@", tag, code4(t), (long)[d numberOfItems],
            (unsigned long)[data length], hex(data), d);
    out(@"%@ str=%@ int=%d bool=%d dbl=%.17g date=%@ url=%@", tag,
        [d stringValue], (int)[d int32Value], (int)[d booleanValue], [d doubleValue],
        [d dateValue] ? [NSString stringWithFormat:@"%.3f", [[d dateValue] timeIntervalSinceReferenceDate]] : @"(null)",
        [d fileURLValue]);
    out(@"%@ evclass=%@ evid=%@ retid=%d transid=%u isrec=%d enum=%@ typec=%@ ae=%d", tag, code4([d eventClass]),
        code4([d eventID]), (int)[d returnID], (unsigned)[d transactionID],
        (int)[d isRecordDescriptor], structural(t) ? @"-" : code4([d enumCodeValue]),
        structural(t) ? @"-" : code4([d typeCodeValue]),
        [d aeDesc] != NULL ? (int)[d aeDesc]->descriptorType : -1);
}

static NSString *q(NSString *s) {
    return s ? s : @"(null)";
}

static void dumpCoerce(NSString *tag, NSAppleEventDescriptor *d) {
    if (d == nil) {
        out(@"%@ -> nil", tag);
        return;
    }
    out(@"%@ -> type=%@ data=%@ str=%@ int=%d bool=%d dbl=%.17g date=%@ url=%@", tag,
        code4([d descriptorType]), hex([d data]), q([d stringValue]), (int)[d int32Value],
        (int)[d booleanValue], [d doubleValue],
        [d dateValue] ? [NSString stringWithFormat:@"%.3f", [[d dateValue] timeIntervalSinceReferenceDate]] : @"(null)",
        [d fileURLValue]);
}

static NSString *typesOf(NSAppleEventDescriptor *d, NSInteger n) {
    NSMutableString *s = [NSMutableString string];
    for (NSInteger i = 1; i <= n; i++)
        [s appendFormat:@"%ld:%@ ", (long)i, code4([[d descriptorAtIndex:i] descriptorType])];
    return s;
}

int main(void) {
    @autoreleasepool {
        dump(@"null", [NSAppleEventDescriptor nullDescriptor]);
        dump(@"str", [NSAppleEventDescriptor descriptorWithString:@"hello"]);
        dump(@"str-empty", [NSAppleEventDescriptor descriptorWithString:@""]);
        dump(@"str-unicode", [NSAppleEventDescriptor descriptorWithString:@"h\u00e9\u4e16"]);
        dump(@"str-42", [NSAppleEventDescriptor descriptorWithString:@"42"]);
        dump(@"int32", [NSAppleEventDescriptor descriptorWithInt32:42]);
        dump(@"int32-neg", [NSAppleEventDescriptor descriptorWithInt32:-7]);
        dump(@"bool-yes", [NSAppleEventDescriptor descriptorWithBoolean:YES]);
        dump(@"bool-no", [NSAppleEventDescriptor descriptorWithBoolean:NO]);
        dump(@"enum", [NSAppleEventDescriptor descriptorWithEnumCode:'abcd']);
        dump(@"type", [NSAppleEventDescriptor descriptorWithTypeCode:'wxyz']);
        dump(@"double", [NSAppleEventDescriptor descriptorWithDouble:1.5]);
        dump(@"double-42", [NSAppleEventDescriptor descriptorWithDouble:42.0]);
        dump(@"double-tenth", [NSAppleEventDescriptor descriptorWithDouble:0.1]);
        dump(@"double-15", [NSAppleEventDescriptor descriptorWithDouble:2.5]);
        dump(@"double-neg15", [NSAppleEventDescriptor descriptorWithDouble:-1.5]);
        NSDate *fixed = [NSDate dateWithTimeIntervalSinceReferenceDate:700000000.0];
        dump(@"date", [NSAppleEventDescriptor descriptorWithDate:fixed]);
        dump(@"date-epoch", [NSAppleEventDescriptor descriptorWithDate:[NSDate dateWithTimeIntervalSinceReferenceDate:0]]);
        dump(@"date-neg", [NSAppleEventDescriptor descriptorWithDate:[NSDate dateWithTimeIntervalSinceReferenceDate:-1000]]);
        dump(@"url", [NSAppleEventDescriptor descriptorWithFileURL:[NSURL fileURLWithPath:@"/tmp/f47.txt"]]);
        dump(@"url-space", [NSAppleEventDescriptor descriptorWithFileURL:[NSURL fileURLWithPath:@"/tmp/a b%c.txt"]]);
        dump(@"data", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"abc" length:3]]);
        dump(@"data-empty", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:nil]);
        dump(@"data-empty2", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData data]]);
        dump(@"bytes", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' bytes:"xy" length:2]);
        dump(@"bytes-null", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' bytes:NULL length:0]);
        dump(@"utf8", [NSAppleEventDescriptor descriptorWithDescriptorType:'utf8' data:[@"caf\u00e9" dataUsingEncoding:NSUTF8StringEncoding]]);
        dump(@"cstr", [NSAppleEventDescriptor descriptorWithDescriptorType:'cstr' data:[NSData dataWithBytes:"abc\0" length:4]]);
        dump(@"utf16bom", [NSAppleEventDescriptor descriptorWithDescriptorType:'utxt' data:[NSData dataWithBytes:"\xfe\xff\x00h\x00i" length:6]]);
        dump(@"int16", [NSAppleEventDescriptor descriptorWithDescriptorType:'shor' data:[NSData dataWithBytes:"\x05\x00" length:2]]);
        dump(@"int64", [NSAppleEventDescriptor descriptorWithDescriptorType:'comp' data:[NSData dataWithBytes:"\x07\x00\x00\x00\x00\x00\x00\x00" length:8]]);
        dump(@"long-0", [NSAppleEventDescriptor descriptorWithInt32:0]);
        dump(@"long-1", [NSAppleEventDescriptor descriptorWithInt32:1]);
        dump(@"long-2", [NSAppleEventDescriptor descriptorWithInt32:2]);
        dump(@"long-neg1", [NSAppleEventDescriptor descriptorWithInt32:-1]);
        dump(@"long-256", [NSAppleEventDescriptor descriptorWithDescriptorType:'long' data:[NSData dataWithBytes:"\x00\x01\x00\x00" length:4]]);
        {
            const unsigned char utxtTrue[] = {0x74, 0, 0x72, 0, 0x75, 0, 0x65, 0};
            dump(@"utxt-true", [NSAppleEventDescriptor descriptorWithDescriptorType:'utxt' data:[NSData dataWithBytes:utxtTrue length:8]]);
        }
        dump(@"enum-true", [NSAppleEventDescriptor descriptorWithDescriptorType:'enum' data:[NSData dataWithBytes:"eurt" length:4]]);
        dump(@"TEXT-YES", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"YES" length:3]]);
        dump(@"cstr-yes", [NSAppleEventDescriptor descriptorWithDescriptorType:'cstr' data:[NSData dataWithBytes:"yes\0" length:4]]);
        dump(@"utf8-true", [NSAppleEventDescriptor descriptorWithDescriptorType:'utf8' data:[NSData dataWithBytes:"true" length:4]]);
        dump(@"TEXT-yes", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"yes" length:3]]);
        dump(@"TEXT-1.5", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"1.5" length:3]]);
        dump(@"unknown-type", [NSAppleEventDescriptor descriptorWithDescriptorType:'zzzz' data:[NSData dataWithBytes:"qq" length:2]]);
        dump(@"psn-known", [NSAppleEventDescriptor descriptorWithDescriptorType:'psn ' data:[NSData dataWithBytes:"\x01\x02\x03\x04\x05\x06\x07\x08" length:8]]);
        dump(@"obj-known", [NSAppleEventDescriptor descriptorWithDescriptorType:'obj ' data:[NSData dataWithBytes:"\x01\x02" length:2]]);
        dump(@"TEXT-42", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"42" length:2]]);
        dump(@"TEXT-true", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"true" length:4]]);
        dump(@"TEXT-false", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"false" length:5]]);
        dump(@"TEXT-one", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"1" length:1]]);
        dump(@"TEXT-TRUE", [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"TRUE" length:4]]);

        dump(@"procpid", [NSAppleEventDescriptor descriptorWithProcessIdentifier:42]);
        dump(@"bundleid", [NSAppleEventDescriptor descriptorWithBundleIdentifier:@"com.example.app"]);
        dump(@"appurl", [NSAppleEventDescriptor descriptorWithApplicationURL:[NSURL fileURLWithPath:@"/Applications/X.app"]]);
        dump(@"curproc", [NSAppleEventDescriptor currentProcessDescriptor]);

        NSAppleEventDescriptor *init1 = [[NSAppleEventDescriptor alloc] initWithDescriptorType:'TEXT' bytes:"a\0b" length:3];
        dump(@"init-bytes", init1);
        NSAppleEventDescriptor *init2 = [[NSAppleEventDescriptor alloc] initWithDescriptorType:'TEXT' data:nil];
        dump(@"init-data-nil", init2);
        NSAppleEventDescriptor *init3 = [[NSAppleEventDescriptor alloc] initWithDescriptorType:'utf8' data:[@"hi" dataUsingEncoding:NSUTF8StringEncoding]];
        dump(@"init-data", init3);

        NSAppleEventDescriptor *list = [NSAppleEventDescriptor listDescriptor];
        dump(@"list0", list);
        [list insertDescriptor:[NSAppleEventDescriptor descriptorWithInt32:1] atIndex:1];
        [list insertDescriptor:[NSAppleEventDescriptor descriptorWithInt32:2] atIndex:2];
        dump(@"list2", list);
        out(@"list kw1=%@ kw2=%@ idx0=%@ idx3=%@", code4([list keywordForDescriptorAtIndex:1]),
            code4([list keywordForDescriptorAtIndex:2]), [list descriptorAtIndex:0], [list descriptorAtIndex:3]);
        tryOut(@"list-kw0", ^{ out(@"list kw0=%@", code4([list keywordForDescriptorAtIndex:0])); });
        tryOut(@"list-idx-neg", ^{ out(@"list idx-1=%@", [list descriptorAtIndex:-1]); });
        tryOut(@"list-idx-oob", ^{ out(@"list idx3=%@", [list descriptorAtIndex:3]); });
        tryOut(@"list-setdesc", ^{ [list setDescriptor:[NSAppleEventDescriptor descriptorWithInt32:5] forKeyword:'abcd']; });
        tryOut(@"list-getkw", ^{ out(@"list getkw=%@", [list descriptorForKeyword:'abcd']); });
        tryOut(@"list-removekw", ^{ [list removeDescriptorWithKeyword:'abcd']; });
        NSAppleEventDescriptor *listCopy = [list copy];
        dump(@"list-copy", listCopy);
        [listCopy insertDescriptor:[NSAppleEventDescriptor descriptorWithInt32:3] atIndex:3];
        dump(@"list-copy-after", listCopy);
        dump(@"list-orig-after", list);

        int seq[] = {0, 1, 2, 3};
        for (int i = 0; i < 4; i++) {
            NSAppleEventDescriptor *l = [NSAppleEventDescriptor listDescriptor];
            [l insertDescriptor:[NSAppleEventDescriptor descriptorWithInt32:10] atIndex:1];
            [l insertDescriptor:[NSAppleEventDescriptor descriptorWithInt32:20] atIndex:2];
            @try {
                [l insertDescriptor:[NSAppleEventDescriptor descriptorWithInt32:99] atIndex:seq[i]];
                out(@"list-insert %d ok nitems=%ld %@", seq[i], (long)[l numberOfItems], typesOf(l, [l numberOfItems]));
            } @catch (NSException *e) {
                out(@"list-insert %d EXC %@", seq[i], [e name]);
            }
            @try {
                [l removeDescriptorAtIndex:seq[i]];
                out(@"list-remove %d ok nitems=%ld %@", seq[i], (long)[l numberOfItems], typesOf(l, [l numberOfItems]));
            } @catch (NSException *e) {
                out(@"list-remove %d EXC %@", seq[i], [e name]);
            }
        }

        NSAppleEventDescriptor *rec = [NSAppleEventDescriptor recordDescriptor];
        dump(@"rec0", rec);
        [rec setDescriptor:[NSAppleEventDescriptor descriptorWithString:@"v"] forKeyword:'abcd'];
        [rec setDescriptor:[NSAppleEventDescriptor descriptorWithString:@"v2"] forKeyword:'abcd'];
        dump(@"rec1", rec);
        out(@"rec get=%@ kw=%@ missing=%@", [[rec descriptorForKeyword:'abcd'] stringValue],
            code4([rec keywordForDescriptorAtIndex:1]), [rec descriptorForKeyword:'zzzz']);
        [rec removeDescriptorWithKeyword:'abcd'];
        [rec removeDescriptorWithKeyword:'abcd'];
        dump(@"rec2", rec);
        [rec setDescriptor:[NSAppleEventDescriptor descriptorWithString:@"k"] forKeyword:'wxyz'];
        [rec setDescriptor:[NSAppleEventDescriptor descriptorWithString:@"first"] forKeyword:'aaaa'];
        out(@"rec order1=%@ order2=%@", code4([rec keywordForDescriptorAtIndex:1]), code4([rec keywordForDescriptorAtIndex:2]));
        out(@"rec idx1=%@ idx3=%@", [rec descriptorAtIndex:1], [rec descriptorAtIndex:3]);
        out(@"rec kw0=%@ kw3=%@ kw4=%@", code4([rec keywordForDescriptorAtIndex:0]),
            code4([rec keywordForDescriptorAtIndex:3]), code4([rec keywordForDescriptorAtIndex:4]));

        NSAppleEventDescriptor *ev = [NSAppleEventDescriptor appleEventWithEventClass:'aevt'
            eventID:'odoc' targetDescriptor:[NSAppleEventDescriptor currentProcessDescriptor]
            returnID:1 transactionID:2];
        dump(@"event", ev);
        out(@"event addr type=%@", code4([[ev attributeDescriptorForKeyword:'addr'] descriptorType]));
        out(@"event miss attr=%@ miss param=%@", [ev attributeDescriptorForKeyword:'zzzz'], [ev paramDescriptorForKeyword:'zzzz']);
        [ev setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:@"param"] forKeyword:'----'];
        out(@"event param=%@", [[ev paramDescriptorForKeyword:'----'] stringValue]);
        out(@"event nitems-after-param=%ld idx1=%@", (long)[ev numberOfItems], [ev descriptorAtIndex:1]);
        [ev removeParamDescriptorWithKeyword:'----'];
        out(@"event param-after=%@", [ev paramDescriptorForKeyword:'----']);
        [ev setAttributeDescriptor:[NSAppleEventDescriptor descriptorWithInt32:7] forKeyword:'abcd'];
        out(@"event attr set=%@ paramget=%@", [[ev attributeDescriptorForKeyword:'abcd'] stringValue],
            [ev paramDescriptorForKeyword:'abcd']);
        out(@"event retid/transid %d/%u", (int)[ev returnID], (unsigned)[ev transactionID]);
        out(@"event on record evclass=%@ evid=%@ retid=%d transid=%u", code4([rec eventClass]), code4([rec eventID]),
            (int)[rec returnID], (unsigned)[rec transactionID]);
        out(@"list on event nitems=%ld", (long)[ev numberOfItems]);
        tryOut(@"event-param-on-record", ^{ [rec setParamDescriptor:[NSAppleEventDescriptor descriptorWithInt32:1] forKeyword:'p111']; out(@"rec param=%@", [rec paramDescriptorForKeyword:'p111']); });
        tryOut(@"event-attr-on-list", ^{ [list setAttributeDescriptor:[NSAppleEventDescriptor descriptorWithInt32:1] forKeyword:'a111']; out(@"list attr=%@", [list attributeDescriptorForKeyword:'a111']); });

        NSAppleEventDescriptor *evEmpty = [NSAppleEventDescriptor appleEventWithEventClass:'abcd'
            eventID:'efgh' targetDescriptor:nil returnID:5 transactionID:0];
        dump(@"event-nil-target", evEmpty);
        dump(@"event attr addr nil-target", [evEmpty attributeDescriptorForKeyword:'addr']);
        out(@"event evclass attr=%@ evid attr=%@", [evEmpty attributeDescriptorForKeyword:'evcl'], [evEmpty attributeDescriptorForKeyword:'evid']);

        NSAppleEventDescriptor *rec3 = [NSAppleEventDescriptor recordDescriptor];
        [rec3 setDescriptor:[NSAppleEventDescriptor descriptorWithString:@"kk"] forKeyword:'kkkk'];
        [rec3 setAttributeDescriptor:[NSAppleEventDescriptor descriptorWithString:@"at"] forKeyword:'attt'];
        out(@"rec3 attr=%@ key=%@ param=%@", [rec3 attributeDescriptorForKeyword:'attt'],
            [rec3 descriptorForKeyword:'attt'], [rec3 paramDescriptorForKeyword:'attt']);
        [rec3 setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:@"pp"] forKeyword:'pppp'];
        out(@"rec3 param=%@ key=%@", [rec3 paramDescriptorForKeyword:'pppp'], [rec3 descriptorForKeyword:'pppp']);
        [rec3 removeParamDescriptorWithKeyword:'pppp'];
        out(@"rec3 after removeparam key=%@", [rec3 descriptorForKeyword:'pppp']);
        [rec3 removeDescriptorWithKeyword:'kkkk'];
        out(@"rec3 after removekey nitems=%ld", (long)[rec3 numberOfItems]);

        NSAppleEventDescriptor *ev3 = [NSAppleEventDescriptor appleEventWithEventClass:'aevt' eventID:'odoc' targetDescriptor:nil returnID:1 transactionID:2];
        [ev3 setDescriptor:[NSAppleEventDescriptor descriptorWithString:@"dd"] forKeyword:'dddd'];
        out(@"ev3 setdesc key=%@ param=%@ attr=%@", [ev3 descriptorForKeyword:'dddd'],
            [ev3 paramDescriptorForKeyword:'dddd'], [ev3 attributeDescriptorForKeyword:'dddd']);
        [ev3 setAttributeDescriptor:[NSAppleEventDescriptor descriptorWithString:@"ee"] forKeyword:'eeee'];
        out(@"ev3 attr key=%@ param=%@ attr=%@", [ev3 descriptorForKeyword:'eeee'],
            [ev3 paramDescriptorForKeyword:'eeee'], [ev3 attributeDescriptorForKeyword:'eeee']);
        [ev3 setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:@"ff"] forKeyword:'ffff'];
        out(@"ev3 param kw1=%@ idx1=%@ desc-key=%@", code4([ev3 keywordForDescriptorAtIndex:1]),
            [ev3 descriptorAtIndex:1], [ev3 descriptorForKeyword:'ffff']);
        [ev3 removeDescriptorWithKeyword:'ffff'];
        out(@"ev3 after removekey param=%@ nitems=%ld", [ev3 paramDescriptorForKeyword:'ffff'], (long)[ev3 numberOfItems]);

        NSAppleEventDescriptor *srcs[] = {
            [NSAppleEventDescriptor descriptorWithString:@"42"],
            [NSAppleEventDescriptor descriptorWithString:@"hello"],
            [NSAppleEventDescriptor descriptorWithInt32:42],
            [NSAppleEventDescriptor descriptorWithDouble:1.5],
            [NSAppleEventDescriptor descriptorWithBoolean:YES],
            [NSAppleEventDescriptor descriptorWithEnumCode:'abcd'],
            [NSAppleEventDescriptor descriptorWithTypeCode:'wxyz'],
            [NSAppleEventDescriptor descriptorWithDate:fixed],
            [NSAppleEventDescriptor descriptorWithFileURL:[NSURL fileURLWithPath:@"/tmp/x"]],
            [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"abc" length:3]],
            [NSAppleEventDescriptor descriptorWithDescriptorType:'TEXT' data:[NSData dataWithBytes:"42" length:2]],
            [NSAppleEventDescriptor descriptorWithDescriptorType:'utf8' data:[@"42" dataUsingEncoding:NSUTF8StringEncoding]],
            [NSAppleEventDescriptor nullDescriptor],
            [NSAppleEventDescriptor listDescriptor],
            [NSAppleEventDescriptor appleEventWithEventClass:'aevt' eventID:'odoc' targetDescriptor:nil returnID:1 transactionID:2],
        };
        NSString *srcNames[] = {@"utxt42", @"utxthello", @"long42", @"doub1.5", @"boolY", @"enum", @"type", @"ldt", @"furl", @"TEXTabc", @"TEXT42", @"utf842", @"null", @"list", @"aevt"};
        DescType targets[] = {'utxt', 'TEXT', 'long', 'bool', 'doub', 'enum', 'type', 'ldt ', 'furl', 'null'};
        NSString *targetNames[] = {@"utxt", @"TEXT", @"long", @"bool", @"doub", @"enum", @"type", @"ldt", @"furl", @"null"};
        for (int i = 0; i < 15; i++)
            for (int j = 0; j < 10; j++) {
                NSAppleEventDescriptor *c = [srcs[i] coerceToDescriptorType:targets[j]];
                dumpCoerce([NSString stringWithFormat:@"coerce %@->%@", srcNames[i], targetNames[j]], c);
            }

        NSAppleEventDescriptor *c = [NSAppleEventDescriptor descriptorWithString:@"copy"];
        NSAppleEventDescriptor *c2 = [c copy];
        out(@"copy same=%d eq=%d dataeq=%d hash=%d", c == c2, [c isEqual:c2], [[c2 data] isEqual:[c data]],
            [c hash] == [c2 hash]);
        out(@"eq cross=%d", [[NSAppleEventDescriptor descriptorWithString:@"copy"] isEqual:c]);
        out(@"eq diff=%d", [[NSAppleEventDescriptor descriptorWithString:@"COPY"] isEqual:c]);
        out(@"eq list=%d", [[NSAppleEventDescriptor listDescriptor] isEqual:[NSAppleEventDescriptor listDescriptor]]);
        out(@"eq type-cross=%d", [[NSAppleEventDescriptor descriptorWithInt32:1] isEqual:[NSAppleEventDescriptor descriptorWithBoolean:YES]]);
        NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:c requiringSecureCoding:YES error:NULL];
        id back = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSAppleEventDescriptor class] fromData:arch error:NULL];
        out(@"archive ok=%d type=%@ str=%@ eq=%d", back != nil, code4([back descriptorType]), [back stringValue], [back isEqual:c]);
        NSData *archList = [NSKeyedArchiver archivedDataWithRootObject:list requiringSecureCoding:YES error:NULL];
        id backList = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSAppleEventDescriptor class] fromData:archList error:NULL];
        out(@"archive list ok=%d type=%@ nitems=%ld", backList != nil, code4([backList descriptorType]), (long)[backList numberOfItems]);
        NSData *archEv = [NSKeyedArchiver archivedDataWithRootObject:ev requiringSecureCoding:YES error:NULL];
        id backEv = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSAppleEventDescriptor class] fromData:archEv error:NULL];
        out(@"archive event ok=%d type=%@ evclass=%@ evid=%@ retid=%d transid=%u", backEv != nil, code4([backEv descriptorType]),
            code4([backEv eventClass]), code4([backEv eventID]), (int)[backEv returnID], (unsigned)[backEv transactionID]);

        NSAppleEventDescriptor *mixed = [NSAppleEventDescriptor listDescriptor];
        [mixed insertDescriptor:[NSAppleEventDescriptor descriptorWithString:@"s"] atIndex:1];
        NSAppleEventDescriptor *nestedRec = [NSAppleEventDescriptor recordDescriptor];
        [nestedRec setDescriptor:[NSAppleEventDescriptor descriptorWithInt32:3] forKeyword:'kkkk'];
        [mixed insertDescriptor:nestedRec atIndex:2];
        out(@"mixed desc=%@", mixed);
        NSData *mixedData = [mixed data];
        NSAppleEventDescriptor *mixedBack = [NSAppleEventDescriptor descriptorWithDescriptorType:'list' data:mixedData];
        out(@"mixed data-roundtrip nitems=%ld", (long)[mixedBack numberOfItems]);
        NSData *recData = [rec data];
        NSAppleEventDescriptor *recBack = [NSAppleEventDescriptor descriptorWithDescriptorType:'reco' data:recData];
        out(@"rec data-roundtrip nitems=%ld kw1=%@", (long)[recBack numberOfItems], code4([recBack keywordForDescriptorAtIndex:1]));
        NSData *evData = [ev data];
        NSAppleEventDescriptor *evBack = [NSAppleEventDescriptor descriptorWithDescriptorType:'aevt' data:evData];
        out(@"ev data-roundtrip evclass=%@ retid=%d addr=%@", code4([evBack eventClass]), (int)[evBack returnID],
            code4([[evBack attributeDescriptorForKeyword:'addr'] descriptorType]));
    }
    out(@"DONE");
    return 0;
}
