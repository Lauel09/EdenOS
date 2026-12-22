/* SPDX-License-Identifier: MPL-2.0 */
/* F37 host probe: NSUnit family facts + NSMeasurement behavior.
   Build: clang -fobjc-arc -framework Foundation units.m -o units
   Output is stable text; the guest run must match units.host.txt. */

#import <Foundation/Foundation.h>
#import <objc/runtime.h>

static NSString *normalize(NSString *s) {
    if (s == nil) return @"<nil>";
    s = [s stringByReplacingOccurrencesOfString:@"_NSStatic_NSUnit" withString:@"NSUnit"];
    s = [s stringByReplacingOccurrencesOfString:@"_NSStatic_NSStaticUnitConverterLinear_NoConst" withString:@"NSUnitConverterLinear"];
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"0x[0-9a-fA-F]+" options:0 error:NULL];
    return [re stringByReplacingMatchesInString:s options:0 range:NSMakeRange(0, [s length]) withTemplate:@"0xADDR"];
}

static NSString *ascii(NSString *s) {
    if (s == nil) return @"<nil>";
    NSMutableString *r = [NSMutableString string];
    for (NSUInteger i = 0; i < [s length]; i++) {
        unichar c = [s characterAtIndex:i];
        if (c >= 32 && c < 127)
            [r appendFormat:@"%C", c];
        else
            [r appendFormat:@"\\u%04x", c];
    }
    return r;
}

static NSString *uidValue(id v) {
    NSString *d = [v description];
    NSRange r = [d rangeOfString:@"value = "];
    if (r.location == NSNotFound) return d;
    return [@">" stringByAppendingString:[d substringFromIndex:NSMaxRange(r)]];
}

static NSArray *unitClassNames(void) {
    return @[@"NSUnitAcceleration", @"NSUnitAngle", @"NSUnitArea",
             @"NSUnitConcentrationMass", @"NSUnitDispersion",
             @"NSUnitDuration", @"NSUnitElectricCharge",
             @"NSUnitElectricCurrent", @"NSUnitElectricPotentialDifference",
             @"NSUnitElectricResistance", @"NSUnitEnergy", @"NSUnitFrequency",
             @"NSUnitFuelEfficiency", @"NSUnitIlluminance", @"NSUnitLength",
             @"NSUnitMass", @"NSUnitPower", @"NSUnitPressure", @"NSUnitSpeed",
             @"NSUnitTemperature", @"NSUnitVolume",
             @"NSUnitInformationStorage"];
}

static void dumpUnitClass(Class c) {
    NSMutableArray *sels = [NSMutableArray array];
    unsigned int n = 0;
    Method *ms = class_copyMethodList(object_getClass(c), &n);
    for (unsigned i = 0; i < n; i++) {
        NSString *s = NSStringFromSelector(method_getName(ms[i]));
        char *rt = method_copyReturnType(ms[i]);
        BOOL objectReturn = rt[0] == '@';
        free(rt);
        if (!objectReturn) continue;
        if ([s isEqual:@"new"] || [s isEqual:@"alloc"] || [s isEqual:@"copy"] ||
            [s isEqual:@"mutableCopy"] || [s isEqual:@"autorelease"] ||
            [s isEqual:@"retain"] || [s isEqual:@"release"])
            continue;
        if (![s hasPrefix:@"_"] && [s rangeOfString:@":"].location == NSNotFound)
            [sels addObject:s];
    }
    free(ms);
    [sels sortUsingSelector:@selector(compare:)];
    for (NSString *sel in sels) {
        SEL s = NSSelectorFromString(sel);
        if ([sel isEqual:@"baseUnit"]) {
            id u = [c performSelector:s];
            NSString *sym = [u symbol];
            printf("B %s %s\n", class_getName(c), [ascii(sym) UTF8String]);
            continue;
        }
        id u = [c performSelector:s];
        if (![u isKindOfClass:[NSUnit class]])
            continue;
        NSString *sym = [u symbol];
        printf("U %s %s sym=%s", class_getName(c), [sel UTF8String],
               [ascii(sym) UTF8String]);
        if ([u isKindOfClass:[NSDimension class]]) {
            NSUnitConverter *cv = [(NSDimension *)u converter];
            if ([cv isKindOfClass:[NSUnitConverterLinear class]]) {
                printf(" cv=linear coef=%.17g const=%.17g",
                       [(NSUnitConverterLinear *)cv coefficient],
                       [(NSUnitConverterLinear *)cv constant]);
            } else {
                printf(" cv=converter");
            }
        }
        printf("\n");
    }
}

