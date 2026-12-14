/* SPDX-License-Identifier: MPL-2.0 */
/* F42 host probe: NSPersonNameComponents and NSPersonNameComponentsFormatter.
   Build: clang -fobjc-arc -framework Foundation person.m -o person
   Run with -AppleLocale en_US -AppleLanguages '(en)'. Output is stable text;
   the guest run must match person.host.txt. */

#import <Foundation/Foundation.h>

static NSString *ascii(NSString *s) {
    if (s == nil) return @"<nil>";
    NSMutableString *r = [NSMutableString string];
    for (NSUInteger i = 0; i < [s length]; i++) {
        unichar c = [s characterAtIndex:i];
        if (c >= 32 && c < 127) [r appendFormat:@"%C", c];
        else [r appendFormat:@"\\u%04x", c];
    }
    return r;
}

static void line(NSString *tag, NSString *value) {
    printf("%s|%s\n", [tag UTF8String], [[ascii(value) description] UTF8String]);
}

static NSPersonNameComponents *make(NSString *prefix, NSString *given, NSString *middle,
                                    NSString *family, NSString *suffix, NSString *nickname) {
    NSPersonNameComponents *c = [NSPersonNameComponents new];
    c.namePrefix = prefix;
    c.givenName = given;
    c.middleName = middle;
    c.familyName = family;
    c.nameSuffix = suffix;
    c.nickname = nickname;
    return c;
}

int main(void) {
    @autoreleasepool {
        line(@"locale.current", [[NSLocale currentLocale] localeIdentifier]);
        line(@"const.key", NSPersonNameComponentKey);
        line(@"const.given", NSPersonNameComponentGivenName);
        line(@"const.family", NSPersonNameComponentFamilyName);
        line(@"const.middle", NSPersonNameComponentMiddleName);
        line(@"const.prefix", NSPersonNameComponentPrefix);
        line(@"const.suffix", NSPersonNameComponentSuffix);
        line(@"const.nickname", NSPersonNameComponentNickname);
        line(@"const.delimiter", NSPersonNameComponentDelimiter);

        NSPersonNameComponents *full = make(@"Dr.", @"Johnathan", @"Maple", @"Appleseed", @"Esq.", @"Johnny");
        line(@"comp.prefix", full.namePrefix);
        line(@"comp.given", full.givenName);
        line(@"comp.middle", full.middleName);
        line(@"comp.family", full.familyName);
        line(@"comp.suffix", full.nameSuffix);
        line(@"comp.nickname", full.nickname);
        NSPersonNameComponents *phon = make(nil, @"Johnathan", nil, @"Appleseed", nil, nil);
        full.phoneticRepresentation = phon;
        line(@"comp.phonetic.given", full.phoneticRepresentation.givenName);
        NSPersonNameComponents *copied = [full copy];
        line(@"comp.copy.given", copied.givenName);
        line(@"comp.copy.phonetic.family", copied.phoneticRepresentation.familyName);

        NSArray *cases = @[
            full,
            make(nil, @"Charles", @"Robert", @"Darwin", nil, nil),
            make(nil, @"Charles", nil, @"Darwin", nil, nil),
            make(nil, @"Cher", nil, nil, nil, nil),
            make(nil, nil, nil, @"Darwin", nil, nil),
            make(@"Dr.", nil, nil, nil, @"PhD", nil),
            make(nil, nil, nil, nil, nil, @"Johnny"),
            make(nil, nil, nil, nil, nil, nil),
            make(@"Mr.", @"John", nil, @"Smith-Jones", @"Jr.", nil),
        ];
        NSArray *caseNames = @[@"full", @"charles", @"charles-darwin", @"cher", @"family-only",
                               @"titles-only", @"nickname-only", @"empty", @"hyphen"];
        NSPersonNameComponentsFormatter *f = [NSPersonNameComponentsFormatter new];
        f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
        line(@"fmt.default.style", [NSString stringWithFormat:@"%ld", (long)f.style]);
        line(@"fmt.default.phonetic", f.isPhonetic ? @"YES" : @"NO");
        NSArray *styleNames = @[@"default", @"short", @"medium", @"long", @"abbrev"];
        for (NSPersonNameComponentsFormatterStyle st = NSPersonNameComponentsFormatterStyleDefault;
             st <= NSPersonNameComponentsFormatterStyleAbbreviated; st++) {
            f.style = st;
            for (NSUInteger i = 0; i < [cases count]; i++)
                line([NSString stringWithFormat:@"fmt.%@.%@", styleNames[st], caseNames[i]],
                     [f stringFromPersonNameComponents:cases[i]]);
        }
        f.style = NSPersonNameComponentsFormatterStyleLong;
        f.phonetic = YES;
        line(@"fmt.phonetic.full", [f stringFromPersonNameComponents:full]);
        f.phonetic = NO;
        line(@"fmt.class.full", [NSPersonNameComponentsFormatter
            localizedStringFromPersonNameComponents:full
            style:NSPersonNameComponentsFormatterStyleLong options:0]);
        line(@"fmt.class.abbrev", [NSPersonNameComponentsFormatter
            localizedStringFromPersonNameComponents:full
            style:NSPersonNameComponentsFormatterStyleAbbreviated options:0]);

        NSString *strings[] = { @"John Appleseed", @"Dr. Johnathan Maple Appleseed Esq.",
                                @"Johnny", @"", @"Cher" };
        for (int i = 0; i < 5; i++) {
            NSPersonNameComponents *p = [f personNameComponentsFromString:strings[i]];
            line([NSString stringWithFormat:@"parse.%d.given", i], p.givenName);
            line([NSString stringWithFormat:@"parse.%d.family", i], p.familyName);
            line([NSString stringWithFormat:@"parse.%d.prefix", i], p.namePrefix);
            line([NSString stringWithFormat:@"parse.%d.suffix", i], p.nameSuffix);
        }
        id obj = nil; NSString *err = nil;
        BOOL ok = [f getObjectValue:&obj forString:@"John Appleseed" errorDescription:&err];
        line(@"parse.getObject.ok", ok ? @"YES" : @"NO");
        line(@"parse.getObject.given", ok ? [(NSPersonNameComponents *)obj givenName] : err);
    }
    return 0;
}
