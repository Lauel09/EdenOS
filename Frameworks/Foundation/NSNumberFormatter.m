/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#include <string.h>
#include <math.h>

#import <Foundation/NSString.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSScanner.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSAttributedString.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSException.h>
#import <Foundation/NSError.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSStringFormatter.h>
#import "NSString_unicodePtr.h"
// Apple's NSNumberFormatter is backed by CFNumberFormatter (ICU).  Use it for
// the 10.4-style paths: the hand-rolled formatter had no style defaults, so
// decimal/percent/scientific all printed a plain integer.
// Host probe: X5-fprobe S3_num_dec / S3_num_pct / S3_num_sci.
#import <CoreFoundation/CoreFoundation.h>
#include <os/lock.h>
#include <unicode/unum.h>
#include <unicode/ustring.h>

#define NSNumberFormatterThousandSeparator 	','
#define NSNumberFormatterDecimalSeparator 	'.'
#define NSNumberFormatterPlaceholder		'#'
#define NSNumberFormatterSpace			'_'
#define NSNumberFormatterCurrency		'$'

#define NF_MARK_DIRTY() do { \
   os_unfair_lock_lock(&_nfLock); \
   _nfDirty = YES; \
   os_unfair_lock_unlock(&_nfLock); \
} while (0)

@implementation NSNumberFormatter {
   os_unfair_lock _nfLock;
   CFNumberFormatterRef _cachedCF;
   UNumberFormat *_cachedUNum;
   BOOL _nfDirty;
}

static NSNumberFormatterBehavior _defaultFormatterBehavior=NSNumberFormatterBehavior10_4;

+(NSNumberFormatterBehavior)defaultFormatterBehavior {
   return _defaultFormatterBehavior;
}

+(void)setDefaultFormatterBehavior:(NSNumberFormatterBehavior)value {
   if(value==NSNumberFormatterBehaviorDefault)
    _defaultFormatterBehavior=NSNumberFormatterBehavior10_4;
   else
    _defaultFormatterBehavior=value;
}

-init {
   self = [super init];
   if (!self) return nil;
   _nfLock = OS_UNFAIR_LOCK_INIT;
   _cachedCF = NULL;
   _cachedUNum = NULL;
   _nfDirty = YES;
   _behavior=_defaultFormatterBehavior;
   _numberStyle=NSNumberFormatterNoStyle;

    _locale= [[NSLocale currentLocale] retain];
    
    _thousandSeparator = [[_locale objectForKey:NSLocaleGroupingSeparator] retain];
    _decimalSeparator = [[_locale objectForKey:NSLocaleDecimalSeparator] retain];
   _attributedStringForNil=[[NSAttributedString allocWithZone:NULL] initWithString:@"(null)"];
   _attributedStringForNotANumber=[[NSAttributedString allocWithZone:NULL] initWithString:@"NaN"];
   _attributedStringForZero=[[NSAttributedString allocWithZone:NULL] initWithString:@"0.0"];
   _allowsFloats = YES;

   return self;
}

/*
 * The format string (on 10.4 - which Cocotron currently supports) follows this standard: http://unicode.org/reports/tr35/tr35-4.html#Number_Format_Patterns
 * The parser isn't handling every option in the string but at least the common things such as: [prefix] #,##0.### [suffix]
 *
 */


static void extractFormat(NSString *format,
                          NSString **prefix, NSString **suffix,
                          NSUInteger *minimumIntegerDigitsp, NSUInteger *maximumIntegerDigitsp,
                          NSUInteger *minimumFractionDigitsp, NSUInteger *maximumFractionDigitsp,
                          NSUInteger *groupingSizep, NSUInteger *secondaryGroupingSizep)
{
    NSUInteger length = [format length];
    NSUInteger prefixLength = 0;
    NSUInteger suffixLength = 0;

    NSUInteger groupingSize = 0;
    NSUInteger secondaryGroupingSize = 0;

    unichar buffer[length];
    unichar prefixBuffer[length], suffixBuffer[length];

    enum {
        STATE_PREFIX,
        STATE_INTEGER,
        STATE_FRACTION,
        STATE_SUFFIX,
    } state = STATE_PREFIX;

    NSUInteger minimumIntegerDigits, maximumIntegerDigits, minimumFractionDigits, maximumFractionDigits;
    minimumIntegerDigits = 0;
    maximumIntegerDigits = 0;
    minimumFractionDigits = 0;
    maximumFractionDigits = 0;

    BOOL foundPrimaryGrouping = NO;

    [format getCharacters:buffer];

    NSInteger i = 0;
    for (i = 0; i < length; i++) {
        unichar code = buffer[i];

        switch (state) {

            case STATE_PREFIX:
                // Looking for non-numeric chars leading off the format - stop when we find a 0 or a # or a '.'
                if (code == '.') {
                    state = STATE_FRACTION;
                } else if (code == '#' || code == '0') {// starting off with a hash or a 0
                    state = STATE_INTEGER;
                    i--; // step back so we can process these chars in the right state
                } else {
                    // Suck up chars into the prefix
                    prefixBuffer[prefixLength++] = code;
                }
                break;
            case STATE_INTEGER:
                if (code == '.') {
                    state = STATE_FRACTION;
                    // No need to step back - the '.' just marks the separation
                } else if (code == '#') {
                    if (foundPrimaryGrouping) {
                        groupingSize++;
                    }
                    maximumIntegerDigits++;
                } else if (code == '0') {
                    if (foundPrimaryGrouping) {
                        groupingSize++;
                    }
                    minimumIntegerDigits++;
                    maximumIntegerDigits++;
                } else if (code == ',') {
                    if (foundPrimaryGrouping == NO) {
                        foundPrimaryGrouping = YES;
                    } else {
                        secondaryGroupingSize = groupingSize;
                        groupingSize = 0;
                    }
                } else {
                    // Anything we don't recognize means we're into the suffix part
                    state = STATE_SUFFIX;
                    i--;
                }
                break;
            case STATE_FRACTION:
                if (code == '#') {
                   maximumFractionDigits++;
                } else if (code == '0') {
                    minimumFractionDigits++;
                    maximumFractionDigits++;
                } else {
                    state = STATE_SUFFIX;
                    i--; // and step back one to catch the contents
                }
                break;
            case STATE_SUFFIX:
                suffixBuffer[suffixLength++] = code;
                break;
        }
    }

    // Update all valud the parameters
    if (minimumIntegerDigitsp != NULL) {
        *minimumIntegerDigitsp = minimumIntegerDigits;
    }

    if (maximumIntegerDigitsp != NULL) {
        *maximumIntegerDigitsp = maximumIntegerDigits;
    }

    if (minimumFractionDigitsp != NULL) {
        *minimumFractionDigitsp = minimumFractionDigits;
    }

    if (maximumFractionDigitsp != NULL) {
        *maximumFractionDigitsp = maximumFractionDigits;
    }

    if (groupingSizep != NULL) {
        *groupingSizep = groupingSize;
    }

    if (secondaryGroupingSizep != NULL) {
        *secondaryGroupingSizep = secondaryGroupingSize;
    }

    if (prefixLength > 0) {
     *prefix = [[NSString allocWithZone: NULL] initWithCharacters: prefixBuffer length: prefixLength];
    }

    if (suffixLength > 0) {
        *suffix = [[NSString allocWithZone: NULL] initWithCharacters: suffixBuffer length: suffixLength];
    }
}


-(void)extractFromPositiveFormat {
   if([_positiveFormat length]){

    [_positivePrefix release];
    _positivePrefix=nil;
    [_positiveSuffix release];
    _positiveSuffix=nil;

    extractFormat(_positiveFormat, &_positivePrefix, &_positiveSuffix,
				  &_minimumIntegerDigits, &_maximumIntegerDigits,
				  &_minimumFractionDigits, &_maximumFractionDigits,
				  &_groupingSize,&_secondaryGroupingSize);
	_customMaximumFractionDigits = YES;
   }
}

-(void)extractFromNegativeFormat {
   if([_negativeFormat length]){

    [_negativePrefix release];
    _negativePrefix=nil;
    [_negativeSuffix release];
    _negativeSuffix=nil;

    extractFormat(_negativeFormat, &_negativePrefix, &_negativeSuffix, NULL, NULL, NULL, NULL, NULL, NULL);
	   if ([_negativePrefix isEqualToString: @"-"]) {
		   // That's not a very interesting prefix...
		   [_negativePrefix release];
		   _negativePrefix = nil;
	   }
   }
}