#define F37CHK(label, expr) do { \
    @try { \
        id _v = (expr); \
        if (_v == nil) \
            printf("C %s value=nil\n", [label UTF8String]); \
        else if ([_v isKindOfClass:[NSString class]]) \
            printf("C %s value=%s\n", [label UTF8String], [ascii(normalize((NSString *)_v)) UTF8String]); \
        else if ([_v isKindOfClass:[NSMeasurement class]]) \
            printf("C %s value=%.17g unit=%s\n", [label UTF8String], \
                   [(NSMeasurement *)_v doubleValue], \
                   [ascii([[(NSMeasurement *)_v unit] symbol]) UTF8String]); \
        else if ([_v isKindOfClass:[NSUnit class]]) \
            printf("C %s value=unit:%s\n", [label UTF8String], [ascii([(NSUnit *)_v symbol]) UTF8String]); \
        else if ([_v isKindOfClass:[NSNumber class]]) \
            printf("C %s value=%.17g\n", [label UTF8String], [(NSNumber *)_v doubleValue]); \
        else if ([_v isKindOfClass:[NSUnitConverter class]]) \
            printf("C %s value=converter\n", [label UTF8String]); \
        else \
            printf("C %s value=<%s>\n", [label UTF8String], class_getName([_v class])); \
    } @catch (NSException *e) { \
        printf("C %s exc=%s reason=%s\n", [label UTF8String], \
               [[e name] UTF8String], [normalize([e reason]) UTF8String]); \
    } \
} while (0)

static NSString *classNameOf(id o, NSArray *objects) {
    if (![o isKindOfClass:[NSDictionary class]]) return nil;
    id c = o[@"$class"];
    if (c == nil) return nil;
    NSString *u = uidValue(c);
    if (![u hasPrefix:@">"]) return nil;
    NSInteger idx = [[u substringFromIndex:1] integerValue];
    if (idx < 0 || (NSUInteger)idx >= [objects count]) return nil;
    id ce = objects[idx];
    return [ce isKindOfClass:[NSDictionary class]] ? ce[@"$classname"] : nil;
}

static NSString *objectSummary(id o, NSArray *objects) {
    if ([o isKindOfClass:[NSString class]])
        return [@"str:" stringByAppendingString:o];
    if (![o isKindOfClass:[NSDictionary class]])
        return [o description];
    NSString *cn = classNameOf(o, objects);
    if (cn == nil) return [o description];
    NSMutableArray *parts = [NSMutableArray array];
    for (NSString *k in [[o allKeys] sortedArrayUsingSelector:@selector(compare:)]) {
        if ([k isEqual:@"$class"]) continue;
        id v = o[k];
        NSString *ref = classNameOf(v, objects);
        if (ref) {
            [parts addObject:[NSString stringWithFormat:@"%@->%@", k, ref]];
            continue;
        }
        NSString *u = [v isKindOfClass:[NSDictionary class]] ? nil : uidValue(v);
        if (u != nil && [u hasPrefix:@">"]) {
            NSInteger idx = [[u substringFromIndex:1] integerValue];
            id target = idx >= 0 && (NSUInteger)idx < [objects count] ? objects[idx] : nil;
            NSString *tn = classNameOf(target, objects);
            if (tn == nil && [target isKindOfClass:[NSString class]])
                tn = [@"str:" stringByAppendingString:target];
            [parts addObject:[NSString stringWithFormat:@"%@->%@", k, tn ? tn : @"?"]];
            continue;
        }
        [parts addObject:[NSString stringWithFormat:@"%@=%@", k, v]];
    }
    return [NSString stringWithFormat:@"%@{%@}", cn, [parts componentsJoinedByString:@","]];
}

static NSString *hostArchiveB64 = @"YnBsaXN0MDDUAQIDBAUGBwpYJHZlcnNpb25ZJGFyY2hpdmVyVCR0b3BYJG9iamVjdHMSAAGGoF8QD05TS2V5ZWRBcmNoaXZlctEICVRyb290gAGoCwwTGxwhKS9VJG51bGzTDQ4PEBESV05TLnVuaXRYTlMudmFsdWVWJGNsYXNzgAIjP/AAAAAAAACAB9QUFRYPFxgZGlxOUy5zcGVjaWZpZXJcTlMuY29udmVydGVyWU5TLnN5bWJvbBEFAIAEgAOABlFt0x0eDxEfIF5OUy5jb2VmZmljaWVudFtOUy5jb25zdGFudCMAAAAAAAAAAIAF0iIjJCVaJGNsYXNzbmFtZVgkY2xhc3Nlc18QFU5TVW5pdENvbnZlcnRlckxpbmVhcqMmJyhfEBVOU1VuaXRDb252ZXJ0ZXJMaW5lYXJfEA9OU1VuaXRDb252ZXJ0ZXJYTlNPYmplY3TSIiMqK1xOU1VuaXRMZW5ndGikLC0uKFxOU1VuaXRMZW5ndGhbTlNEaW1lbnNpb25WTlNVbml00iIjMDFdTlNNZWFzdXJlbWVudKIyKF1OU01lYXN1cmVtZW50AAgAEQAaACQAKQAyADcASQBMAFEAUwBcAGIAaQBxAHoAgQCDAIwAjgCXAKQAsQC7AL4AwADCAMQAxgDNANwA6ADxAPMA+AEDAQwBJAEoAUABUgFbAWABbQFyAX8BiwGSAZcBpQGoAAAAAAAAAgEAAAAAAAAAMwAAAAAAAAAAAAAAAAAAAbY=";

