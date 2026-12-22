// SPDX-License-Identifier: MPL-2.0
// F47 predicate/expression probe: IN operator and NSExpression function
// evaluation facts, printed as stable class-agnostic lines for the golden.
#import <Foundation/Foundation.h>
#import <Foundation/NSExpression.h>
#import <Foundation/NSPredicate.h>
#include <stdio.h>

static NSString *fmt(id r) {
    if (r == nil) return @"nil";
    if ([r isKindOfClass:[NSArray class]]) {
        NSMutableArray *parts = [NSMutableArray array];
        for (id v in (NSArray *)r) [parts addObject:[v description]];
        return [NSString stringWithFormat:@"[%@]", [parts componentsJoinedByString:@","]];
    }
    return [r description];
}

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
        return fmt([e expressionValueWithObject:nil context:nil]);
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
        NSArray *arr = @[ @"abc", @"def" ];
        NSArray *nums = @[ @1, @2, @3 ];

        line("IN", @"str-in-array", eval(@"$L IN $R", @{@"L": @"abc", @"R": arr}));
        line("IN", @"str-in-array-miss", eval(@"$L IN $R", @{@"L": @"ghi", @"R": arr}));
        line("IN", @"num-in-array", eval(@"$L IN $R", @{@"L": @3, @"R": nums}));
        line("IN", @"str-in-str", eval(@"$L IN $R", @{@"L": @"bc", @"R": @"abcd"}));
        line("IN", @"str-in-str-miss", eval(@"$L IN $R", @{@"L": @"xy", @"R": @"abcd"}));
        line("IN", @"array-in-array", eval(@"$L IN $R", @{@"L": @[@1], @"R": @[ @[@1], @[@2] ]}));
        line("IN", @"str-in-set", eval(@"$L IN $R", @{@"L": @"abc", @"R": [NSSet setWithObjects:@"abc", nil]}));
        line("IN", @"dict-value", eval(@"$L IN $R", @{@"L": @7, @"R": @{@"abc": @7}}));
        line("IN", @"dict-key", eval(@"$L IN $R", @{@"L": @"abc", @"R": @{@"abc": @7}}));
        line("IN", @"num-in-num", eval(@"$L IN $R", @{@"L": @3, @"R": @3}));
        line("IN", @"nil-in-array", eval(@"$L IN $R", @{@"L": [NSNull null], @"R": arr}));

        line("FUN", @"sum", fun(@"sum:", @[ constant(nums) ]));
        line("FUN", @"sum-empty", fun(@"sum:", @[ constant(@[]) ]));
        line("FUN", @"count", fun(@"count:", @[ constant(nums) ]));
        line("FUN", @"min", fun(@"min:", @[ constant(nums) ]));
        line("FUN", @"max", fun(@"max:", @[ constant(nums) ]));
        line("FUN", @"average", fun(@"average:", @[ constant(nums) ]));
        line("FUN", @"median-odd", fun(@"median:", @[ constant(@[@1, @2, @3]) ]));
        line("FUN", @"median-even", fun(@"median:", @[ constant(@[@1, @2, @3, @4]) ]));
        line("FUN", @"mode", fun(@"mode:", @[ constant(@[@1, @2, @2, @3]) ]));
        line("FUN", @"mode-tie", fun(@"mode:", @[ constant(@[@1, @1, @2, @2]) ]));
        line("FUN", @"stddev", fun(@"stddev:", @[ constant(nums) ]));
        line("FUN", @"abs", fun(@"abs:", @[ constant(@(-5)) ]));
        line("FUN", @"sqrt", fun(@"sqrt:", @[ constant(@16) ]));
        line("FUN", @"log", fun(@"log:", @[ constant(@100) ]));
        line("FUN", @"ln", fun(@"ln:", @[ constant(@1) ]));
        line("FUN", @"exp", fun(@"exp:", @[ constant(@0) ]));
        line("FUN", @"floor", fun(@"floor:", @[ constant(@2.7) ]));
        line("FUN", @"ceiling", fun(@"ceiling:", @[ constant(@2.3) ]));
        line("FUN", @"trunc", fun(@"trunc:", @[ constant(@2.7) ]));
        line("FUN", @"raise:toPower", fun(@"raise:toPower:", @[ constant(@2), constant(@10) ]));
        line("FUN", @"castObject:toType", fun(@"castObject:toType:", @[ constant(@"42"), constant(@"NSNumber") ]));
        line("FUN", @"noindex", fun(@"noindex:", @[ constant(arr) ]));

        line("PRED", @"sum-in-format", eval(@"sum:({1,2,3}) == 6", nil));
        line("PRED", @"count-in-format", eval(@"count:({1,2,3}) == 3", nil));
        line("PRED", @"name-in-array", eval(@"'abc' IN {'abc','def'}", nil));
        printf("F47-PREDICATE DONE\n");
    }
    return 0;
}