-initWithCoder:(NSCoder*)coder {
   self = [super initWithCoder:coder];
   if (!self) return nil;
   _nfLock = OS_UNFAIR_LOCK_INIT;
   _cachedCF = NULL;
   _cachedUNum = NULL;
   _nfDirty = YES;

   if([coder allowsKeyedCoding]){
    NSDictionary *attributes=[coder decodeObjectForKey:@"NS.attributes"];
    id check;

    if((check=[attributes objectForKey:@"formatterBehavior"])!=nil)
     _behavior=[check integerValue];
    if((check=[attributes objectForKey:@"numberStyle"])!=nil)
     _numberStyle=[check integerValue];
    if((check=[attributes objectForKey:@"formatWidth"])!=nil)
     _formatWidth=[check integerValue];
    _locale=[[attributes objectForKey:@"locale"] copy];
    _multiplier=[[attributes objectForKey:@"multiplier"] copy];
    if((check=[attributes objectForKey:@"allowsFloats"])!=nil)
     _allowsFloats=[check boolValue];
    if((check=[attributes objectForKey:@"alwaysShowsDecimalSeparator"])!=nil)
     _alwaysShowsDecimalSeparator=[check boolValue];
    if((check=[attributes objectForKey:@"lenient"])!=nil)
     _isLenient=[check boolValue];
    _isPartialStringValidationEnabled=NO; // not editable in IB
    if((check=[attributes objectForKey:@"generatesDecimalNumbers"])!=nil)
     _generatesDecimalNumbers=[check boolValue];
    if((check=[attributes objectForKey:@"usesGroupingSeparator"])!=nil)
     _usesGroupingSeparator=[check boolValue];
    _usesSignificantDigits=NO; // not editable in IB

    if((check=[attributes objectForKey:@"minimumIntegerDigits"])!=nil)
     _minimumIntegerDigits=[check integerValue];
    if((check=[attributes objectForKey:@"minimumFractionDigits"])!=nil)
     _minimumFractionDigits=[check integerValue];
    _minimumSignificantDigits=0;

    if((check=[attributes objectForKey:@"maximumIntegerDigits"])!=nil)
     _maximumIntegerDigits=[check integerValue];
    if((check=[attributes objectForKey:@"maximumFractionDigits"])!=nil){
     _customMaximumFractionDigits=YES;
     _maximumFractionDigits=[check integerValue];
    }
    _maximumSignificantDigits=0;

    _minimum=[[attributes objectForKey:@"minimum"] copy];
    _maximum=[[attributes objectForKey:@"maximum"] copy];

     _nilSymbol=[[attributes objectForKey:@"nilSymbol"] copy];
     _notANumberSymbol=[[attributes objectForKey:@"notANumberSymbol"] copy];
     _zeroSymbol=[[attributes objectForKey:@"zeroSymbol"] copy];
    _plusSign=[[attributes objectForKey:@"plusSign"] copy];
    _minusSign=[[attributes objectForKey:@"minusSign"] copy];

    _negativePrefix=[[attributes objectForKey:@"negativePrefix"] copy];
    _negativeSuffix=[[attributes objectForKey:@"negativeSuffix"] copy];
    _positivePrefix=[[attributes objectForKey:@"positivePrefix"] copy];
    _positiveSuffix=[[attributes objectForKey:@"positiveSuffix"] copy];
    _negativeInfinitySymbol=[[attributes objectForKey:@"negativeInfinitySymbol"] copy];
    _positiveInfinitySymbol=[[attributes objectForKey:@"positiveInfinitySymbol"] copy];

    _decimalSeparator=[[attributes objectForKey:@"decimalSeparator"] copy];
    _exponentSymbol=[[attributes objectForKey:@"exponentSymbol"] copy];
    _currencyCode=[[attributes objectForKey:@"currencyCode"] copy];
    _currencySymbol=[[attributes objectForKey:@"currencySymbol"] copy];
    _internationalCurrencySymbol=[[attributes objectForKey:@"internationalCurrencySymbol"] copy];
    _currencyDecimalSeparator=[[attributes objectForKey:@"currencyDecimalSeparator"] copy];
    _currencyGroupingSeparator=[[attributes objectForKey:@"currencyGroupingSeparator"] copy];
    _groupingSeparator=[[attributes objectForKey:@"groupingSeparator"] copy];
    _groupingSize=[[attributes objectForKey:@"groupingSize"] integerValue];
    _secondaryGroupingSize=[[attributes objectForKey:@"secondaryGroupingSize"] integerValue];
    _paddingCharacter=[[attributes objectForKey:@"paddingCharacter"] copy];
    _paddingPosition=[[attributes objectForKey:@"paddingPosition"] integerValue];

    _percentSymbol=[[attributes objectForKey:@"percentSymbol"] copy];
    _perMillSymbol=[[attributes objectForKey:@"perMillSymbol"] copy];
    _roundingIncrement=[[attributes objectForKey:@"roundingIncrement"] copy];
    _roundingMode=[[attributes objectForKey:@"roundingMode"] integerValue];

    _positiveFormat=[[attributes objectForKey:@"positiveFormat"] copy];
    _negativeFormat=[[attributes objectForKey:@"negativeFormat"] copy];

    [self extractFromPositiveFormat];
    [self extractFromNegativeFormat];

    _textAttributesForPositiveValues=nil;
    _textAttributesForNegativeValues=nil;
    _textAttributesForNegativeInfinity=nil;
    _textAttributesForNil=nil;
    _textAttributesForNotANumber=nil;
    _textAttributesForPositiveInfinity=nil;
    _textAttributesForZero=nil;

// 10.0, these need to be stored separately
#if 0
    _nilSymbol=[[coder decodeObjectForKey:@"NS.nil"] copy];
    _zeroSymbol=[[coder decodeObjectForKey:@"NS.zero"] copy];

    _positiveFormat=[[coder decodeObjectForKey:@"NS.positiveformat"] copy];
    _negativeFormat=[[coder decodeObjectForKey:@"NS.negativeformat"] copy];
    _textAttributesForPositiveValues=[[coder decodeObjectForKey:@"NS.positiveattrs"] copy]
    _textAttributesForNegativeValues=[[coder decodeObjectForKey:@"NS.negativeattrs"] copy]

    _decimalSeparator=[[coder decodeObjectForKey:@"NS.decimal"] copy];
    _thousandSeparator=[[coder decodeObjectForKey:@"NS.thousand"] copy];
    _hasThousandSeparators=[coder decodeBoolForKey:@"NS.hasthousands"];
    _allowsFloats=[coder decodeBoolForKey:@"NS.allowsfloats"];
    _localizesFormat=[coder decodeBoolForKey:@"NS.localized"];
#endif
   }

	return self;
}

-(void)dealloc {
    os_unfair_lock_lock(&_nfLock);
    if (_cachedCF != NULL) {
       CFRelease(_cachedCF);
       _cachedCF = NULL;
    }
    if (_cachedUNum != NULL) {
       unum_close(_cachedUNum);
       _cachedUNum = NULL;
    }
    os_unfair_lock_unlock(&_nfLock);
    
    [_locale release];
    [_multiplier release];
    
    [_minimum release];
    [_maximum release];
    
    [_nilSymbol release];
    [_notANumberSymbol release];
    [_zeroSymbol release];
    [_plusSign release];
    [_minusSign release];
    [_negativePrefix release];
    [_negativeSuffix release];
    [_positivePrefix release];
    [_positiveSuffix release];
    [_negativeInfinitySymbol release];
    [_positiveInfinitySymbol release];
    
    [_decimalSeparator release];
    [_exponentSymbol release];
    [_currencyCode release];
    [_currencySymbol release];
    [_internationalCurrencySymbol release];
    [_currencyDecimalSeparator release];
    [_currencyGroupingSeparator release];
    [_groupingSeparator release];
    [_paddingCharacter release];
    [_percentSymbol release];
    [_perMillSymbol release];
    [_roundingIncrement release];
    [_positiveFormat release];
    [_negativeFormat release];
    [_textAttributesForPositiveValues release];
    [_textAttributesForNegativeValues release];
    [_textAttributesForNegativeInfinity release];
    [_textAttributesForNil release];
    [_textAttributesForNotANumber release];
    [_textAttributesForPositiveInfinity release];
    [_textAttributesForZero release];
    
    [_attributedStringForNil release];
    [_attributedStringForNotANumber release];
    [_attributedStringForZero release];
    [_roundingBehavior release];
    [_thousandSeparator release];
    
   [super dealloc];
}

-(NSNumberFormatterBehavior)formatterBehavior {
   return _behavior;
}

-(NSNumberFormatterStyle)numberStyle {
   return _numberStyle;
}

-(NSString *)format {
   return [NSString stringWithFormat:@"%@;%@;%@", _positiveFormat, _attributedStringForZero, _negativeFormat];
}

-(NSUInteger)formatWidth {
   return _formatWidth;
}

-(NSLocale *)locale {
   return _locale;
}

-(NSNumber *)multiplier {
   if(_multiplier==nil){

    if(_numberStyle==NSNumberFormatterPercentStyle)
     return [NSNumber numberWithInt:100];
}

   return _multiplier;
}

-(BOOL)allowsFloats {
   return _allowsFloats;
}

-(BOOL)localizesFormat {
   return _localizesFormat;
}

-(BOOL)hasThousandSeparators {
   return _hasThousandSeparators;
}

-(BOOL)alwaysShowsDecimalSeparator {
   return _alwaysShowsDecimalSeparator;
}

-(BOOL)isLenient {
   return _isLenient;
}

-(BOOL)isPartialStringValidationEnabled {
   return _isPartialStringValidationEnabled;
}

-(BOOL)generatesDecimalNumbers {
   return _generatesDecimalNumbers;
}

-(BOOL)usesGroupingSeparator {
   if(_customUsesGroupingSeparator)
    return _usesGroupingSeparator;
   id v=[self _cfDefaultProperty:kCFNumberFormatterUseGroupingSeparator];
   return v ? [v boolValue] : NO;
}

-(BOOL)usesSignificantDigits {
   return _usesSignificantDigits;
}

-(NSUInteger)minimumIntegerDigits {
   if(_customMinimumIntegerDigits)
    return _minimumIntegerDigits;
   id v=[self _cfDefaultProperty:kCFNumberFormatterMinIntegerDigits];
   return v ? [v unsignedIntValue] : 1;
}

-(NSUInteger)minimumFractionDigits {
   if(_customMinimumFractionDigits)
    return _minimumFractionDigits;
   id v=[self _cfDefaultProperty:kCFNumberFormatterMinFractionDigits];
   if(v)
    return [v unsignedIntValue];
   switch(_numberStyle){
    case NSNumberFormatterCurrencyStyle:
    case NSNumberFormatterCurrencyISOCodeStyle:
    case NSNumberFormatterCurrencyPluralStyle:
    case NSNumberFormatterCurrencyAccountingStyle:
     return 2;
    default:
     return 0;
   }
}

-(NSUInteger)minimumSignificantDigits {
   return _minimumSignificantDigits;
}

-(NSUInteger)maximumIntegerDigits {
   if(_customMaximumIntegerDigits)
    return _maximumIntegerDigits;
   id v=[self _cfDefaultProperty:kCFNumberFormatterMaxIntegerDigits];
   return v ? [v unsignedIntValue] : 2000000000;
}

-(NSUInteger)maximumFractionDigits {
   if(_customMaximumFractionDigits)
    return _maximumFractionDigits;
   id v=[self _cfDefaultProperty:kCFNumberFormatterMaxFractionDigits];
   if(v)
    return [v unsignedIntValue];
   if(_numberStyle==NSNumberFormatterDecimalStyle)
    return 3;
   if(_numberStyle==NSNumberFormatterCurrencyStyle||_numberStyle==NSNumberFormatterCurrencyISOCodeStyle||_numberStyle==NSNumberFormatterCurrencyPluralStyle||_numberStyle==NSNumberFormatterCurrencyAccountingStyle)
    return 2;
   return 0;
}

-(NSUInteger)maximumSignificantDigits {
   return _maximumSignificantDigits;
}

-(NSNumber *)minimum {
   return _minimum;
}

-(NSNumber *)maximum {
   return _maximum;
}

-(NSString *)nilSymbol {
   return _nilSymbol;
}

-(NSString *)notANumberSymbol {
   if(_notANumberSymbol==nil)
    return @"NaN";

   return _notANumberSymbol;
}

-(NSString *)zeroSymbol {
   return _zeroSymbol;
}

-(NSString *)plusSign {
   return _plusSign;
}

-(NSString *)minusSign {
   return _minusSign;
}

-(NSString *)negativePrefix {
   if(_negativePrefix==nil)
    return @"";

   return _negativePrefix;
}

