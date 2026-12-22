/* SPDX-License-Identifier: MPL-2.0 */
/* F42 host probe: NSMorphology, NSMorphologyPronoun, NSMorphologyCustomPronoun,
   NSInflectionRule and NSInflectionRuleExplicit.
   Build: clang -fobjc-arc -framework Foundation morphology.m -o morphology
   Run with -AppleLocale en_US -AppleLanguages '(en)'. Output is stable text;
   the guest run must match morphology.host.txt. */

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

static NSString *normalizePointers(NSString *value) {
    if (value == nil) return nil;
    NSMutableString *result = [NSMutableString string];
    NSUInteger i = 0;
    while (i < [value length]) {
        if (i + 1 < [value length] && [value characterAtIndex:i] == '0' &&
            ([value characterAtIndex:i + 1] == 'x' || [value characterAtIndex:i + 1] == 'X')) {
            NSUInteger j = i + 2;
            while (j < [value length]) {
                unichar c = [value characterAtIndex:j];
                BOOL hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                if (!hex) break;
                j++;
            }
            if (j > i + 2) {
                [result appendString:@"0xADDR"];
                i = j;
                continue;
            }
        }
        [result appendFormat:@"%C", [value characterAtIndex:i]];
        i++;
    }
    return result;
}

static void line(NSString *tag, NSString *value) {
    printf("%s|%s\n", [tag UTF8String], [[ascii(normalizePointers(value)) description] UTF8String]);
}

static NSString *morph(NSMorphology *m) {
    return [NSString stringWithFormat:@"g=%ld p=%ld n=%ld c=%ld d=%ld pe=%ld pr=%ld de=%ld u=%d",
            (long)m.grammaticalGender, (long)m.partOfSpeech, (long)m.number,
            (long)m.grammaticalCase, (long)m.determination, (long)m.grammaticalPerson,
            (long)m.pronounType, (long)m.definiteness, m.isUnspecified];
}