static void archiveFact(NSString *tag, id obj) {
    @try {
        NSData *data = [NSKeyedArchiver archivedDataWithRootObject:obj requiringSecureCoding:NO error:NULL];
        id plist = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL];
        NSArray *objects = plist[@"$objects"];
        NSDictionary *top = plist[@"$top"];
        printf("A %s version=%s archiver=%s\n", [tag UTF8String],
               [[plist[@"$version"] description] UTF8String], [plist[@"$archiver"] UTF8String]);
        id root = objects[[[uidValue(top[@"root"]) substringFromIndex:1] integerValue]];
        printf("A %s top->%s\n", [tag UTF8String], [classNameOf(root, objects) UTF8String]);
        NSMutableArray *classes = [NSMutableArray array];
        NSMutableArray *summaries = [NSMutableArray array];
        for (NSUInteger i = 1; i < [objects count]; i++) {
            id o = objects[i];
            if ([o isKindOfClass:[NSDictionary class]] && o[@"$classname"])
                [classes addObject:o[@"$classname"]];
            else
                [summaries addObject:objectSummary(o, objects)];
        }
        [classes sortUsingSelector:@selector(compare:)];
        [summaries sortUsingSelector:@selector(compare:)];
        printf("A %s classes=%s\n", [tag UTF8String], [[classes componentsJoinedByString:@","] UTF8String]);
        for (NSString *sm in summaries)
            printf("A %s object=%s\n", [tag UTF8String], [sm UTF8String]);
        id back = [NSKeyedUnarchiver unarchiveObjectWithData:data];
        if ([back isKindOfClass:[NSMeasurement class]])
            printf("R %s value=%.17g unit=%s\n", [tag UTF8String], [back doubleValue], [[[back unit] symbol] UTF8String]);
        else if ([back isKindOfClass:[NSUnit class]])
            printf("R %s unit=%s\n", [tag UTF8String], [[back symbol] UTF8String]);
        else if ([back isKindOfClass:[NSUnitConverterLinear class]])
            printf("R %s coef=%.17g const=%.17g\n", [tag UTF8String], [back coefficient], [back constant]);
        else
            printf("R %s class=%s\n", [tag UTF8String], back ? class_getName([back class]) : "<nil>");
    } @catch (NSException *e) {
        printf("A %s exc=%s reason=%s\n", [tag UTF8String], [[e name] UTF8String],
               [normalize([e reason]) UTF8String]);
    }
}

static void hostArchiveCheck(void) {
    @try {
        NSData *d = [[NSData alloc] initWithBase64EncodedString:hostArchiveB64 options:0];
        NSMeasurement *m = [NSKeyedUnarchiver unarchiveObjectWithData:d];
        printf("X host-archive value=%.17g unit=%s\n", [m doubleValue], [[[m unit] symbol] UTF8String]);
    } @catch (NSException *e) {
        printf("X host-archive exc=%s reason=%s\n", [[e name] UTF8String], [normalize([e reason]) UTF8String]);
    }
}