-(NSString *)negativeSuffix {
// Suffixes return the percent symbol if specified

   if(_negativeSuffix==nil){

    if(_numberStyle==NSNumberFormatterPercentStyle)
     return [self percentSymbol];

    return @"";
}

   return _negativeSuffix;
}

-(NSString *)positivePrefix {
   if(_positivePrefix==nil)
    return @"";

   return _positivePrefix;
}

-(NSString *)positiveSuffix {
// Suffixes return the percent symbol if specified

   if(_positiveSuffix==nil){

    if(_numberStyle==NSNumberFormatterPercentStyle)
     return [self percentSymbol];

    return @"";
}

   return _positiveSuffix;
}

-(NSString *)negativeInfinitySymbol {
   return _negativeInfinitySymbol;
}

-(NSString *)positiveInfinitySymbol {
   return _positiveInfinitySymbol;
}

-(NSString *)thousandSeparator {
   return _thousandSeparator;
}

-(NSString *)decimalSeparator {
   if(_numberStyle==NSNumberFormatterSpellOutStyle)
    return nil;
   if(_customDecimalSeparator && _decimalSeparator!=nil)
    return _decimalSeparator;
   if([_locale respondsToSelector:@selector(objectForKey:)]){
    NSString *check=[_locale objectForKey:NSLocaleDecimalSeparator];
    if(check!=nil)
     return check;
   }
   return _decimalSeparator ? _decimalSeparator : @".";
}

-(NSString *)exponentSymbol {
   return _exponentSymbol;
}

-(NSString *)currencyCode {
   return _currencyCode;
}

-(NSString *)currencySymbol {
   return _currencySymbol;
}

-(NSString *)internationalCurrencySymbol {
   return _internationalCurrencySymbol;
}

-(NSString *)currencyDecimalSeparator {
   return _currencyDecimalSeparator;
}

-(NSString *)currencyGroupingSeparator {
   return _currencyGroupingSeparator;
}

-(NSString *)groupingSeparator {
   if(_numberStyle==NSNumberFormatterSpellOutStyle)
    return nil;
   if(_groupingSeparator==nil){
    NSString *check=[_locale objectForKey:NSLocaleGroupingSeparator];

    if(check!=nil)
     return check;

    return @",";
}

   return _groupingSeparator;
}

-(NSUInteger)groupingSize {
   return _groupingSize;
}

-(NSUInteger)secondaryGroupingSize {
   return _secondaryGroupingSize;
}

-(NSString *)paddingCharacter {
   return _paddingCharacter;
}

-(NSNumberFormatterPadPosition)paddingPosition {
   return _paddingPosition;
}

-(NSString *)percentSymbol {
   if(_percentSymbol==nil)
    return @"%";

   return _percentSymbol;
}

-(NSString *)perMillSymbol {
   return _perMillSymbol;
}

-(NSDecimalNumberHandler *)roundingBehavior {
   return _roundingBehavior;
}

-(NSNumber *)roundingIncrement {
   return _roundingIncrement;
}

-(NSNumberFormatterRoundingMode)roundingMode {
   return _roundingMode;
}

-(NSString *)positiveFormat {
   return _positiveFormat;
}

-(NSString *)negativeFormat {
   return _negativeFormat;
}

-(NSDictionary *)textAttributesForPositiveValues {
   return _textAttributesForPositiveValues;
}

-(NSDictionary *)textAttributesForNegativeValues {
   return _textAttributesForNegativeValues;
}

-(NSAttributedString *)attributedStringForNil {
   return _attributedStringForNil;
}

-(NSAttributedString *)attributedStringForNotANumber {
   return _attributedStringForNotANumber;
}

-(NSAttributedString *)attributedStringForZero {
   return _attributedStringForZero;
}

-(NSDictionary *)textAttributesForNegativeInfinity {
   return _textAttributesForNegativeInfinity;
}

-(NSDictionary *)textAttributesForNil {
   return _textAttributesForNil;
}

-(NSDictionary *)textAttributesForNotANumber {
   return _textAttributesForNotANumber;
}

-(NSDictionary *)textAttributesForPositiveInfinity {
   return _textAttributesForPositiveInfinity;
}

-(NSDictionary *)textAttributesForZero {
   return _textAttributesForZero;
}

-(void)setFormat:(NSString *)format {
   NSArray *formatStrings = [format componentsSeparatedByString:@";"];

   [_positiveFormat release];
   _positiveFormat = [[formatStrings objectAtIndex:0] copy];

   [_negativeFormat release];
   if ([formatStrings count] == 3) {
      _negativeFormat = [[formatStrings objectAtIndex:2] copy];
      [_attributedStringForZero release];
      _attributedStringForZero = [[NSAttributedString allocWithZone:NULL] initWithString:[formatStrings objectAtIndex:1]
         attributes:[NSDictionary dictionary]];
   }
   else if ([formatStrings count] == 2)
      _negativeFormat = [[formatStrings objectAtIndex:1] copy];
   else
      _negativeFormat = [[NSString stringWithFormat:@"-%@", _positiveFormat] copy];

   if ([format rangeOfString:@","].location != NSNotFound ||
      (_thousandSeparator != nil && [format rangeOfString:_thousandSeparator].location != NSNotFound))
      [self setHasThousandSeparators:YES];
   [self extractFromPositiveFormat];
   [self extractFromNegativeFormat];
   NF_MARK_DIRTY();
}

-(void)setAllowsFloats:(BOOL)flag {
   _allowsFloats = flag;
   NF_MARK_DIRTY();
}

-(void)setLocalizesFormat:(BOOL)flag {
   _localizesFormat = flag;
   NF_MARK_DIRTY();
}

-(void)setCurrencyCode:(NSString *)value {
   value=[value copy];
   [_currencyCode release];
   _currencyCode=value;
   NF_MARK_DIRTY();
}

-(void)setCurrencyDecimalSeparator:(NSString *)value {
   value=[value copy];
   [_currencyDecimalSeparator release];
   _currencyDecimalSeparator=value;
   NF_MARK_DIRTY();
}

-(void)setCurrencyGroupingSeparator:(NSString *)value {
   value=[value copy];
   [_currencyGroupingSeparator release];
   _currencyGroupingSeparator=value;
   NF_MARK_DIRTY();
}

-(void)setCurrencySymbol:(NSString *)value {
   value=[value copy];
   [_currencySymbol release];
   _currencySymbol=value;
   NF_MARK_DIRTY();
}

-(void)setDecimalSeparator:(NSString *)value {
   os_unfair_lock_lock(&_nfLock);
   _customDecimalSeparator=YES;
   NSString *old=_decimalSeparator;
   _decimalSeparator=[value copy];
   _nfDirty=YES;
   os_unfair_lock_unlock(&_nfLock);
   [old release];
}

-(void)setExponentSymbol:(NSString *)value {
   value=[value copy];
   [_exponentSymbol release];
   _exponentSymbol=value;
   NF_MARK_DIRTY();
}

-(void)setFormatterBehavior:(NSNumberFormatterBehavior)value {
   _behavior=value;
   NF_MARK_DIRTY();
}

-(void)setFormatWidth:(NSUInteger)value {
   _customFormatWidth=YES;
   _formatWidth=value;
   NF_MARK_DIRTY();
}

-(void)setGeneratesDecimalNumbers:(BOOL)value {
   _generatesDecimalNumbers=value;
}

-(void)setGroupingSeparator:(NSString *)value {
   value=[value copy];
   [_groupingSeparator release];
   _groupingSeparator=value;
   NF_MARK_DIRTY();
}

-(void)setGroupingSize:(NSUInteger)value {
   _customGroupingSize=YES;
   _groupingSize=value;
   NF_MARK_DIRTY();
}

-(void)setInternationalCurrencySymbol:(NSString *)value {
   value=[value copy];
   [_internationalCurrencySymbol release];
   _internationalCurrencySymbol=value;
   NF_MARK_DIRTY();
}

-(void)setLenient:(BOOL)value {
   _isLenient=value;
   NF_MARK_DIRTY();
}

-(void)setLocale:(NSLocale *)value {
   os_unfair_lock_lock(&_nfLock);
   NSLocale *old=_locale;
   _locale=[value copy];
   _nfDirty=YES;
   os_unfair_lock_unlock(&_nfLock);
   [old release];
}

-(void)setMaximumFractionDigits:(NSUInteger)value {
   os_unfair_lock_lock(&_nfLock);
   _customMaximumFractionDigits=YES;
   _maximumFractionDigits=value;
   if(_minimumFractionDigits>value){
    _minimumFractionDigits=value;
    _customMinimumFractionDigits=YES;
   }
   _nfDirty=YES;
   os_unfair_lock_unlock(&_nfLock);
}

-(void)setMaximumIntegerDigits:(NSUInteger)value {
   _customMaximumIntegerDigits=YES;
   _maximumIntegerDigits=value;
   NF_MARK_DIRTY();
}

-(void)setMaximumSignificantDigits:(NSUInteger)value {
   _maximumSignificantDigits=value;
   NF_MARK_DIRTY();
}

-(void)setMinimum:(NSNumber *)value {
   value=[value copy];
   [_minimum release];
   _minimum=value;
}

-(void)setMaximum:(NSNumber *)value {
   value=[value copy];
   [_maximum release];
   _maximum=value;
}

-(void)setMinimumFractionDigits:(NSUInteger)value {
   _customMinimumFractionDigits=YES;
   _minimumFractionDigits=value;
   if(_maximumFractionDigits<value){
    _maximumFractionDigits=value;
    _customMaximumFractionDigits=YES;
   }
   NF_MARK_DIRTY();
}

-(void)setMinimumIntegerDigits:(NSUInteger)value {
   _customMinimumIntegerDigits=YES;
   _minimumIntegerDigits=value;
   NF_MARK_DIRTY();
}

-(void)setMinimumSignificantDigits:(NSUInteger)value {
   _minimumSignificantDigits=value;
   NF_MARK_DIRTY();
}

-(void)setMinusSign:(NSString *)value {
   value=[value copy];
   [_minusSign release];
   _minusSign=value;
   NF_MARK_DIRTY();
}

-(void)setMultiplier:(NSNumber *)value {
   value=[value copy];
   [_multiplier release];
   _multiplier=value;
   NF_MARK_DIRTY();
}

-(void)setNegativeInfinitySymbol:(NSString *)value {
   value=[value copy];
   [_negativeInfinitySymbol release];
   _negativeInfinitySymbol=value;
   NF_MARK_DIRTY();
}