int main(void) {
    @autoreleasepool {
        line(@"locale.current", [[NSLocale currentLocale] localeIdentifier]);

        NSMorphology *m = [NSMorphology new];
        line(@"morph.default", morph(m));
        m.grammaticalGender = NSGrammaticalGenderFeminine;
        m.partOfSpeech = NSGrammaticalPartOfSpeechPronoun;
        m.number = NSGrammaticalNumberPlural;
        m.grammaticalCase = NSGrammaticalCaseDative;
        m.determination = NSGrammaticalDeterminationDependent;
        m.grammaticalPerson = NSGrammaticalPersonThird;
        m.pronounType = NSGrammaticalPronounTypePersonal;
        m.definiteness = NSGrammaticalDefinitenessDefinite;
        line(@"morph.set", morph(m));

        NSMorphology *c = [m copy];
        line(@"morph.copy", morph(c));
        line(@"morph.equal.default", [m isEqual:[NSMorphology new]] ? @"YES" : @"NO");
        line(@"morph.equal.copy", [m isEqual:c] ? @"YES" : @"NO");
        line(@"morph.equal.self", [m isEqual:m] ? @"YES" : @"NO");
        line(@"morph.hash.copy", [m hash] == [c hash] ? @"YES" : @"NO");
        line(@"morph.desc.default", [[NSMorphology new] description]);
        line(@"morph.desc.set", [m description]);
        c.grammaticalGender = NSGrammaticalGenderMasculine;
        line(@"morph.copy.independent", morph(m));

        NSMorphology *um = [NSMorphology userMorphology];
        line(@"morph.user.class", um != nil ? NSStringFromClass([um class]) : @"<nil>");
        line(@"morph.user.morph", morph(um));

        NSMorphologyPronoun *p = [[NSMorphologyPronoun alloc] initWithPronoun:@"she" morphology:m dependentMorphology:nil];
        line(@"pronoun.pronoun", p.pronoun);
        line(@"pronoun.morph", morph(p.morphology));
        line(@"pronoun.dep", p.dependentMorphology == nil ? @"<nil>" : morph(p.dependentMorphology));
        line(@"pronoun.desc", [p description]);
        NSMorphologyPronoun *p2 = [[NSMorphologyPronoun alloc] initWithPronoun:@"her" morphology:c dependentMorphology:m];
        line(@"pronoun2.dep", morph(p2.dependentMorphology));

        for (NSString *lang in @[@"en", @"en_US", @"es", @"fr", @"de", @"ja", @"xx", @""]) {
            line([NSString stringWithFormat:@"cpron.supported.%@", lang],
                 [NSMorphologyCustomPronoun isSupportedForLanguage:lang] ? @"YES" : @"NO");
            NSArray *keys = [NSMorphologyCustomPronoun requiredKeysForLanguage:lang];
            line([NSString stringWithFormat:@"cpron.keys.%@", lang],
                 keys == nil ? @"<nil>" : [keys componentsJoinedByString:@","]);
        }

        NSMorphologyCustomPronoun *cp = [NSMorphologyCustomPronoun new];
        cp.subjectForm = @"they";
        cp.objectForm = @"them";
        cp.possessiveForm = @"theirs";
        cp.possessiveAdjectiveForm = @"their";
        cp.reflexiveForm = @"themself";
        line(@"cpron.subject", cp.subjectForm);
        line(@"cpron.reflexive", cp.reflexiveForm);
        line(@"cpron.desc", [cp description]);

        NSMorphology *mm = [NSMorphology new];
        NSError *err = nil;
        BOOL ok = [mm setCustomPronoun:cp forLanguage:@"en" error:&err];
        line(@"setcp.en.ok", ok ? @"YES" : @"NO");
        line(@"setcp.en.err", err == nil ? @"<nil>" : [NSString stringWithFormat:@"%@/%ld", err.domain, (long)err.code]);
        NSMorphologyCustomPronoun *got = [mm customPronounForLanguage:@"en"];
        line(@"getcp.en", got == nil ? @"<nil>" : [NSString stringWithFormat:@"%@,%@,%@,%@,%@",
             got.subjectForm, got.objectForm, got.possessiveForm, got.possessiveAdjectiveForm, got.reflexiveForm]);
        line(@"getcp.es", [mm customPronounForLanguage:@"es"] == nil ? @"<nil>" :
             [[mm customPronounForLanguage:@"es"] description]);
        err = nil;
        BOOL ok2 = [mm setCustomPronoun:cp forLanguage:@"xx" error:&err];
        line(@"setcp.xx.ok", ok2 ? @"YES" : @"NO");
        line(@"setcp.xx.err", err == nil ? @"<nil>" : [NSString stringWithFormat:@"%@/%ld/%@", err.domain, (long)err.code, err.localizedDescription]);
        line(@"setcp.nil.ok", [mm setCustomPronoun:nil forLanguage:@"en" error:&err] ? @"YES" : @"NO");
        line(@"getcp.en.after.nil", [mm customPronounForLanguage:@"en"] == nil ? @"<nil>" :
             [[mm customPronounForLanguage:@"en"] description]);

        for (NSString *lang in @[@"en", @"en_US", @"es", @"fr", @"de", @"ja", @"xx", @"", @"english"]) {
            line([NSString stringWithFormat:@"inflect.can.%@", lang],
                 [NSInflectionRule canInflectLanguage:lang] ? @"YES" : @"NO");
        }
        line(@"inflect.can.pref", [NSInflectionRule canInflectPreferredLocalization] ? @"YES" : @"NO");
        NSInflectionRule *autoRule = [NSInflectionRule automaticRule];
        line(@"inflect.auto.class", NSStringFromClass([autoRule class]));
        line(@"inflect.auto.desc", [autoRule description]);
        NSInflectionRuleExplicit *ex = [[NSInflectionRuleExplicit alloc] initWithMorphology:m];
        line(@"inflect.explicit.morph", morph(ex.morphology));
        line(@"inflect.explicit.desc", [ex description]);
        line(@"inflect.explicit.equal.same", [ex isEqual:[[NSInflectionRuleExplicit alloc] initWithMorphology:m]] ? @"YES" : @"NO");
        line(@"inflect.explicit.equal.diff", [ex isEqual:[[NSInflectionRuleExplicit alloc] initWithMorphology:[NSMorphology new]]] ? @"YES" : @"NO");
        line(@"inflect.auto.copy", [[autoRule copy] isEqual:autoRule] ? @"YES" : @"NO");
    }
    return 0;
}
