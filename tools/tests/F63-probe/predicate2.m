// SPDX-License-Identifier: MPL-2.0
// F63 predicate/expression probe 2: MATCHES/LIKE operators and
// NSDecimalNumber aggregate exactness, printed as stable lines.
#import <Foundation/Foundation.h>
#import <Foundation/NSExpression.h>
#import <Foundation/NSPredicate.h>
#include <stdio.h>

static id eval(NSString *format, NSDictionary *vars) {
    @try {
        NSPredicate *p = [NSPredicate predicateWithFormat:format];
        if (vars) p = [p predicateWithSubstitutionVariables:vars];
        return @([p evaluateWithObject:nil]);
    } @catch (NSException *e) {
        return [NSString stringWithFormat:@"EXC(%@)", [e name]];
    }
}

static id fun(NSString *name, NSArray *args) {
    @try {
        NSExpression *e = [NSExpression expressionForFunction:name arguments:args];
        id r = [e expressionValueWithObject:nil context:nil];
        if (r == nil) return @"nil";
        if ([r isKindOfClass:[NSNumber class]])
            return [NSString stringWithFormat:@"%@<%s>", [r description], [(NSNumber *)r objCType]];
        if ([r isKindOfClass:[NSArray class]]) {
            NSMutableArray *parts = [NSMutableArray array];
            for (id v in (NSArray *)r) [parts addObject:[v description]];
            return [NSString stringWithFormat:@"[%@]", [parts componentsJoinedByString:@","]];
        }
        return [r description];
    } @catch (NSException *e) {
        return [NSString stringWithFormat:@"EXC(%@)", [e name]];
    }
}

static NSExpression *constant(id v) { return [NSExpression expressionForConstantValue:v]; }

static void line(const char *tag, NSString *label, id r) {
    printf("%s %s=%s\n", tag, [label UTF8String], [[r description] UTF8String]);
}

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);

        line("MA", @"abc-matches-a.c", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @"a.c"}));
        line("MA", @"abc-matches-b", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @"b"}));
        line("MA", @"xabcx-matches-abc", eval(@"$L MATCHES $R", @{@"L": @"xabcx", @"R": @"abc"}));
        line("MA", @"abc-matches-^b", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @"^b"}));
        line("MA", @"abc-matches-abc", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @"abc"}));
        line("MA", @"ABC-matches-abc", eval(@"$L MATCHES $R", @{@"L": @"ABC", @"R": @"abc"}));
        line("MA", @"ABC-matches-abc-ci", eval(@"$L MATCHES[c] $R", @{@"L": @"ABC", @"R": @"abc"}));
        line("MA", @"abc-matches-(bad", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @"(bad"}));
        line("MA", @"num-matches-str", eval(@"$L MATCHES $R", @{@"L": @12, @"R": @"1."}));
        line("MA", @"abc-matches-num", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @1}));
        line("MA", @"abc-matches-\\d+", eval(@"$L MATCHES $R", @{@"L": @"abc", @"R": @"\\d+"}));
        line("MA", @"a1-matches-\\d+", eval(@"$L MATCHES $R", @{@"L": @"a1", @"R": @"\\d+"}));
        line("MA", @"format-literal", eval(@"'abc' MATCHES 'a.c'", nil));

        line("LI", @"abc-like-a*c", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"a*c"}));
        line("LI", @"abc-like-a?c", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"a?c"}));
        line("LI", @"abc-like-a*", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"a*"}));
        line("LI", @"abc-like-*", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"*"}));
        line("LI", @"abc-like-b*", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"b*"}));
        line("LI", @"abc-like-*b*", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"*b*"}));
        line("LI", @"ABC-like-abc", eval(@"$L LIKE $R", @{@"L": @"ABC", @"R": @"abc"}));
        line("LI", @"ABC-like-abc-ci", eval(@"$L LIKE[c] $R", @{@"L": @"ABC", @"R": @"abc"}));
        line("LI", @"a*c-like-literal", eval(@"$L LIKE $R", @{@"L": @"a*c", @"R": @"a\\*c"}));
        line("LI", @"abc-like-a\\*c", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"a\\*c"}));
        line("LI", @"abc-like-a[c]", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @"a[c]"}));
        line("LI", @"empty-like-*", eval(@"$L LIKE $R", @{@"L": @"", @"R": @"*"}));
        line("LI", @"abc-like-empty", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @""}));
        line("LI", @"num-like-1*", eval(@"$L LIKE $R", @{@"L": @123, @"R": @"1*"}));
        line("LI", @"abc-like-num", eval(@"$L LIKE $R", @{@"L": @"abc", @"R": @1}));
        line("LI", @"format-literal", eval(@"'abc' LIKE 'a*c'", nil));

        NSDecimalNumber *d11 = [NSDecimalNumber decimalNumberWithString:@"1.1"];
        NSDecimalNumber *d22 = [NSDecimalNumber decimalNumberWithString:@"2.2"];
        NSDecimalNumber *d33 = [NSDecimalNumber decimalNumberWithString:@"3.3"];
        NSArray *decs = @[ d11, d22, d33 ];
        NSArray *dbl = @[ @1.1, @2.2, @3.3 ];
        NSArray *mixed = @[ d11, @2.2, @3 ];
        line("DE", @"sum", fun(@"sum:", @[ constant(decs) ]));
        line("DE", @"sum-double", fun(@"sum:", @[ constant(dbl) ]));
        line("DE", @"sum-mixed", fun(@"sum:", @[ constant(mixed) ]));
        line("DE", @"average", fun(@"average:", @[ constant(decs) ]));
        line("DE", @"min", fun(@"min:", @[ constant(decs) ]));
        line("DE", @"max", fun(@"max:", @[ constant(decs) ]));
        line("DE", @"median", fun(@"median:", @[ constant(decs) ]));
        line("DE", @"mode", fun(@"mode:", @[ constant(@[ d11, d22, d22 ]) ]));
        line("DE", @"stddev", fun(@"stddev:", @[ constant(decs) ]));
        line("DE", @"sum-empty", fun(@"sum:", @[ constant(@[]) ]));
        line("DE", @"sum-single", fun(@"sum:", @[ constant(@[ d11 ]) ]));
        line("DE", @"sum-zero", fun(@"sum:", @[ constant(@[ [NSDecimalNumber zero], d11 ]) ]));
        line("DE", @"average-empty", fun(@"average:", @[ constant(@[]) ]));
        line("DE", @"sum-pred", eval(@"sum:({1.1, 2.2}) == 3.3", nil));
        NSDecimalNumber *big1 = [NSDecimalNumber decimalNumberWithString:@"10000000000000000.1"];
        NSDecimalNumber *big2 = [NSDecimalNumber decimalNumberWithString:@"10000000000000000.2"];
        line("DE", @"min-big-rev", fun(@"min:", @[ constant(@[ big2, big1 ]) ]));
        line("DE", @"max-big", fun(@"max:", @[ constant(@[ big2, big1 ]) ]));
        line("DE", @"median-big", fun(@"median:", @[ constant(@[ big2, big1 ]) ]));
        line("DE", @"mode-equal", fun(@"mode:", @[ constant(@[ [NSDecimalNumber decimalNumberWithString:@"2.2"], [NSDecimalNumber decimalNumberWithString:@"2.2"] ]) ]));
        line("DE", @"compare-big", @( [big1 compare:big2] ));
        line("DE", @"equal-same", @( [big1 isEqual:[NSDecimalNumber decimalNumberWithString:@"10000000000000000.1"]] ));
        printf("F63-PREDICATE2 DONE\n");
    }
    return 0;
}