-(void)setNegativePrefix:(NSString *)value {
   value=[value copy];
   [_negativePrefix release];
   _negativePrefix=value;
   NF_MARK_DIRTY();
}

-(void)setNegativeSuffix:(NSString *)value {
   value=[value copy];
   [_negativeSuffix release];
   _negativeSuffix=value;
   NF_MARK_DIRTY();
}

-(void)setNilSymbol:(NSString *)value {
   value=[value copy];
   [_nilSymbol release];
   _nilSymbol=value;
}

-(void)setNotANumberSymbol:(NSString *)value {
   value=[value copy];
   [_notANumberSymbol release];
   _notANumberSymbol=value;
}

-(void)setNumberStyle:(NSNumberFormatterStyle)value {
   os_unfair_lock_lock(&_nfLock);
   _numberStyle=value;
   _nfDirty=YES;
   os_unfair_lock_unlock(&_nfLock);
}

-(void)setPaddingCharacter:(NSString *)value {
   value=[value copy];
   [_paddingCharacter release];
   _paddingCharacter=value;
   NF_MARK_DIRTY();
}

-(void)setPaddingPosition:(NSNumberFormatterPadPosition)value {
   _paddingPosition=value;
   NF_MARK_DIRTY();
}

-(void)setPartialStringValidationEnabled:(BOOL)value {
   _isPartialStringValidationEnabled=value;
}

-(void)setPercentSymbol:(NSString *)value {
   value=[value copy];
   [_percentSymbol release];
   _percentSymbol=value;
   NF_MARK_DIRTY();
}

-(void)setPerMillSymbol:(NSString *)value {
   value=[value copy];
   [_perMillSymbol release];
   _perMillSymbol=value;
   NF_MARK_DIRTY();
}

-(void)setPlusSign:(NSString *)value {
   value=[value copy];
   [_plusSign release];
   _plusSign=value;
   NF_MARK_DIRTY();
}

-(void)setPositiveInfinitySymbol:(NSString *)value {
   value=[value copy];
   [_positiveInfinitySymbol release];
   _positiveInfinitySymbol=value;
   NF_MARK_DIRTY();
}

-(void)setPositivePrefix:(NSString *)value {
   value=[value copy];
   [_positivePrefix release];
   _positivePrefix=value;
   NF_MARK_DIRTY();
}

-(void)setPositiveSuffix:(NSString *)value {
   value=[value copy];
   [_positiveSuffix release];
   _positiveSuffix=value;
   NF_MARK_DIRTY();
}

-(void)setRoundingBehavior:(NSDecimalNumberHandler *)value {
   value=[value retain];
   [_roundingBehavior release];
   _roundingBehavior=value;
   NF_MARK_DIRTY();
}

-(void)setRoundingIncrement:(NSNumber *)value {
   value=[value copy];
   [_roundingIncrement release];
   _roundingIncrement=value;
   NF_MARK_DIRTY();
}

-(void)setRoundingMode:(NSNumberFormatterRoundingMode)value {
   os_unfair_lock_lock(&_nfLock);
   _customRoundingMode=YES;
   _roundingMode=value;
   _nfDirty=YES;
   os_unfair_lock_unlock(&_nfLock);
}

-(void)setSecondaryGroupingSize:(NSUInteger)value {
   _customSecondaryGroupingSize=YES;
   _secondaryGroupingSize=value;
   NF_MARK_DIRTY();
}

-(void)setTextAttributesForNegativeInfinity:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForNegativeInfinity release];
   _textAttributesForNegativeInfinity=value;
}

-(void)setTextAttributesForNil:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForNil release];
   _textAttributesForNil=value;
}

-(void)setTextAttributesForNotANumber:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForNotANumber release];
   _textAttributesForNotANumber=value;
}

-(void)setTextAttributesForPositiveInfinity:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForPositiveInfinity release];
   _textAttributesForPositiveInfinity=value;
}

-(void)setTextAttributesForPositiveValues:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForPositiveValues release];
   _textAttributesForPositiveValues=value;
}

-(void)setTextAttributesForZero:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForZero release];
   _textAttributesForZero=value;
}

-(void)setThousandSeparator:(NSString *)value {
   value=[value copy];
   [_thousandSeparator release];
   _thousandSeparator=value;
   [self setHasThousandSeparators:YES];
   NF_MARK_DIRTY();
}

-(void)setUsesGroupingSeparator:(BOOL)value {
   _customUsesGroupingSeparator=YES;
   _usesGroupingSeparator=value;
   NF_MARK_DIRTY();
}

-(void)setUsesSignificantDigits:(BOOL)value {
   _usesSignificantDigits=value;
   NF_MARK_DIRTY();
}

-(void)setZeroSymbol:(NSString *)value {
   value=[value copy];
   [_zeroSymbol release];
   _zeroSymbol=value;
}

-(void)setHasThousandSeparators:(BOOL)value {
   _hasThousandSeparators = value;
   NF_MARK_DIRTY();
}

-(void)setAlwaysShowsDecimalSeparator:(BOOL)value {
   _alwaysShowsDecimalSeparator=value;
   NF_MARK_DIRTY();
}

-(void)setPositiveFormat:(NSString *)value {
   value=[value copy];
   [_positiveFormat release];
   _positiveFormat=value;
   [self extractFromPositiveFormat];
   NF_MARK_DIRTY();
}

-(void)setNegativeFormat:(NSString *)value {
   value=[value copy];
   [_negativeFormat release];
   _negativeFormat=value;
   [self extractFromNegativeFormat];
   NF_MARK_DIRTY();
}

-(void)setTextAttributesForNegativeValues:(NSDictionary *)value {
   value=[value copy];
   [_textAttributesForNegativeValues release];
   _textAttributesForNegativeValues=value;
}

-(void)setAttributedStringForNil:(NSAttributedString *)value {
   value=[value copy];
   [_attributedStringForNil release];
   _attributedStringForNil=value;
}

-(void)setAttributedStringForNotANumber:(NSAttributedString *)value {
   value=[value copy];
   [_attributedStringForNotANumber release];
   _attributedStringForNotANumber=value;
}

-(void)setAttributedStringForZero:(NSAttributedString *)value {
   value=[value copy];
   [_attributedStringForZero release];
   _attributedStringForZero=value;
}

-(NSString *)stringFromNumber10_0:(NSNumber *)number {
   if (number == nil)
      return [self nilSymbol];
   return [self stringFromNumber10_4:number];
}

static NSString *stringWithFormatGrouping(NSString *format,id locale,NSString *groupingSeparator,NSInteger groupingSize,...){
   NSUInteger length=0;
   va_list arguments;

   va_start(arguments,groupingSize);

   unichar *unicode=NSCharactersNewWithFormatAndGrouping(format,locale,arguments,&length,NULL,groupingSeparator,groupingSize);

   return [NSString_unicodePtrNewNoCopy(NULL,unicode,length,YES) autorelease];
}

-(NSString *)_stringFromNumber:(NSNumber *)number  {
   NSString *string=nil;

   if(number==nil)
    string=[self nilSymbol];
   else if(number==(NSNumber *)kCFNumberNaN)
    string=[self notANumberSymbol];
   else if(number==(NSNumber *)kCFNumberPositiveInfinity){
    NSString *check=[self positiveInfinitySymbol];

    if(check==nil){
     unichar code=0x221E; // unicode infinity

     check=[NSString stringWithCharacters:&code length:1];
    }

    string=check;
   }
   else if(number==(NSNumber *)kCFNumberNegativeInfinity){
    NSString *check=[self negativeInfinitySymbol];

    if(check==nil){
     unichar codes[2]={ '-', 0x221E }; // unicode infinity

     check=[NSString stringWithCharacters:codes length:2];
    }

    string=check;
   }

   const char *objcType=[number objCType];

   if(objcType==NULL || strlen(objcType)!=1)
    objcType="?";

   switch(*objcType){
    case _C_CHR:
    case _C_SHT:
    case _C_INT:
#ifndef __LP64__
    case _C_LNG:
#endif
     string=stringWithFormatGrouping(@"%i",_locale,[self groupingSeparator],[self groupingSize],[number intValue]);
     break;


    case _C_UCHR:
    case _C_USHT:
    case _C_UINT:
#ifndef __LP64__
    case _C_ULNG:
#endif
     string=stringWithFormatGrouping(@"%u",_locale,[self groupingSeparator],[self groupingSize],[number unsignedIntValue]);
     break;

#ifdef __LP64__
    case _C_LNG:
#endif
    case _C_LNG_LNG:
     string=stringWithFormatGrouping(@"%qd",_locale,[self groupingSeparator],[self groupingSize],[number longLongValue]);
     break;
     break;

#ifdef __LP64__
    case _C_ULNG:
#endif
    case _C_ULNG_LNG:
     string=stringWithFormatGrouping(@"%qu",_locale,[self groupingSeparator],[self groupingSize],[number unsignedLongLongValue]);
     break;

    case _C_FLT:
    case _C_DBL:;
     NSString *format;

     format=[NSString stringWithFormat:@"%%.%df",[self minimumFractionDigits]];

     string=stringWithFormatGrouping(format,_locale,[self groupingSeparator],[self groupingSize],[number doubleValue]);
     break;

    default:
     string=[number description];
     break;
   }

   return string;
}

static NSNumber *multipliedNumber(NSNumber *number,NSNumber *multiplier){
   if(multiplier==nil)
    return number;

   return [NSNumber numberWithDouble:[number doubleValue]*[multiplier doubleValue]];
}

static BOOL numberIsNegative(NSNumber *number){
   if(number==nil)
    return NO;

   return (copysign(1.0,[number doubleValue])<0)?YES:NO;
}

static BOOL numberIsPositive(NSNumber *number){
   if(number==nil)
    return YES; // ?

   return (copysign(1.0,[number doubleValue])>0)?YES:NO;
}

-(NSString *)stringFromNumberNoStyle:(NSNumber *)number {
   number=multipliedNumber(number,[self multiplier]);

   NSString *prefix;
   NSString *suffix;
   //unused
   //NSString *format;

   if(numberIsNegative(number)){
    prefix=[self negativePrefix];
    suffix=[self negativeSuffix];
    //format=[self negativeFormat];
   }
   else {
    prefix=[self positivePrefix];
    suffix=[self positiveSuffix];
    //format=[self positiveFormat];
   }

   NSString *result;

   result=prefix;
   result=[result stringByAppendingString:[self _stringFromNumber:number]];
   result=[result stringByAppendingString:suffix];

   return result;
}

-(NSString *)stringFromNumberPercentStyle:(NSNumber *)number {
   return [self stringFromNumber10_4:number];
}