static void measurementChecks(void) {
    NSUnitLength *m = [NSUnitLength meters];
    NSUnitLength *ft = [NSUnitLength feet];
    NSUnitTemperature *cel = [NSUnitTemperature celsius];
    NSUnitTemperature *fah = [NSUnitTemperature fahrenheit];
    NSUnitTemperature *k = [NSUnitTemperature kelvin];
    NSMeasurement *oneM = [[NSMeasurement alloc] initWithDoubleValue:1.0 unit:m];
    NSMeasurement *fiveM = [[NSMeasurement alloc] initWithDoubleValue:5.0 unit:m];
    NSMeasurement *hundredC = [[NSMeasurement alloc] initWithDoubleValue:100.0 unit:cel];
    F37CHK(@"m.unit", [oneM unit]);
    F37CHK(@"m.value", @([oneM doubleValue]));
    F37CHK(@"m.desc", [oneM description]);
    F37CHK(@"m.conv-ft", [oneM measurementByConvertingToUnit:ft]);
    F37CHK(@"c.conv-f", [hundredC measurementByConvertingToUnit:fah]);
    F37CHK(@"c.conv-k", [hundredC measurementByConvertingToUnit:k]);
    F37CHK(@"m.can-ft", @([oneM canBeConvertedToUnit:ft]));
    F37CHK(@"m.can-temp", @([oneM canBeConvertedToUnit:cel]));
    F37CHK(@"m.can-nil", @([oneM canBeConvertedToUnit:nil]));
    F37CHK(@"m.can-unit", @([oneM canBeConvertedToUnit:[[NSUnit alloc] initWithSymbol:@"zz"]]));
    F37CHK(@"m.add", [oneM measurementByAddingMeasurement:fiveM]);
    F37CHK(@"m.sub", [fiveM measurementBySubtractingMeasurement:oneM]);
    F37CHK(@"m.eq", @([oneM isEqual:[[NSMeasurement alloc] initWithDoubleValue:1.0 unit:m]]));
    F37CHK(@"m.eq-ft", @([oneM isEqual:[[NSMeasurement alloc] initWithDoubleValue:1.0 unit:ft]]));
    F37CHK(@"m.hash-eq", @([oneM hash] == [[[NSMeasurement alloc] initWithDoubleValue:1.0 unit:m] hash]));
    F37CHK(@"m.copy", [[oneM copy] unit]);
    F37CHK(@"u.same", @([NSUnitLength meters] == [NSUnitLength meters]));
    F37CHK(@"u.eq-sym", @([[NSUnitLength meters] isEqual:[[NSUnitLength alloc] initWithSymbol:@"m"]]));
    F37CHK(@"u.eq-class", @([[[NSUnitLength alloc] initWithSymbol:@"m"] isEqual:[[NSUnitMass alloc] initWithSymbol:@"m"]]));
    F37CHK(@"u.hash-eq", @([[[NSUnitLength alloc] initWithSymbol:@"m"] hash] == [[NSUnitLength meters] hash]));
    F37CHK(@"u.desc", [[NSUnitLength meters] description]);
    F37CHK(@"conc.mmol", [NSUnitConcentrationMass millimolesPerLiterWithGramsPerMole:180.156]);
    F37CHK(@"conc.mmol.base", @([[[NSUnitConcentrationMass millimolesPerLiterWithGramsPerMole:180.156] converter] baseUnitValueFromValue:1.0]));
    F37CHK(@"m.desc2", [[[NSMeasurement alloc] initWithDoubleValue:1.5 unit:fah] description]);
    F37CHK(@"fe.mpg.base1", @([[[NSUnitFuelEfficiency milesPerGallon] converter] baseUnitValueFromValue:1.0]));
    F37CHK(@"fe.mpg.base10", @([[[NSUnitFuelEfficiency milesPerGallon] converter] baseUnitValueFromValue:10.0]));
    F37CHK(@"fe.mpg.val10", @([[[NSUnitFuelEfficiency milesPerGallon] converter] valueFromBaseUnitValue:10.0]));
    F37CHK(@"fe.mpg.zero", @([[[NSUnitFuelEfficiency milesPerGallon] converter] baseUnitValueFromValue:0.0]));
    F37CHK(@"fe.imp.base1", @([[[NSUnitFuelEfficiency milesPerImperialGallon] converter] baseUnitValueFromValue:1.0]));
    F37CHK(@"fe.l100.base1", @([[[NSUnitFuelEfficiency litersPer100Kilometers] converter] baseUnitValueFromValue:1.0]));
    F37CHK(@"dim.conv", [[NSUnitLength meters] converter]);
    F37CHK(@"dim.base", [NSUnitLength baseUnit]);
    F37CHK(@"conv.baseFrom", @([[[NSUnitLength meters] converter] baseUnitValueFromValue:3.0]));
    F37CHK(@"conv.valueFrom", @([[[NSUnitLength meters] converter] valueFromBaseUnitValue:3.0]));
    F37CHK(@"conv-c.baseFrom", @([[[NSUnitTemperature celsius] converter] baseUnitValueFromValue:100.0]));
    F37CHK(@"m.conv-temp", [oneM measurementByConvertingToUnit:cel]);
    F37CHK(@"m.add-temp", [oneM measurementByAddingMeasurement:hundredC]);
    F37CHK(@"m.init-nil", [[NSMeasurement alloc] initWithDoubleValue:1.0 unit:nil]);
    F37CHK(@"dim.init-noConv", [[NSDimension alloc] initWithSymbol:@"x"]);
    archiveFact(@"measurement", oneM);
    archiveFact(@"unit", m);
    archiveFact(@"conv", [[NSUnitConverterLinear alloc] initWithCoefficient:2.5 constant:7]);
    hostArchiveCheck();
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        for (NSString *cn in unitClassNames())
            dumpUnitClass(NSClassFromString(cn));
        measurementChecks();
    }
    return 0;
}
