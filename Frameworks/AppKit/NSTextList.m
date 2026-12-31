/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSTextList.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSException.h>
#import <Foundation/NSCoder.h>

static NSString *EdenTextListDecimal(NSInteger number) {
    return [NSString stringWithFormat:@"%ld", (long)number];
}

static NSString *EdenTextListRoman(NSInteger number, BOOL uppercase) {
    if (number <= 0)
        return EdenTextListDecimal(number);
    static const int values[] = { 1000, 900, 500, 400, 100, 90,
                                  50,   40,  10,  9,   5,   4,
                                  1 };
    static const char *symbols[] = { "m", "cm", "d", "cd", "c", "xc",
                                     "l", "xl", "x", "ix", "v", "iv",
                                     "i" };
    NSMutableString *result = [NSMutableString string];
    NSUInteger i;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        while (number >= values[i]) {
            NSString *part = [NSString stringWithUTF8String:symbols[i]];
            [result appendString:(uppercase ? [part uppercaseString] : part)];
            number -= values[i];
        }
    }
    return result;
}

static NSString *EdenTextListAlpha(NSInteger number, BOOL uppercase) {
    if (number <= 0)
        return EdenTextListDecimal(number);
    unichar base = uppercase ? 'A' : 'a';
    unichar character = (unichar)(base + ((number - 1) % 26));
    return [NSString stringWithCharacters:&character length:1];
}

static NSString *EdenTextListSpecifier(NSString *format) {
    if (format == nil)
        return nil;
    NSRange open = [format rangeOfString:@"{"];
    if (open.location == NSNotFound)
        return nil;
    NSRange rest = NSMakeRange(open.location + 1,
                               [format length] - open.location - 1);
    NSRange close = [format rangeOfString:@"}" options:0 range:rest];
    if (close.location == NSNotFound)
        return nil;
    return [format substringWithRange:NSMakeRange(open.location + 1,
                                                 close.location - open.location - 1)];
}

static BOOL EdenTextListSpecifierIsOrdered(NSString *specifier) {
    return [specifier isEqualToString:@"decimal"] ||
           [specifier isEqualToString:@"decimal-leading-zero"] ||
           [specifier isEqualToString:@"lower-alpha"] ||
           [specifier isEqualToString:@"upper-alpha"] ||
           [specifier isEqualToString:@"lower-latin"] ||
           [specifier isEqualToString:@"upper-latin"] ||
           [specifier isEqualToString:@"lower-roman"] ||
           [specifier isEqualToString:@"upper-roman"] ||
           [specifier isEqualToString:@"lower-hex"] ||
           [specifier isEqualToString:@"upper-hex"] ||
           [specifier isEqualToString:@"octal"];
}

static NSString *EdenTextListOctal(NSInteger number) {
    if (number == 0)
        return @"0";
    BOOL negative = number < 0;
    unsigned long long value = negative ? (unsigned long long)(-number)
                                        : (unsigned long long)number;
    char buffer[32];
    char *end = buffer + sizeof(buffer) - 1;
    *end = '\0';
    while (value > 0) {
        *--end = (char)('0' + (value % 8));
        value /= 8;
    }
    if (negative)
        *--end = '-';
    return [NSString stringWithUTF8String:end];
}

static NSString *EdenTextListToken(NSString *specifier, NSInteger number) {
    if ([specifier isEqualToString:@"lower-roman"])
        return EdenTextListRoman(number, NO);
    if ([specifier isEqualToString:@"upper-roman"])
        return EdenTextListRoman(number, YES);
    if ([specifier isEqualToString:@"lower-alpha"] ||
        [specifier isEqualToString:@"lower-latin"])
        return EdenTextListAlpha(number, NO);
    if ([specifier isEqualToString:@"upper-alpha"] ||
        [specifier isEqualToString:@"upper-latin"])
        return EdenTextListAlpha(number, YES);
    if ([specifier isEqualToString:@"decimal-leading-zero"])
        return [NSString stringWithFormat:@"%02ld", (long)number];
    if ([specifier isEqualToString:@"octal"])
        return EdenTextListOctal(number);
    if ([specifier isEqualToString:@"disc"])
        return @"\u2022";
    if ([specifier isEqualToString:@"hyphen"])
        return @"\u2043";
    if ([specifier isEqualToString:@"box"])
        return @"\u25ab";
    if ([specifier isEqualToString:@"check"])
        return @"\u2713";
    if ([specifier isEqualToString:@"circle"])
        return @"\u25e6";
    if ([specifier isEqualToString:@"diamond"])
        return @"\u25c6";
    if ([specifier isEqualToString:@"square"])
        return @"\u25aa";
    return EdenTextListDecimal(number);
}

@implementation NSTextList

- (id)initWithMarkerFormat:(NSString *)format
                options:(NSTextListOptions)options
     startingItemNumber:(NSInteger)startingItemNumber {
    self = [super init];
    if (self == nil)
        return nil;
    if (format == nil) {
        [self release];
        return nil;
    }
    _markerFormat = [format copy];
    _options = options;
    _startingItemNumber = startingItemNumber;
    return self;
}

- (id)initWithMarkerFormat:(NSString *)format options:(NSTextListOptions)options {
    return [self initWithMarkerFormat:format
                              options:options
                   startingItemNumber:1];
}

- (id)initWithCoder:(NSCoder *)coder {
    NSString *format = [coder decodeObjectForKey:@"NSTextListMarkerFormat"];
    if (format == nil)
        format = @"";
    NSTextListOptions options = (NSTextListOptions)[coder decodeIntegerForKey:@"NSTextListOptions"];
    NSInteger start = [coder decodeIntegerForKey:@"NSTextListStartingItemNumber"];
    return [self initWithMarkerFormat:format
                              options:options
                   startingItemNumber:start];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:(_markerFormat ?: @"")
                 forKey:@"NSTextListMarkerFormat"];
    [coder encodeInteger:(NSInteger)_options forKey:@"NSTextListOptions"];
    [coder encodeInteger:_startingItemNumber
                  forKey:@"NSTextListStartingItemNumber"];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)dealloc {
    [_markerFormat release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone]
        initWithMarkerFormat:_markerFormat
                     options:_options
          startingItemNumber:_startingItemNumber];
}

- (NSString *)markerFormat {
    return _markerFormat;
}

- (NSTextListOptions)options {
    return _options;
}

- (NSTextListOptions)listOptions {
    return _options;
}

- (NSInteger)startingItemNumber {
    return _startingItemNumber;
}

- (void)setStartingItemNumber:(NSInteger)startingItemNumber {
    _startingItemNumber = startingItemNumber;
}

- (BOOL)isOrdered {
    NSString *specifier = EdenTextListSpecifier(_markerFormat);
    return specifier != nil && EdenTextListSpecifierIsOrdered(specifier);
}

- (NSString *)markerForItemNumber:(NSInteger)index {
    NSString *format = _markerFormat ?: @"";
    NSRange open = [format rangeOfString:@"{"];
    if (open.location == NSNotFound)
        return format;
    NSRange rest = NSMakeRange(open.location + 1,
                               [format length] - open.location - 1);
    NSRange close = [format rangeOfString:@"}" options:0 range:rest];
    if (close.location == NSNotFound)
        return format;
    NSString *prefix = [format substringToIndex:open.location];
    NSString *specifier = [format substringWithRange:NSMakeRange(
        open.location + 1, close.location - open.location - 1)];
    NSString *suffix = [format substringFromIndex:close.location + 1];
    return [NSString stringWithFormat:@"%@%@%@", prefix,
                                       EdenTextListToken(specifier, index),
                                       suffix];
}

@end