static void _NFSetIntProp(CFNumberFormatterRef fmt, CFStringRef key, long long v) {
   CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &v);
   if (n) { CFNumberFormatterSetProperty(fmt, key, n); CFRelease(n); }
}
static void _NFSetDoubleProp(CFNumberFormatterRef fmt, CFStringRef key, double v) {
   CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
   if (n) { CFNumberFormatterSetProperty(fmt, key, n); CFRelease(n); }
}
static void _NFSetBoolProp(CFNumberFormatterRef fmt, CFStringRef key, BOOL v) {
   CFNumberFormatterSetProperty(fmt, key, v ? kCFBooleanTrue : kCFBooleanFalse);
}
static void _NFSetStrProp(CFNumberFormatterRef fmt, CFStringRef key, NSString *s) {
   if ([s length] > 0) CFNumberFormatterSetProperty(fmt, key, (CFStringRef)s);
}
static void _NFSetUNumSymbol(UNumberFormat *u, UNumberFormatSymbol sym, NSString *s) {
   if ([s length] == 0) return;
   NSUInteger len = [s length];
   UChar stackBuf[64];
   UChar *buf = (len <= 64) ? stackBuf : (UChar *)malloc(len * sizeof(UChar));
   if (!buf) return;
   [s getCharacters:buf range:NSMakeRange(0, len)];
   UErrorCode status = U_ZERO_ERROR;
   unum_setSymbol(u, sym, buf, (int32_t)len, &status);
   if (buf != stackBuf) free(buf);
}
static void _NFSetUNumTextAttr(UNumberFormat *u, UNumberFormatTextAttribute attr, NSString *s) {
   if ([s length] == 0) return;
   NSUInteger len = [s length];
   UChar stackBuf[64];
   UChar *buf = (len <= 64) ? stackBuf : (UChar *)malloc(len * sizeof(UChar));
   if (!buf) return;
   [s getCharacters:buf range:NSMakeRange(0, len)];
   UErrorCode status = U_ZERO_ERROR;
   unum_setTextAttribute(u, attr, buf, (int32_t)len, &status);
   if (buf != stackBuf) free(buf);
}
static UNumberFormatStyle _NFUNumStyleForNSStyle(NSNumberFormatterStyle style) {
   switch (style) {
    case NSNumberFormatterNoStyle:
    case NSNumberFormatterDecimalStyle:
     return UNUM_DECIMAL;
    case NSNumberFormatterCurrencyStyle:
     return UNUM_CURRENCY;
    case NSNumberFormatterPercentStyle:
     return UNUM_PERCENT;
    case NSNumberFormatterScientificStyle:
     return UNUM_SCIENTIFIC;
    case NSNumberFormatterSpellOutStyle:
     return UNUM_SPELLOUT;
    case NSNumberFormatterOrdinalStyle:
     return UNUM_ORDINAL;
    case NSNumberFormatterCurrencyISOCodeStyle:
     return UNUM_CURRENCY_ISO;
    case NSNumberFormatterCurrencyPluralStyle:
     return UNUM_CURRENCY_PLURAL;
    case NSNumberFormatterCurrencyAccountingStyle:
     return UNUM_CURRENCY_ACCOUNTING;
    default:
     return UNUM_DECIMAL;
   }
}
static UNumberFormatRoundingMode _NFUNumRoundingMode(NSNumberFormatterRoundingMode mode) {
   switch (mode) {
    case NSNumberFormatterRoundCeiling:  return UNUM_ROUND_CEILING;
    case NSNumberFormatterRoundFloor:    return UNUM_ROUND_FLOOR;
    case NSNumberFormatterRoundDown:     return UNUM_ROUND_DOWN;
    case NSNumberFormatterRoundUp:       return UNUM_ROUND_UP;
    case NSNumberFormatterRoundHalfEven: return UNUM_ROUND_HALFEVEN;
    case NSNumberFormatterRoundHalfDown: return UNUM_ROUND_HALFDOWN;
    case NSNumberFormatterRoundHalfUp:   return UNUM_ROUND_HALFUP;
    default:                             return UNUM_ROUND_HALFEVEN;
   }
}

-(NSString *)_localeIdentifierString {
   if ([_locale respondsToSelector:@selector(localeIdentifier)]) {
      NSString *ident = [(NSLocale *)_locale localeIdentifier];
      if ([ident length] > 0) return ident;
   }
   return @"en_US";
}

-(CFLocaleRef)_cfLocaleCreate {
   NSString *ident = nil;
   if ([_locale respondsToSelector:@selector(localeIdentifier)])
      ident = [(NSLocale *)_locale localeIdentifier];
   CFLocaleRef loc = NULL;
   if ([ident length] > 0)
      loc = CFLocaleCreate(NULL, (CFStringRef)ident);
   if (loc == NULL)
      loc = (CFLocaleRef)CFLocaleGetSystem();
   return loc;
}

-(NSString *)_cfLocaleStringValue:(CFStringRef)key {
   CFLocaleRef loc = [self _cfLocaleCreate];
   CFTypeRef v = loc ? CFLocaleGetValue(loc, key) : NULL;
   NSString *result = nil;
   if (v && CFGetTypeID(v) == CFStringGetTypeID())
      result = [[(NSString *)v retain] autorelease];
   else if (v)
      CFRelease(v);
   if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
   return result;
}

-(NSString *)_currencyCodeString {
   if ([_currencyCode length] > 0)
      return _currencyCode;
   NSString *code = [_locale respondsToSelector:@selector(objectForKey:)] ? [_locale objectForKey:NSLocaleCurrencyCode] : nil;
   if (![code length])
      code = [self _cfLocaleStringValue:kCFLocaleCurrencyCode];
   return code;
}

-(NSString *)_currencySymbolString {
   if ([_currencySymbol length] > 0)
      return _currencySymbol;
   NSString *symbol = [_locale respondsToSelector:@selector(objectForKey:)] ? [_locale objectForKey:NSLocaleCurrencySymbol] : nil;
   if (![symbol length])
      symbol = [self _cfLocaleStringValue:kCFLocaleCurrencySymbol];
   return symbol;
}

-(id)_cfDefaultProperty:(CFStringRef)key {
   CFLocaleRef loc = [self _cfLocaleCreate];
   CFNumberFormatterStyle style = (CFNumberFormatterStyle)_numberStyle;
   if (style == (CFNumberFormatterStyle)NSNumberFormatterCurrencyISOCodeStyle ||
       style == (CFNumberFormatterStyle)NSNumberFormatterCurrencyPluralStyle ||
       style == (CFNumberFormatterStyle)NSNumberFormatterCurrencyAccountingStyle)
      style = kCFNumberFormatterCurrencyStyle;
   CFNumberFormatterRef fmt = CFNumberFormatterCreate(NULL, loc, style);
   id result = nil;
   if (fmt) {
      CFTypeRef v = CFNumberFormatterCopyProperty(fmt, key);
      if (v) {
         if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            long long lv = 0;
            double dv = 0;
            CFNumberType type = CFNumberGetType((CFNumberRef)v);
            if (type == kCFNumberFloatType || type == kCFNumberFloat32Type ||
                type == kCFNumberFloat64Type || type == kCFNumberDoubleType) {
               if (CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &dv))
                  result = [NSNumber numberWithDouble:dv];
            } else if (CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &lv)) {
               result = [NSNumber numberWithLongLong:lv];
            }
         } else if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
            result = [NSNumber numberWithBool:(v == kCFBooleanTrue)];
         }
         CFRelease(v);
      }
      CFRelease(fmt);
   }
   if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
   return result;
}

-(UNumberFormat *)_createUNumberFormatLocked {
   NSString *locIdent = [self _localeIdentifierString];
   const char *locStr = [locIdent UTF8String];
   if (!locStr || !*locStr) locStr = "en_US";
   UNumberFormatStyle ustyle = _NFUNumStyleForNSStyle(_numberStyle);
   UErrorCode status = U_ZERO_ERROR;
   UNumberFormat *u = unum_open(ustyle, NULL, 0, locStr, NULL, &status);
   if (U_FAILURE(status) || u == NULL)
      return NULL;

   if (_numberStyle == NSNumberFormatterNoStyle) {
      if (!_customUsesGroupingSeparator)
         unum_setAttribute(u, UNUM_GROUPING_USED, 0);
      if (!_customMaximumFractionDigits)
         unum_setAttribute(u, UNUM_MAX_FRACTION_DIGITS, 0);
   }
   if (_customMinimumFractionDigits)
      unum_setAttribute(u, UNUM_MIN_FRACTION_DIGITS, (int32_t)_minimumFractionDigits);
   if (_customMaximumFractionDigits)
      unum_setAttribute(u, UNUM_MAX_FRACTION_DIGITS, (int32_t)_maximumFractionDigits);
   if (_customMinimumIntegerDigits)
      unum_setAttribute(u, UNUM_MIN_INTEGER_DIGITS, (int32_t)_minimumIntegerDigits);
   if (_customMaximumIntegerDigits)
      unum_setAttribute(u, UNUM_MAX_INTEGER_DIGITS, (int32_t)_maximumIntegerDigits);
   if (_customUsesGroupingSeparator)
      unum_setAttribute(u, UNUM_GROUPING_USED, _usesGroupingSeparator ? 1 : 0);
   if (_customGroupingSize && _groupingSize > 0)
      unum_setAttribute(u, UNUM_GROUPING_SIZE, (int32_t)_groupingSize);
   if (_customSecondaryGroupingSize && _secondaryGroupingSize > 0)
      unum_setAttribute(u, UNUM_SECONDARY_GROUPING_SIZE, (int32_t)_secondaryGroupingSize);
   if (_customFormatWidth)
      unum_setAttribute(u, UNUM_FORMAT_WIDTH, (int32_t)_formatWidth);
   if (_multiplier != nil)
      unum_setAttribute(u, UNUM_MULTIPLIER, (int32_t)[_multiplier intValue]);
   if (_roundingIncrement != nil)
      unum_setDoubleAttribute(u, UNUM_ROUNDING_INCREMENT, [_roundingIncrement doubleValue]);
   if (_customRoundingMode)
      unum_setAttribute(u, UNUM_ROUNDING_MODE, (int32_t)_NFUNumRoundingMode(_roundingMode));
   if (_alwaysShowsDecimalSeparator)
      unum_setAttribute(u, UNUM_DECIMAL_ALWAYS_SHOWN, 1);
   if (_usesSignificantDigits) {
      unum_setAttribute(u, UNUM_SIGNIFICANT_DIGITS_USED, 1);
      if (_minimumSignificantDigits > 0)
         unum_setAttribute(u, UNUM_MIN_SIGNIFICANT_DIGITS, (int32_t)_minimumSignificantDigits);
      if (_maximumSignificantDigits > 0)
         unum_setAttribute(u, UNUM_MAX_SIGNIFICANT_DIGITS, (int32_t)_maximumSignificantDigits);
   }
   if (_customDecimalSeparator)
      _NFSetUNumSymbol(u, UNUM_DECIMAL_SEPARATOR_SYMBOL, _decimalSeparator);
   _NFSetUNumSymbol(u, UNUM_GROUPING_SEPARATOR_SYMBOL, _groupingSeparator);
   _NFSetUNumSymbol(u, UNUM_PERCENT_SYMBOL, _percentSymbol);
   _NFSetUNumSymbol(u, UNUM_CURRENCY_SYMBOL, _currencySymbol);
   _NFSetUNumSymbol(u, UNUM_MONETARY_SEPARATOR_SYMBOL, _currencyDecimalSeparator);
   _NFSetUNumSymbol(u, UNUM_MONETARY_GROUPING_SEPARATOR_SYMBOL, _currencyGroupingSeparator);
   _NFSetUNumSymbol(u, UNUM_EXPONENTIAL_SYMBOL, _exponentSymbol);
   _NFSetUNumSymbol(u, UNUM_PLUS_SIGN_SYMBOL, _plusSign);
   _NFSetUNumSymbol(u, UNUM_MINUS_SIGN_SYMBOL, _minusSign);
   _NFSetUNumSymbol(u, UNUM_PERMILL_SYMBOL, _perMillSymbol);
   _NFSetUNumSymbol(u, UNUM_INTL_CURRENCY_SYMBOL, _internationalCurrencySymbol);
   _NFSetUNumTextAttr(u, UNUM_CURRENCY_CODE, _currencyCode);
   _NFSetUNumTextAttr(u, UNUM_POSITIVE_PREFIX, _positivePrefix);
   _NFSetUNumTextAttr(u, UNUM_POSITIVE_SUFFIX, _positiveSuffix);
   _NFSetUNumTextAttr(u, UNUM_NEGATIVE_PREFIX, _negativePrefix);
   _NFSetUNumTextAttr(u, UNUM_NEGATIVE_SUFFIX, _negativeSuffix);
   if (_paddingCharacter != nil)
      _NFSetUNumTextAttr(u, UNUM_PADDING_CHARACTER, _paddingCharacter);
   if (_isLenient)
      unum_setAttribute(u, UNUM_LENIENT_PARSE, 1);
   return u;
}

-(CFNumberFormatterRef)_createCFNumberFormatterLocked {
   CFLocaleRef loc = [self _cfLocaleCreate];
   CFNumberFormatterStyle style = (CFNumberFormatterStyle)_numberStyle;
   if (style == (CFNumberFormatterStyle)NSNumberFormatterCurrencyISOCodeStyle ||
       style == (CFNumberFormatterStyle)NSNumberFormatterCurrencyPluralStyle ||
       style == (CFNumberFormatterStyle)NSNumberFormatterCurrencyAccountingStyle)
      style = kCFNumberFormatterCurrencyStyle;
   CFNumberFormatterRef fmt = CFNumberFormatterCreate(NULL, loc, style);
   if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
   if (fmt == NULL)
      return NULL;
   if (_customMinimumFractionDigits)
      _NFSetIntProp(fmt, kCFNumberFormatterMinFractionDigits, (long long)_minimumFractionDigits);
   if (_customMaximumFractionDigits)
      _NFSetIntProp(fmt, kCFNumberFormatterMaxFractionDigits, (long long)_maximumFractionDigits);
   if (_customMinimumIntegerDigits)
      _NFSetIntProp(fmt, kCFNumberFormatterMinIntegerDigits, (long long)_minimumIntegerDigits);
   if (_customMaximumIntegerDigits)
      _NFSetIntProp(fmt, kCFNumberFormatterMaxIntegerDigits, (long long)_maximumIntegerDigits);
   if (_customUsesGroupingSeparator)
      _NFSetBoolProp(fmt, kCFNumberFormatterUseGroupingSeparator, _usesGroupingSeparator);
   if (_customGroupingSize && _groupingSize > 0)
      _NFSetIntProp(fmt, kCFNumberFormatterGroupingSize, (long long)_groupingSize);
   if (_customSecondaryGroupingSize && _secondaryGroupingSize > 0)
      _NFSetIntProp(fmt, kCFNumberFormatterSecondaryGroupingSize, (long long)_secondaryGroupingSize);
   if (_customFormatWidth)
      _NFSetIntProp(fmt, kCFNumberFormatterFormatWidth, (long long)_formatWidth);
   if (_multiplier != nil)
      _NFSetDoubleProp(fmt, kCFNumberFormatterMultiplier, [_multiplier doubleValue]);
   if (_roundingIncrement != nil)
      _NFSetDoubleProp(fmt, kCFNumberFormatterRoundingIncrement, [_roundingIncrement doubleValue]);
   if (_customRoundingMode)
      _NFSetIntProp(fmt, kCFNumberFormatterRoundingMode, (long long)_roundingMode);
   if (_alwaysShowsDecimalSeparator)
      _NFSetBoolProp(fmt, kCFNumberFormatterAlwaysShowDecimalSeparator, YES);
   if (_usesSignificantDigits) {
      _NFSetBoolProp(fmt, kCFNumberFormatterUseSignificantDigits, YES);
      if (_minimumSignificantDigits > 0)
         _NFSetIntProp(fmt, kCFNumberFormatterMinSignificantDigits, (long long)_minimumSignificantDigits);
      if (_maximumSignificantDigits > 0)
         _NFSetIntProp(fmt, kCFNumberFormatterMaxSignificantDigits, (long long)_maximumSignificantDigits);
   }
   if (_customDecimalSeparator)
      _NFSetStrProp(fmt, kCFNumberFormatterDecimalSeparator, _decimalSeparator);
   _NFSetStrProp(fmt, kCFNumberFormatterGroupingSeparator, _groupingSeparator);
   _NFSetStrProp(fmt, kCFNumberFormatterPercentSymbol, _percentSymbol);
   _NFSetStrProp(fmt, kCFNumberFormatterCurrencySymbol, _currencySymbol);
   _NFSetStrProp(fmt, kCFNumberFormatterCurrencyCode, _currencyCode);
   _NFSetStrProp(fmt, kCFNumberFormatterCurrencyDecimalSeparator, _currencyDecimalSeparator);
   _NFSetStrProp(fmt, kCFNumberFormatterCurrencyGroupingSeparator, _currencyGroupingSeparator);
   _NFSetStrProp(fmt, kCFNumberFormatterExponentSymbol, _exponentSymbol);
   _NFSetStrProp(fmt, kCFNumberFormatterPlusSign, _plusSign);
   _NFSetStrProp(fmt, kCFNumberFormatterMinusSign, _minusSign);
   _NFSetStrProp(fmt, kCFNumberFormatterPositivePrefix, _positivePrefix);
   _NFSetStrProp(fmt, kCFNumberFormatterPositiveSuffix, _positiveSuffix);
   _NFSetStrProp(fmt, kCFNumberFormatterNegativePrefix, _negativePrefix);
   _NFSetStrProp(fmt, kCFNumberFormatterNegativeSuffix, _negativeSuffix);
   _NFSetStrProp(fmt, kCFNumberFormatterPerMillSymbol, _perMillSymbol);
   _NFSetStrProp(fmt, kCFNumberFormatterInternationalCurrencySymbol, _internationalCurrencySymbol);
   if (_isLenient)
      _NFSetBoolProp(fmt, kCFNumberFormatterIsLenient, YES);
   return fmt;
}

-(void)_ensureCacheLocked {
   if (!_nfDirty)
      return;
   if (_cachedCF != NULL) {
      CFRelease(_cachedCF);
      _cachedCF = NULL;
   }
   if (_cachedUNum != NULL) {
      unum_close(_cachedUNum);
      _cachedUNum = NULL;
   }
   _nfDirty = NO;
}

-(NSString *)stringFromNumber10_4:(NSNumber *)number {
   if (number == nil)
      return [self nilSymbol];
   BOOL isDecimal = [number isKindOfClass:[NSDecimalNumber class]];
   if (!isDecimal) {
      double dv = [number doubleValue];
      if (isnan(dv))
         return [self notANumberSymbol];
      if (isinf(dv)) {
         if (dv > 0)
            return _positiveInfinitySymbol ? _positiveInfinitySymbol : @"+\u221e";
         return _negativeInfinitySymbol ? _negativeInfinitySymbol : @"-\u221e";
      }
      if (dv == 0 && _zeroSymbol != nil)
         return _zeroSymbol;
   } else {
      if ([number isEqual:[NSDecimalNumber notANumber]])
         return [self notANumberSymbol];
      if (_zeroSymbol != nil && [number isEqual:[NSDecimalNumber zero]])
         return _zeroSymbol;
   }

   os_unfair_lock_lock(&_nfLock);
   [self _ensureCacheLocked];
   if (_cachedUNum == NULL)
      _cachedUNum = [self _createUNumberFormatLocked];
   UNumberFormat *u = _cachedUNum;
   BOOL noCustomCurrencySym = ([_currencySymbol length] == 0);
   NSString *locIdent = [[self _localeIdentifierString] retain];
   if (u == NULL) {
      os_unfair_lock_unlock(&_nfLock);
      [locIdent release];
      return [number description];
   }

   UChar stackBuf[256];
   UChar *buf = stackBuf;
   int32_t cap = 256;
   int32_t len = 0;
   UErrorCode status = U_ZERO_ERROR;

   if (isDecimal) {
      NSString *decStr = [(NSDecimalNumber *)number descriptionWithLocale:nil];
      const char *utf8 = [decStr UTF8String];
      int32_t utf8Len = utf8 ? (int32_t)strlen(utf8) : 0;
      len = unum_formatDecimal(u, utf8, utf8Len, buf, cap, NULL, &status);
      if (status == U_BUFFER_OVERFLOW_ERROR && len > 0) {
         buf = (UChar *)malloc((size_t)(len + 1) * sizeof(UChar));
         if (buf) {
            status = U_ZERO_ERROR;
            len = unum_formatDecimal(u, utf8, utf8Len, buf, len + 1, NULL, &status);
         }
      }
   } else {
      const char *type = [number objCType];
      char c = (type && type[0] && type[1] == '\0') ? type[0] : _C_DBL;
      BOOL isInt = (c == _C_LNG_LNG || c == _C_INT || c == _C_SHT || c == _C_CHR
#ifdef __LP64__
                    || c == _C_LNG
#endif
                    );
      if (!isInt && (c == _C_ULNG_LNG || c == _C_UINT || c == _C_USHT || c == _C_UCHR
#ifdef __LP64__
                     || c == _C_ULNG
#endif
                     )) {
         unsigned long long uv = [number unsignedLongLongValue];
         if (uv <= 9223372036854775807ULL) isInt = YES;
      }
      if (isInt) {
         int64_t iv = [number longLongValue];
         len = unum_formatInt64(u, iv, buf, cap, NULL, &status);
         if (status == U_BUFFER_OVERFLOW_ERROR && len > 0) {
            buf = (UChar *)malloc((size_t)(len + 1) * sizeof(UChar));
            if (buf) {
               status = U_ZERO_ERROR;
               len = unum_formatInt64(u, iv, buf, len + 1, NULL, &status);
            }
         }
      } else {
         double dv = [number doubleValue];
         len = unum_formatDouble(u, dv, buf, cap, NULL, &status);
         if (status == U_BUFFER_OVERFLOW_ERROR && len > 0) {
            buf = (UChar *)malloc((size_t)(len + 1) * sizeof(UChar));
            if (buf) {
               status = U_ZERO_ERROR;
               len = unum_formatDouble(u, dv, buf, len + 1, NULL, &status);
            }
         }
      }
   }
   os_unfair_lock_unlock(&_nfLock);

   NSString *result = nil;
   if (U_SUCCESS(status) && buf != NULL && len >= 0) {
      result = [NSString stringWithCharacters:buf length:(NSUInteger)len];
   } else {
      result = [number description];
   }
   if (buf != stackBuf && buf != NULL)
      free(buf);

   /* Match macOS halfwidth Yen sign (U+00A5) for ja/zh locales unless user overrode currencySymbol. */
   if (noCustomCurrencySym && result != nil) {
      if ([locIdent hasPrefix:@"ja"] || [locIdent hasPrefix:@"zh"]) {
         if ([result rangeOfString:@"\uFFE5"].location != NSNotFound) {
            result = [result stringByReplacingOccurrencesOfString:@"\uFFE5" withString:@"\u00A5"];
         }
      }
   }
   [locIdent release];
   return result;
}

+(NSString *)localizedStringFromNumber:(NSNumber *)num numberStyle:(NSNumberFormatterStyle)nstyle {
   if (num == nil)
      return nil;
   NSNumberFormatter *f = [[NSNumberFormatter alloc] init];
   [f setNumberStyle:nstyle];
   [f setLocale:[NSLocale currentLocale]];
   NSString *result = [[f stringFromNumber:num] retain];
   [f release];
   return [result autorelease];
}

-(NSString *)stringFromNumber:(NSNumber *)number {
   NSNumberFormatterBehavior check=_behavior;

   if(check==NSNumberFormatterBehaviorDefault)
    check=NSNumberFormatterBehavior10_4;

   if(check==NSNumberFormatterBehavior10_0)
    return [self stringFromNumber10_0:number];
   else
    return [self stringFromNumber10_4:number];
}

-(NSNumber *)_numberFromString:(NSString *)string error:(NSString **)error
{
   NSString *invalidError = NSLocalizedStringFromTableInBundle(@"Invalid number", nil, [NSBundle bundleForClass: [NSNumberFormatter class]], @"");
   if (string == nil) {
      if (error != NULL) *error = invalidError;
      return nil;
   }
   os_unfair_lock_lock(&_nfLock);
   [self _ensureCacheLocked];
   if (_cachedCF == NULL)
      _cachedCF = [self _createCFNumberFormatterLocked];
   CFNumberFormatterRef fmt = _cachedCF;
   if (fmt == NULL) {
      os_unfair_lock_unlock(&_nfLock);
      if (error != NULL) *error = invalidError;
      return nil;
   }
   BOOL groupingOn = NO;
   {
      /* ICU 78 disables grouping in parsing when the pattern carries no
         grouping size; macOS accepts it (host probe: en_US_POSIX parse
         "1,234" is 1234). Formatting keeps the size unchanged. */
      CFTypeRef gused = CFNumberFormatterCopyProperty(fmt, kCFNumberFormatterUseGroupingSeparator);
      groupingOn = gused != NULL && CFGetTypeID(gused) == CFBooleanGetTypeID() && CFBooleanGetValue((CFBooleanRef)gused);
      if (gused) CFRelease(gused);
      if (groupingOn) {
         CFTypeRef gsz = CFNumberFormatterCopyProperty(fmt, kCFNumberFormatterGroupingSize);
         int32_t gsize = 0;
         if (gsz) {
            if (CFGetTypeID(gsz) == CFNumberGetTypeID())
               CFNumberGetValue((CFNumberRef)gsz, kCFNumberSInt32Type, &gsize);
            CFRelease(gsz);
         }
         if (gsize <= 0)
            _NFSetIntProp(fmt, kCFNumberFormatterGroupingSize, 3);
      }
   }
   NSMutableCharacterSet *trimSet = [[NSCharacterSet whitespaceAndNewlineCharacterSet] mutableCopy];
   [trimSet addCharactersInString:@"\u00a0\u2009\u202f"];
   CFRange range;
   range.location = 0;
   range.length = [string length];
   CFNumberRef cfNumber = CFNumberFormatterCreateNumberFromString(NULL, fmt, (CFStringRef)string, &range, 0);
   NSUInteger consumed = (NSUInteger)(range.location + range.length);
   BOOL leftover = NO;
   if (consumed <= [string length]) {
      NSString *rest = [string substringFromIndex:consumed];
      rest = [rest stringByTrimmingCharactersInSet:trimSet];
      leftover = [rest length] > 0;
   }
   if (!_isLenient && groupingOn && (cfNumber == NULL || leftover)) {
      /* ICU 78 accepts only the formatter's grouping separator when
         parsing; macOS also accepts the locale's (host probe: grouping
         "_" parses both "1,234.5" and "1_234.5", grouping off neither). */
      CFTypeRef gsep = CFNumberFormatterCopyProperty(fmt, kCFNumberFormatterGroupingSeparator);
      id lsep = [_locale objectForKey:NSLocaleGroupingSeparator];
      if (gsep != NULL && lsep != nil && ![(NSString *)gsep isEqual:lsep]) {
         _NFSetStrProp(fmt, kCFNumberFormatterGroupingSeparator, (NSString *)lsep);
         CFRange range2;
         range2.location = 0;
         range2.length = [string length];
         CFNumberRef cf2 = CFNumberFormatterCreateNumberFromString(NULL, fmt, (CFStringRef)string, &range2, 0);
         _NFSetStrProp(fmt, kCFNumberFormatterGroupingSeparator, (NSString *)gsep);
         NSUInteger consumed2 = (NSUInteger)(range2.location + range2.length);
         BOOL leftover2 = YES;
         if (cf2 != NULL && consumed2 <= [string length]) {
            NSString *rest2 = [string substringFromIndex:consumed2];
            rest2 = [rest2 stringByTrimmingCharactersInSet:trimSet];
            leftover2 = [rest2 length] > 0;
         }
         if (cf2 != NULL && !leftover2) {
            if (cfNumber != NULL) CFRelease(cfNumber);
            cfNumber = cf2;
            range = range2;
            leftover = NO;
         } else if (cf2 != NULL) {
            CFRelease(cf2);
         }
      }
      if (gsep != NULL) CFRelease(gsep);
   }
   os_unfair_lock_unlock(&_nfLock);
   [trimSet release];
   if (cfNumber == NULL || leftover) {
      if (cfNumber != NULL) CFRelease(cfNumber);
      if (error != NULL) *error = invalidError;
      return nil;
   }
   NSNumber *result = nil;
   CFNumberType type = CFNumberGetType(cfNumber);
   if (type == kCFNumberFloatType || type == kCFNumberFloat32Type ||
       type == kCFNumberFloat64Type || type == kCFNumberDoubleType) {
      double dv = 0;
      if (CFNumberGetValue(cfNumber, kCFNumberDoubleType, &dv))
         result = [NSNumber numberWithDouble:dv];
   } else if (type == kCFNumberSInt8Type || type == kCFNumberSInt16Type ||
              type == kCFNumberSInt32Type || type == kCFNumberSInt64Type ||
              type == kCFNumberCharType || type == kCFNumberShortType ||
              type == kCFNumberIntType || type == kCFNumberLongType ||
              type == kCFNumberLongLongType || type == kCFNumberNSIntegerType) {
      long long lv = 0;
      if (CFNumberGetValue(cfNumber, kCFNumberLongLongType, &lv))
         result = [NSNumber numberWithLongLong:lv];
   } else {
      unsigned long long uv = 0;
      if (CFNumberGetValue(cfNumber, kCFNumberSInt64Type, &uv))
         result = [NSNumber numberWithUnsignedLongLong:uv];
   }
   CFRelease(cfNumber);
   if (result == nil) {
      if (error != NULL) *error = invalidError;
      return nil;
   }
   if (_generatesDecimalNumbers)
      result = [NSDecimalNumber decimalNumberWithString:[result stringValue]];
   double dv = [result doubleValue];
   if (_maximum != nil && dv > [_maximum doubleValue]) {
      if (error != NULL)
         *error = NSLocalizedStringFromTableInBundle(@"Number too big", nil, [NSBundle bundleForClass: [NSNumberFormatter class]], @"");
      return nil;
   }
   if (_minimum != nil && dv < [_minimum doubleValue]) {
      if (error != NULL)
         *error = NSLocalizedStringFromTableInBundle(@"Number too smaller", nil, [NSBundle bundleForClass: [NSNumberFormatter class]], @"");
      return nil;
   }
   if (!_allowsFloats && dv != trunc(dv)) {
      if (error != NULL) *error = invalidError;
      return nil;
   }
   return result;
}

-(NSNumber *)numberFromString:(NSString *)string {
    return [self _numberFromString:string error:NULL];
}

// BROKEN
#if 0
-(NSString *)_objectValue:(id)object withNumberFormat:(NSString *)format {
   NSString *stringValue = [[NSNumber numberWithDouble:[object doubleValue]] stringValue];
   //NSAllocateMemoryPages wtf??
   unichar *valueBuffer = NSAllocateMemoryPages([stringValue length]+1);
   unichar *formatBuffer = NSAllocateMemoryPages([format length]+1);
   unichar *outputBuffer = NSAllocateMemoryPages([format length]+64);
   BOOL isNegative = [stringValue hasPrefix:@"-"];
   BOOL done = NO;
   NSUInteger formatIndex, valueIndex = 0, outputIndex = 0;
   NSUInteger prePoint, postPoint;
   NSInteger thousandSepCounter;

   // remove -
   if (isNegative)
      stringValue = [stringValue substringWithRange:NSMakeRange(1, [stringValue length]-1)];

   prePoint = [stringValue rangeOfString:@"."].location;
   postPoint = [stringValue length] - prePoint - 1;

   // decremented in main loop, when zero, time for a separator
   if (_hasThousandSeparators)
      thousandSepCounter = (prePoint % 3) ? (prePoint % 3) : 3;
   else
      thousandSepCounter = -1;		   // never

   NSLog(@"%@: pre %d post %d sep %d", stringValue, prePoint, postPoint, thousandSepCounter);

   [format getCharacters:formatBuffer];
   [stringValue getCharacters:valueBuffer];

   while (!done) {
      switch(formatBuffer[formatIndex]) {
         case NSNumberFormatterThousandSeparator:
            [self setHasThousandSeparators:YES];
            [self setThousandSeparator:[NSString stringWithCharacters:formatBuffer+formatIndex length:1]];
            break;

         case NSNumberFormatterDecimalSeparator:
            [self setDecimalSeparator:[NSString stringWithCharacters:formatBuffer+formatIndex length:1]];
            break;

         case NSNumberFormatterPlaceholder:
         case NSNumberFormatterSpace:
            outputBuffer[outputIndex++] = valueBuffer[valueIndex++];

            if (valueIndex < prePoint) {
               thousandSepCounter--;
               if (thousandSepCounter == 0) {
                  outputBuffer[outputIndex++] = [_thousandSeparator characterAtIndex:0];
                  thousandSepCounter = 3;
               }
            }
            else if (valueIndex == prePoint)
               outputBuffer[outputIndex++] = [_decimalSeparator characterAtIndex:0];
            else {
               postPoint--;
               if (postPoint == 0)
                  done = YES;
            }

            break;

         case NSNumberFormatterCurrency:
            // localize

         default:
            outputBuffer[outputIndex++] = formatBuffer[formatIndex];
            break;
      }

      formatIndex++;
   }

   NSLog(@"stringValue %@ format %@", stringValue, format);
   return [NSString stringWithCharacters:outputBuffer length:outputIndex];
}
#endif

// this section works, but it's pretty lame...
// it doesn't round, it truncates; integers in the format specifier are ignored...
-(NSString *)_separatedStringIfNeededWithString:(NSString *)string {
   NSUInteger thousandSepCounter, i, j = 0;
   unichar buffer[256];

   if (!_hasThousandSeparators)
      return string;

   if ([string length] < 4)
      return string;

   thousandSepCounter = ([string length] % 3) ? ([string length] % 3) : 3;
   for (i = 0; i < [string length]; ++i) {
      buffer[j++] = [string characterAtIndex:i];
      thousandSepCounter--;
      if (thousandSepCounter == 0) {
         buffer[j++] = [_thousandSeparator characterAtIndex:0];
         thousandSepCounter = 3;
      }
   }
   buffer[--j] = (unichar)0;

   return [NSString stringWithCharacters:buffer length:j];
}

-(NSString *)_stringValue:(NSString *)stringValue withNumberFormat:(NSString *)format {
   NSString *rightSide = nil, *leftSide = nil;
   NSMutableString *result = [NSMutableString string];
   NSRange r;
   NSUInteger i, indexRight = 0;
   BOOL formatNoDecPoint = ([format rangeOfString:@"."].location == NSNotFound);
   BOOL havePassedDecPoint = NO;
   NSInteger lastPlaceholder = 0;

   // remove negative sign if present
   if ([stringValue hasPrefix:@"-"])
      stringValue = [stringValue substringWithRange:NSMakeRange(1, [stringValue length]-1)];

   // since we key from the decimal point... if there isn't one in the format spec
   // we have to go on the "last placeholder"; if we have neither decimal NOR
   // placeholders, well, we can't really format the number can we
   if (formatNoDecPoint) {
      lastPlaceholder = [format rangeOfString:@"#" options:NSBackwardsSearch].location;
      if (lastPlaceholder == NSNotFound)
          [NSException raise:NSInvalidArgumentException format:@"NSNumberFormatter: Invalid format string"];
   }

   // split this into left/right strings
   r = [stringValue rangeOfString:@"."];
   if (r.location != NSNotFound) {
      leftSide = [stringValue substringWithRange:NSMakeRange(0, r.location)];
      rightSide = [stringValue substringWithRange:NSMakeRange(r.location+1, [stringValue length]-r.location-1)];
   }
   else
      leftSide = stringValue;

   // do commas
   leftSide = [self _separatedStringIfNeededWithString:leftSide];

   // ugh. loop through the format string, looking for the decimal point
   // or the last placeholder. characters other than special are passed through
   for (i = 0; i < [format length]; ++i) {
      unichar ch = [format characterAtIndex:i];

      switch(ch) {
         case NSNumberFormatterPlaceholder:
            if (formatNoDecPoint && i == lastPlaceholder)
               [result appendString:leftSide];
            break;

         // ignore?
         case NSNumberFormatterSpace:
         // ignore; already handled
         case NSNumberFormatterThousandSeparator:
            break;

         case NSNumberFormatterDecimalSeparator:
            [result appendString:leftSide];
            [result appendString:_decimalSeparator];
            havePassedDecPoint = YES;
            break;

         case NSNumberFormatterCurrency:
// FIX, add localization

         default:
            if (ch >= (unichar)'0' && ch <= (unichar)'9') {
               if (havePassedDecPoint == YES) {
                  ch = [rightSide characterAtIndex:indexRight++];
                  if (ch == (unichar)0)
                     ch = (unichar)'0';
               }
               else
                  break;
            }

            [result appendString:[NSString stringWithCharacters:&ch length:1]];
            break;
      }
   }

   return result;
}

-(NSString *)stringForObjectValue:object {
   if([object isKindOfClass:[NSNumber class]])
    return [self stringFromNumber:object];
   else
    return [object description];
}

-(NSAttributedString *)attributedStringForObjectValue10_0:object withDefaultAttributes:(NSDictionary *)defaultAttributes {
   if(object==nil){
    NSAttributedString *check=[self attributedStringForNil];

    if(check!=nil)
     return check;
}
   if(object==(NSNumber *)kCFNumberNaN){
    NSAttributedString *check=[self attributedStringForNotANumber];

    if(check!=nil)
     return check;
   }

   NSString     *string=[self stringForObjectValue:object];
   NSDictionary *attributes=nil;

   if(numberIsPositive(object))
    attributes=[self textAttributesForPositiveValues];
   else if(numberIsNegative(object))
    attributes=[self textAttributesForNegativeValues];
   else
    attributes=[self textAttributesForZero];

   if(attributes==nil)
    attributes=defaultAttributes;

   return [[[NSAttributedString allocWithZone:NULL] initWithString:string attributes:attributes] autorelease];
}

-(NSAttributedString *)attributedStringForObjectValue10_4:object withDefaultAttributes:(NSDictionary *)defaultAttributes {
   NSString     *string=[self stringForObjectValue:object];
   NSDictionary *attributes=nil;

   if (object == nil)
    attributes=[self textAttributesForNil];
   else if(object==(NSNumber *)kCFNumberNaN)
    attributes=[self textAttributesForNotANumber];
   else if(object==(NSNumber *)kCFNumberPositiveInfinity)
    attributes=[self textAttributesForPositiveInfinity];
   else if(object==(NSNumber *)kCFNumberNegativeInfinity)
    attributes=[self textAttributesForNegativeInfinity];
   else if(numberIsPositive(object))
    attributes=[self textAttributesForPositiveValues];
   else if(numberIsNegative(object))
    attributes=[self textAttributesForNegativeValues];
   else
    attributes=[self textAttributesForZero];

   if(attributes==nil)
    attributes=defaultAttributes;

   return [[[NSAttributedString allocWithZone:NULL] initWithString:string attributes:attributes] autorelease];
   }

-(NSAttributedString *)attributedStringForObjectValue:object withDefaultAttributes:(NSDictionary *)attributes {
   NSNumberFormatterBehavior check=_behavior;

   if(check==NSNumberFormatterBehaviorDefault)
    check=NSNumberFormatterBehavior10_4;

   if(check==NSNumberFormatterBehavior10_0)
    return [self attributedStringForObjectValue10_0:object withDefaultAttributes:(NSDictionary *)attributes];
   else
    return [self attributedStringForObjectValue10_4:object withDefaultAttributes:(NSDictionary *)attributes];
}

-(NSString *)editingStringForObjectValue:(id)object {
   return [self stringForObjectValue:object];
}

-(BOOL)getObjectValue:(id *)valuep forString:(NSString *)string range:(NSRange *)rangep error:(NSError **)errorp {
    NSString *errorDescription = nil;
    BOOL result = [self getObjectValue:valuep forString:string errorDescription:&errorDescription];
    if (errorp) {
        if (result) {
            *errorp = nil;
        } else {
            NSDictionary *userInfo = [NSDictionary dictionaryWithObject:errorDescription forKey:NSLocalizedDescriptionKey];
            *errorp = [NSError errorWithDomain:NSCocoaErrorDomain code:2048 userInfo:userInfo];
        }
    }
   return result;
}

-(BOOL)getObjectValue:(id *)object forString:(NSString *)string errorDescription:(NSString **)error {
    if (object) {
        *object = nil;
    }
    NSNumber *number = [self _numberFromString:string error:error];
    if (number) {
        float value = [number floatValue];
        if ([self maximum] && value > [[self maximum] floatValue]) {
            if (error != NULL) {
                *error = NSLocalizedStringFromTableInBundle(@"Number too big", nil, [NSBundle bundleForClass: [NSNumberFormatter class]], @"");
            }
            number = nil;
        } else if ([self minimum] && value < [[self minimum] floatValue]) {
            if (error != NULL) {
                *error = NSLocalizedStringFromTableInBundle(@"Number too smaller", nil, [NSBundle bundleForClass: [NSNumberFormatter class]], @"");
            }
            number = nil;
        } else {
            if (object) {
                *object = number;
            }
        }
    }
    
   return number != nil;
}

-(BOOL)isPartialStringValid:(NSString *)partialString
   newEditingString:(NSString **)newString
   errorDescription:(NSString **)error {
   if (newString != NULL)
      *newString = [[partialString mutableCopy] autorelease];
   if ([partialString length] == 0)
      return YES;
   return [self _numberFromString:partialString error:error] != nil;
}

@end
