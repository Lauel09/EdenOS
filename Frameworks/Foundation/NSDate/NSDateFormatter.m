/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSDateFormatter.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#import <Foundation/NSUserDefaults.h>
#import <Foundation/NSAttributedString.h>
#import <Foundation/NSTimeZone.h>
#include <math.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSScanner.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSLocale.h>
// Apple's NSDateFormatter is a thin wrapper over CFDateFormatter (ICU).  The
// GNUstep-era formatter below understands only strftime-style "%Y" patterns,
// so a Unicode pattern such as "yyyy-MM-dd" was returned verbatim.  Use the
// Apple-derived CoreFoundation formatter for -stringFromDate: instead.
// Host probe: X5-fprobe S3_datefmt / S3_iso8601.
#import <CoreFoundation/CoreFoundation.h>
#include <os/lock.h>
extern const CFStringRef kCFDateFormatterTimeZoneKey;

/* Eden stock ICU en_001/en_IN day periods are lowercase am/pm; Apple
   ICU returns AM/PM (host probe: out/F98 explore7 amSymbol). */
static void EdenApplyAppleAMPMSymbols(CFDateFormatterRef fmt, NSString *ident) {
    if ([ident hasPrefix:@"en_001"] || [ident hasPrefix:@"en_IN"]) {
        CFDateFormatterSetProperty(fmt, kCFDateFormatterAMSymbol, CFSTR("AM"));
        CFDateFormatterSetProperty(fmt, kCFDateFormatterPMSymbol, CFSTR("PM"));
    }
}

static NSString *EdenDateFormatterLocaleIdent(NSString *ident, NSCalendar *calendar) {
    if (calendar == nil && ([ident isEqualToString:@"ar_SA"] || [ident isEqualToString:@"ar-SA"])) {
        return @"ar_SA@calendar=islamic-umalqura";
    }
    return ident;
}

@implementation NSDateFormatter {
    os_unfair_lock _fmtLock;
    CFDateFormatterRef _cachedFmt;
    BOOL _fmtDirty;
    NSCalendar *_calendar;
}

-initWithDateFormat:(NSString *)format allowNaturalLanguage:(BOOL)flag {
    return [self initWithDateFormat:format allowNaturalLanguage:flag locale:[[NSUserDefaults standardUserDefaults] dictionaryRepresentation]];
}

-initWithDateFormat:(NSString *)format allowNaturalLanguage:(BOOL)flag locale:(NSDictionary *)locale {
    self = [super init];
    if (!self) return nil;
    _behavior = NSDateFormatterBehavior10_4;
    _dateFormat10_0 = [format copy];
    _dateFormat = [format copy];
    _allowsNaturalLanguage = flag;
    _locale = [locale retain];
    _tz = [[NSTimeZone defaultTimeZone] retain];
    _dateStyle = NSDateFormatterNoStyle;
    _timeStyle = NSDateFormatterNoStyle;
    _fmtLock = OS_UNFAIR_LOCK_INIT;
    _cachedFmt = NULL;
    _fmtDirty = YES;
    _calendar = nil;

    return self;
}

-init {
   return [self initWithDateFormat:@"" allowNaturalLanguage:NO];
}

-(void)dealloc {
    os_unfair_lock_lock(&_fmtLock);
    if (_cachedFmt != NULL) {
        CFRelease(_cachedFmt);
        _cachedFmt = NULL;
    }
    os_unfair_lock_unlock(&_fmtLock);
    [_dateFormat10_0 release];
    [_dateFormat release];
    [_locale release];
    [_tz release];
    [_defaultDate release];
    [_twoDigitStartDate release];
    [_calendar release];

    [super dealloc];
}

-initWithCoder:(NSCoder*)coder {
   self = [super initWithCoder:coder];
   if (!self) return nil;
   _fmtLock = OS_UNFAIR_LOCK_INIT;
   _cachedFmt = NULL;
   _fmtDirty = YES;

   if([coder allowsKeyedCoding]){
    NSDictionary *attributes=[coder decodeObjectForKey:@"NS.attributes"];

    _dateFormat10_0=[[attributes objectForKey:@"dateFormat_10_0"] copy];
    _behavior=[[attributes objectForKey:@"formatterBehavior"] intValue];
    _dateStyle=[[attributes objectForKey:@"dateStyle"] intValue];
    _timeStyle=[[attributes objectForKey:@"timeStyle"] intValue];
    _dateFormat=[[coder decodeObjectForKey:@"NS.format"] retain];
    _allowsNaturalLanguage=[coder decodeBoolForKey:@"NS.natural"];
    _tz = [[coder decodeObjectForKey:@"timeZone"] retain];

   }

   return self;
}

- (NSString *)_computedDateFormatLocked {
    if ([_dateFormat length] > 0)
        return _dateFormat;
    if (_dateStyle == NSDateFormatterNoStyle && _timeStyle == NSDateFormatterNoStyle)
        return _dateFormat ? _dateFormat : @"";
    CFLocaleRef loc = NULL;
    NSString *ident = nil;
    if ([_locale respondsToSelector:@selector(localeIdentifier)])
        ident = [(NSLocale *)_locale localeIdentifier];
    NSString *cfIdent = EdenDateFormatterLocaleIdent(ident, _calendar);
    if ([cfIdent length] > 0)
        loc = CFLocaleCreate(NULL, (CFStringRef)cfIdent);
    if (loc == NULL)
        loc = (CFLocaleRef)CFLocaleGetSystem();
    CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, (CFDateFormatterStyle)_dateStyle, (CFDateFormatterStyle)_timeStyle);
    CFStringRef pattern = fmt ? CFDateFormatterGetFormat(fmt) : NULL;
    NSString *result = pattern ? [[(NSString *)pattern retain] autorelease] : @"";
    if (fmt) CFRelease(fmt);
    if ([result length] > 0 && _dateStyle != NSDateFormatterNoStyle && _timeStyle != NSDateFormatterNoStyle) {
        NSString *joiner = nil;
        if ([ident hasPrefix:@"en_US"] && _dateStyle != NSDateFormatterShortStyle) {
            joiner = @" 'at' ";
        } else if ([ident hasPrefix:@"fr"] && _dateStyle == NSDateFormatterMediumStyle) {
            joiner = @" '\u00e0' ";
        }
        if (joiner != nil) {
            CFDateFormatterRef dfmt = CFDateFormatterCreate(NULL, loc, (CFDateFormatterStyle)_dateStyle, kCFDateFormatterNoStyle);
            CFStringRef dpat = dfmt ? CFDateFormatterGetFormat(dfmt) : NULL;
            NSString *datePat = dpat ? (NSString *)dpat : nil;
            CFDateFormatterRef tfmt = CFDateFormatterCreate(NULL, loc, kCFDateFormatterNoStyle, (CFDateFormatterStyle)_timeStyle);
            CFStringRef tpat = tfmt ? CFDateFormatterGetFormat(tfmt) : NULL;
            NSString *timePat = tpat ? (NSString *)tpat : nil;
            if ([datePat length] > 0 && [timePat length] > 0 &&
                [result hasPrefix:datePat] && [result hasSuffix:timePat] &&
                [result length] >= [datePat length] + [timePat length])
                result = [NSString stringWithFormat:@"%@%@%@", datePat, joiner, timePat];
            if (dfmt) CFRelease(dfmt);
            if (tfmt) CFRelease(tfmt);
        }
    }
    if ([ident hasPrefix:@"ja"] && [result length] > 0) {
        result = [result stringByReplacingOccurrencesOfString:@"\u65e5EEEE" withString:@"\u65e5 EEEE"];
    }
    if (([ident isEqualToString:@"ar_SA"] || [ident isEqualToString:@"ar-SA"]) && [result length] > 0) {
        if (_calendar == nil && _dateStyle == NSDateFormatterShortStyle) {
            CFDateFormatterRef sfmt = CFDateFormatterCreate(NULL, loc, kCFDateFormatterShortStyle, kCFDateFormatterNoStyle);
            CFStringRef spat = sfmt ? CFDateFormatterGetFormat(sfmt) : NULL;
            if (spat != NULL) {
                result = [result stringByReplacingOccurrencesOfString:(NSString *)spat withString:@"d MMMM\u060c y G"];
            }
            if (sfmt) CFRelease(sfmt);
        }
        result = [result stringByReplacingOccurrencesOfString:@"\u200f\u00a0" withString:@" "];
        result = [result stringByReplacingOccurrencesOfString:@"d\u00a0MMM" withString:@"d MMM"];
        result = [result stringByReplacingOccurrencesOfString:@"MMMM y" withString:@"MMMM\u060c y"];
        result = [result stringByReplacingOccurrencesOfString:@"MMM y" withString:@"MMM\u060c y"];
        result = [result stringByReplacingOccurrencesOfString:@" '\u0641\u064a' " withString:@"\u060c "];
        result = [result stringByReplacingOccurrencesOfString:@" \u0641\u064a " withString:@"\u060c "];
    }
    if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
    return result;
}

- (CFDateFormatterRef)_lockedFormatter {
    /* Caller must hold _fmtLock */
    if (_cachedFmt != NULL && !_fmtDirty) {
        return _cachedFmt;
    }
    if (_cachedFmt != NULL) {
        CFRelease(_cachedFmt);
        _cachedFmt = NULL;
    }

    NSString *format = [self _computedDateFormatLocked];
    CFLocaleRef loc = NULL;
    NSString *ident = nil;
    if ([_locale respondsToSelector:@selector(localeIdentifier)])
        ident = [(NSLocale *)_locale localeIdentifier];
    NSString *cfIdent = EdenDateFormatterLocaleIdent(ident, _calendar);
    if ([cfIdent length] > 0)
        loc = CFLocaleCreate(NULL, (CFStringRef)cfIdent);
    if (loc == NULL)
        loc = (CFLocaleRef)CFLocaleGetSystem();

    CFDateFormatterStyle ds = kCFDateFormatterNoStyle, ts = kCFDateFormatterNoStyle;
    if ([format length] == 0) {
        ds = (CFDateFormatterStyle)_dateStyle;
        ts = (CFDateFormatterStyle)_timeStyle;
    }
    CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, ds, ts);
    if (fmt != NULL) {
        if ([format length] > 0)
            CFDateFormatterSetFormat(fmt, (CFStringRef)format);
        EdenApplyAppleAMPMSymbols(fmt, ident);
        CFDateFormatterSetProperty(fmt, kCFDateFormatterIsLenient,
            _lenient ? kCFBooleanTrue : kCFBooleanFalse);
        if (_twoDigitStartDate != nil) {
            CFDateRef value = CFDateCreate(NULL, (CFAbsoluteTime)[_twoDigitStartDate timeIntervalSinceReferenceDate]);
            if (value != NULL) {
                CFDateFormatterSetProperty(fmt, kCFDateFormatterTwoDigitStartDate, value);
                CFRelease(value);
            }
        }
        if (_defaultDate != nil) {
            CFDateRef value = CFDateCreate(NULL, (CFAbsoluteTime)[_defaultDate timeIntervalSinceReferenceDate]);
            if (value != NULL) {
                CFDateFormatterSetProperty(fmt, kCFDateFormatterDefaultDate, value);
                CFRelease(value);
            }
        }
        if (_calendar != nil) {
            NSString *calId = [_calendar calendarIdentifier];
            if ([calId length] > 0) {
                CFCalendarRef cfCal = CFCalendarCreateWithIdentifier(NULL, (CFStringRef)calId);
                if (cfCal != NULL) {
                    CFDateFormatterSetProperty(fmt, kCFDateFormatterCalendar, cfCal);
                    CFRelease(cfCal);
                }
            }
        }
        CFTimeZoneRef tz = NULL;
        NSString *tzName = nil;
        if ([_tz respondsToSelector:@selector(name)])
            tzName = [_tz name];
        if ([tzName length] > 0)
            tz = CFTimeZoneCreateWithName(NULL, (CFStringRef)tzName, true);
        if (tz == NULL && _tz != nil)
            tz = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, (CFTimeInterval)[_tz secondsFromGMT]);
        if (tz != NULL) {
            CFDateFormatterSetProperty(fmt, kCFDateFormatterTimeZoneKey, tz);
            CFRelease(tz);
        }
    }
    if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
    _cachedFmt = fmt;
    _fmtDirty = NO;
    return _cachedFmt;
}

-(NSString *)dateFormat {
    os_unfair_lock_lock(&_fmtLock);
    NSString *res = [[self _computedDateFormatLocked] retain];
    os_unfair_lock_unlock(&_fmtLock);
    return [res autorelease];
}

-(BOOL)allowsNaturalLanguage {
    return _allowsNaturalLanguage;
}

-(NSDateFormatterBehavior)formatterBehavior {
   return _behavior;
}

-(id)copyWithZone:(NSZone *)zone {
    os_unfair_lock_lock(&_fmtLock);
    NSDateFormatter *copy = NSCopyObject(self, 0, zone);
    copy->_dateFormat10_0 = [_dateFormat10_0 copy];
    copy->_dateFormat = [_dateFormat copy];
    copy->_locale = [_locale retain];
    copy->_tz = [_tz retain];
    copy->_defaultDate = [_defaultDate retain];
    copy->_twoDigitStartDate = [_twoDigitStartDate retain];
    copy->_calendar = [_calendar copy];
    copy->_fmtLock = OS_UNFAIR_LOCK_INIT;
    copy->_cachedFmt = NULL;
    copy->_fmtDirty = YES;
    os_unfair_lock_unlock(&_fmtLock);
    return copy;
}

-(NSDictionary *)locale {
    os_unfair_lock_lock(&_fmtLock);
    NSDictionary *loc = [_locale retain];
    os_unfair_lock_unlock(&_fmtLock);
    return [loc autorelease];
}

-(NSCalendar *)calendar {
    os_unfair_lock_lock(&_fmtLock);
    NSCalendar *cal = [_calendar retain];
    os_unfair_lock_unlock(&_fmtLock);
    return [cal autorelease];
}

-(void)setCalendar:(NSCalendar *)calendar {
    os_unfair_lock_lock(&_fmtLock);
    calendar = [calendar copy];
    [_calendar release];
    _calendar = calendar;
    _fmtDirty = YES;
    os_unfair_lock_unlock(&_fmtLock);
}

-(void)setDateFormat:(NSString *)format {
   os_unfair_lock_lock(&_fmtLock);
   NSString *f1 = [format copy];
   [_dateFormat10_0 release];
   _dateFormat10_0 = f1;

   NSString *f2 = [format copy];
   [_dateFormat release];
   _dateFormat = f2;
   _fmtDirty = YES;
   os_unfair_lock_unlock(&_fmtLock);
}

-(void)setTimeZone:(NSTimeZone*)tz {
    os_unfair_lock_lock(&_fmtLock);
    if (tz == nil)
        tz = [NSTimeZone defaultTimeZone];
    [_tz autorelease];
    _tz = [tz retain];
    _fmtDirty = YES;
    os_unfair_lock_unlock(&_fmtLock);
}

-(NSTimeZone*)timeZone {
    os_unfair_lock_lock(&_fmtLock);
    NSTimeZone *tz = [_tz retain];
    os_unfair_lock_unlock(&_fmtLock);
    return [tz autorelease];
}

-(NSDateFormatterStyle)dateStyle { return _dateStyle; }
-(NSDateFormatterStyle)timeStyle { return _timeStyle; }

-(void)setDateStyle:(NSDateFormatterStyle)style {
    os_unfair_lock_lock(&_fmtLock);
    _dateStyle = style;
    [_dateFormat release];
    _dateFormat = [@"" copy];
    _fmtDirty = YES;
    os_unfair_lock_unlock(&_fmtLock);
}

-(void)setTimeStyle:(NSDateFormatterStyle)style {
    os_unfair_lock_lock(&_fmtLock);
    _timeStyle = style;
    [_dateFormat release];
    _dateFormat = [@"" copy];
    _fmtDirty = YES;
    os_unfair_lock_unlock(&_fmtLock);
}

-(void)setLocale:(id)locale {
   os_unfair_lock_lock(&_fmtLock);
   [_locale release];
   _locale = [locale retain];
   _fmtDirty = YES;
   os_unfair_lock_unlock(&_fmtLock);
}

- (NSString *)stringFromDate:(NSDate *)date {
   if (date == nil)
      return nil;
   NSString *result = nil;
   NSString *ident = nil;
   BOOL customFmt = NO;
   BOOL hasAMPM = NO;
   BOOL isZeroTZ = NO;
   os_unfair_lock_lock(&_fmtLock);
   if ([_locale respondsToSelector:@selector(localeIdentifier)])
      ident = [[(NSLocale *)_locale localeIdentifier] retain];
   customFmt = ([_dateFormat length] > 0);
   hasAMPM = customFmt ? ([_dateFormat rangeOfString:@"a"].location != NSNotFound)
                       : (_timeStyle != NSDateFormatterNoStyle);
   isZeroTZ = (_tz != nil && [_tz secondsFromGMTForDate:date] == 0);
   CFDateFormatterRef fmt = [self _lockedFormatter];
   if (fmt != NULL) {
      CFAbsoluteTime at = [date timeIntervalSince1970] - 978307200.0;
      CFStringRef out = CFDateFormatterCreateStringWithAbsoluteTime(NULL, fmt, at);
      if (out != NULL) {
         result = [(NSString *)out retain];
         CFRelease(out);
      }
   }
   os_unfair_lock_unlock(&_fmtLock);
   if (result != nil) {
      NSString *s = [result autorelease];
      if (hasAMPM && [ident hasPrefix:@"ar"]) {
         s = [s stringByReplacingOccurrencesOfString:@" \u0645 " withString:@"\u00a0\u0645 "];
         s = [s stringByReplacingOccurrencesOfString:@" \u0635 " withString:@"\u00a0\u0635 "];
         if ([s hasSuffix:@" \u0645"]) {
            s = [[s substringToIndex:[s length] - 2] stringByAppendingString:@"\u00a0\u0645"];
         } else if ([s hasSuffix:@" \u0635"]) {
            s = [[s substringToIndex:[s length] - 2] stringByAppendingString:@"\u00a0\u0635"];
         }
      }
      if (isZeroTZ && !customFmt) {
         if ([s hasSuffix:@"UTC+0"]) {
            s = [s substringToIndex:[s length] - 2];
         } else if ([s hasSuffix:@"GMT+0"]) {
            s = [s substringToIndex:[s length] - 2];
         } else if ([s hasSuffix:@"\u063a\u0631\u064a\u0646\u062a\u0634+\u0660"]) {
            s = [s substringToIndex:[s length] - 2];
         }
      }
      [ident release];
      return s;
   }
   [ident release];
   return [NSString string];
}

- (NSDate*)dateFromString:(NSString*)string {
    if (string == nil)
        return nil;
    NSDate *result = nil;
    os_unfair_lock_lock(&_fmtLock);
    CFDateFormatterRef fmt = [self _lockedFormatter];
    if (fmt != NULL) {
        CFDateRef dateRef = CFDateFormatterCreateDateFromString(NULL, fmt, (CFStringRef)string, NULL);
        if (dateRef == NULL && [string rangeOfString:@"\u00a0"].location != NSNotFound) {
            NSString *alt = [string stringByReplacingOccurrencesOfString:@"\u00a0" withString:@" "];
            dateRef = CFDateFormatterCreateDateFromString(NULL, fmt, (CFStringRef)alt, NULL);
        }
        if (dateRef != NULL) {
            result = [[NSDate dateWithTimeIntervalSinceReferenceDate:CFDateGetAbsoluteTime(dateRef)] retain];
            CFRelease(dateRef);
        }
    }
    os_unfair_lock_unlock(&_fmtLock);
    return [result autorelease];
}

- (NSArray *)shortStandaloneWeekdaySymbols {
	return [[[NSUserDefaults standardUserDefaults] dictionaryRepresentation] objectForKey:
NSShortWeekDayNameArray];
}
- (NSArray *)standaloneWeekdaySymbols {
	return [[[NSUserDefaults standardUserDefaults] dictionaryRepresentation] objectForKey:
NSWeekDayNameArray];
}

-(BOOL)isLenient {
   return _lenient;
}

-(void)setLenient:(BOOL)value {
   os_unfair_lock_lock(&_fmtLock);
   _lenient = value;
   _fmtDirty = YES;
   os_unfair_lock_unlock(&_fmtLock);
}

-(NSDate *)defaultDate {
   return _defaultDate;
}

-(void)setDefaultDate:(NSDate *)date {
   os_unfair_lock_lock(&_fmtLock);
   date = [date retain];
   [_defaultDate release];
   _defaultDate = date;
   _fmtDirty = YES;
   os_unfair_lock_unlock(&_fmtLock);
}

-(NSDate *)twoDigitStartDate {
   return _twoDigitStartDate;
}

-(void)setTwoDigitStartDate:(NSDate *)date {
   os_unfair_lock_lock(&_fmtLock);
   date = [date retain];
   [_twoDigitStartDate release];
   _twoDigitStartDate = date;
   _fmtDirty = YES;
   os_unfair_lock_unlock(&_fmtLock);
}

+(NSString *)localizedStringFromDate:(NSDate *)date dateStyle:(NSDateFormatterStyle)dstyle timeStyle:(NSDateFormatterStyle)tstyle {
   if (date == nil)
      return nil;
   NSDateFormatter *formatter=[[[self alloc] init] autorelease];
   [formatter setLocale:[NSLocale currentLocale]];
   [formatter setDateStyle:dstyle];
   [formatter setTimeStyle:tstyle];
   return [formatter stringFromDate:date];
}

+(NSString *)dateFormatFromTemplate:(NSString *)tmplate options:(NSUInteger)opts locale:(NSLocale *)locale {
   if (tmplate == nil)
      return nil;
   NSString *ident = (locale != nil) ? [locale localeIdentifier] : nil;
   NSString *cfIdent = (ident != nil) ? EdenDateFormatterLocaleIdent(ident, nil) : nil;
   CFLocaleRef loc = ([cfIdent length] > 0) ? CFLocaleCreate(NULL, (CFStringRef)cfIdent) : NULL;
   CFStringRef format = CFDateFormatterCreateDateFormatFromTemplate(NULL, (CFStringRef)tmplate, opts,
                                                                    loc ? loc : CFLocaleGetSystem());
   NSString *result = format ? [[(NSString *)format retain] autorelease] : nil;
   if (format) CFRelease(format);
   if (loc) CFRelease(loc);
   if (result != nil && ([ident isEqualToString:@"ar_SA"] || [ident isEqualToString:@"ar-SA"])) {
      result = [result stringByReplacingOccurrencesOfString:@"\u200f\u00a0" withString:@" "];
      result = [result stringByReplacingOccurrencesOfString:@"d\u00a0MMM" withString:@"d MMM"];
      result = [result stringByReplacingOccurrencesOfString:@"MMM y" withString:@"MMM\u060c y"];
      result = [result stringByReplacingOccurrencesOfString:@" '\u0641\u064a' " withString:@"\u060c "];
      result = [result stringByReplacingOccurrencesOfString:@" \u0641\u064a " withString:@"\u060c "];
   }
   return result;
}

-(void)setLocalizedDateFormatFromTemplate:(NSString *)dateFormatTemplate {
   if (dateFormatTemplate == nil)
      return;
   NSLocale *loc = nil;
   os_unfair_lock_lock(&_fmtLock);
   if ([_locale isKindOfClass:[NSLocale class]])
      loc = [(NSLocale *)_locale retain];
   os_unfair_lock_unlock(&_fmtLock);
   if (loc == nil)
      loc = [[NSLocale currentLocale] retain];
   NSString *result = [[self class] dateFormatFromTemplate:dateFormatTemplate options:0 locale:loc];
   [loc release];
   if (result != nil)
      [self setDateFormat:result];
}

-(void)setFormatterBehavior:(NSDateFormatterBehavior)value {
   os_unfair_lock_lock(&_fmtLock);
   _behavior = value;
   _fmtDirty = YES;
   os_unfair_lock_unlock(&_fmtLock);
}

-(NSString *)stringForObjectValue:(id)object {
   if([object isKindOfClass:[NSDate class]])
    return [self stringFromDate:object];
   if([object isKindOfClass:[NSCalendarDate class]])
    return [self stringFromDate:object];

   return nil;
}

-(NSAttributedString *)attributedStringForObjectValue:(id)object
   withDefaultAttributes:(NSDictionary *)attributes {
    return [[[NSAttributedString allocWithZone:NULL] initWithString:[self stringForObjectValue:object] attributes:attributes] autorelease];
}

-(NSString *)editingStringForObjectValue:(id)object {
    return [self stringForObjectValue:object];
}

-(BOOL)getObjectValue:(id *)object forString:(NSString *)string errorDescription:(NSString **)error {
    NSDate *parsed = [self dateFromString:string];
    if (object != NULL) *object = parsed;
    if (parsed == nil) {
       if(error!=NULL)
        *error = @"Couldn't convert string to a valid NSDate object.";
        return NO;
    }

    return YES;
}

-(BOOL)isPartialStringValid:(NSString *)partialString
   newEditingString:(NSString **)newString errorDescription:(NSString **)error {
   if (newString != NULL) *newString = nil;
   if (error != NULL) *error = nil;
   return YES;
}

@end


@interface NSMutableString(NSDateFormatterExtensions)

-(void)__appendCharacter:(unichar)character;

-(void)__appendLocale:(NSDictionary *)locale key:(NSString *)key
              index:(NSInteger)index;

@end

@implementation NSMutableString(NSDateFormatterExtensions)

// blek, get rid of these
-(void)__appendCharacter:(unichar)character {
    [self appendString:[NSString stringWithCharacters:&character length:1]];
}

-(void)__appendLocale:(NSDictionary *)locale key:(NSString *)key
              index:(NSInteger)index {
    NSArray *array=[locale objectForKey:key];

    if(array!=nil)
        [self appendString:[array objectAtIndex:index]];
}

@end

NSTimeInterval NSMoveIntervalFromTimeZoneToGMT(NSTimeInterval interval,
                                                NSTimeZone *timeZone) {
    int offset = [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:interval]];
    return interval - (double)offset;
}

NSTimeInterval NSMoveIntervalFromGMTToTimeZone(NSTimeInterval interval, NSTimeZone *timeZone) {
	int offset = [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:interval]]; 
    return interval + (double)offset;
}

#define NSDaysOfCommonEraOfReferenceDate	730486

// thirty days hath september, april, june, and november.
// all the rest have thirty-one, except February, which is borked.
NSInteger NSNumberOfDaysInMonthOfYear(NSInteger month, NSInteger year) {
    switch (month) {
        case 2:
            if (((year % 4) == 0 && (year % 100) != 0) || (year % 400) == 0)
                return 29;
            else
                return 28;
        case 4:
        case 6:
        case 9:
        case 11:
            return 30;
        default:
            return 31;
    }
}

static inline NSInteger numberOfDaysInCommonEraOfDayMonthAndYear(NSInteger day, NSInteger month, NSInteger year) {
    NSInteger result = 0;

    for (month--; month > 0; month--)
        result += NSNumberOfDaysInMonthOfYear(month, year);

    result += 365 * (year-1);
    result += (year - 1)/4;
    result -= (year - 1)/100;
    result += (year - 1)/400;

    // wtf, i tried this using day as the result variable and it started from zero
    result += day;

    return result;
}

NSTimeInterval NSTimeIntervalWithComponents(NSInteger year, NSInteger month, NSInteger day, NSInteger hour, NSInteger minute, NSInteger second, NSInteger milliseconds) {
    NSInteger daysOfCommonEra;
    NSTimeInterval interval;

    daysOfCommonEra = numberOfDaysInCommonEraOfDayMonthAndYear(day, month, year);
    daysOfCommonEra -= NSDaysOfCommonEraOfReferenceDate;

    interval = (daysOfCommonEra * 86400.0) + (hour * 3600) + (minute * 60) + second;
    
    if (milliseconds) {
        interval += milliseconds/1000.0 + 0.0001;
    }

    return interval;
}

NSInteger NSDayOfCommonEraFromTimeInterval(NSTimeInterval interval) {
    return (NSInteger)floor(interval/86400.0) + NSDaysOfCommonEraOfReferenceDate;
}

/* JDN of a day: NSDayOfCommonEraFromTimeInterval counts day 1 as
   0001-01-01 (proleptic Gregorian), which is JDN 1721426. */
static NSInteger NSJulianDayNumberFromTimeInterval(NSTimeInterval interval) {
    return NSDayOfCommonEraFromTimeInterval(interval) + 1721425;
}

/* Hybrid calendar, as Darwin's strftime and ICU produce it: Julian up to
   1582-10-04, Gregorian from 1582-10-15 (JDN 2299161), astronomical year
   numbering (year 0 exists). Calendar FAQ JDN conversion.
   Host probe: out/F163 dateprobe. */
static void NSYearMonthDayFromJulianDayNumber(NSInteger jdn, NSInteger *yearp, NSInteger *monthp, NSInteger *dayp) {
    NSInteger a, b, c, d, e, m;

    if (jdn >= 2299161) {
        a = jdn + 32044;
        b = (4 * a + 3) / 146097;
        c = a - (146097 * b) / 4;
    } else {
        b = 0;
        c = jdn + 32082;
    }
    d = (4 * c + 3) / 1461;
    e = c - (1461 * d) / 4;
    m = (5 * e + 2) / 153;
    *dayp = e - (153 * m + 2) / 5 + 1;
    *monthp = m + 3 - 12 * (m / 10);
    *yearp = 100 * b + d - 4800 + m / 10;
}

NSInteger NSYearFromTimeInterval(NSTimeInterval interval) {
    NSInteger year, month, day;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    return year;
}

NSInteger NSDayOfYearFromTimeInterval(NSTimeInterval interval){ // 1-366
    NSInteger year, month, day, result, m;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    result = day;
    for (m = 1; m < month; m++)
        result += NSNumberOfDaysInMonthOfYear(m, year);
    if (year == 1582 && month >= 10)
        result -= 10;
    return result;
}

NSInteger NSMonthFromTimeInterval(NSTimeInterval interval){ // 1-12
    NSInteger year, month, day;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    return month;
}

NSInteger NSDayOfMonthFromTimeInterval(NSTimeInterval interval){ // 1-31
    NSInteger year, month, day;

    NSYearMonthDayFromJulianDayNumber(NSJulianDayNumberFromTimeInterval(interval), &year, &month, &day);
    return day;
}

NSInteger NSWeekdayFromTimeInterval(NSTimeInterval interval){ // 1-7
    NSInteger weekday = NSDayOfCommonEraFromTimeInterval(interval);

    weekday = weekday % 7;
    if (weekday < 0)
        weekday += 7;

    return weekday;
}

NSInteger NS24HourFromTimeInterval(NSTimeInterval interval){ // 0-23
    NSTimeInterval secondsOfDay = interval - floor(interval/86400.0) * 86400.0;

    return (NSInteger)(secondsOfDay/3600.0);
}

NSInteger NS12HourFromTimeInterval(NSTimeInterval interval){ // 1-12
    NSInteger hour = NS24HourFromTimeInterval(interval)%12;
    if (hour == 0)
        hour = 12;
    return hour;
}

NSInteger NSAMPMFromTimeInterval(NSTimeInterval interval){ // 0-1
    NSInteger hour=NS24HourFromTimeInterval(interval);

    return (hour < 12) ? 0 : 1;
}

NSInteger NSMinuteFromTimeInterval(NSTimeInterval interval){ // 0-59
    NSTimeInterval secondsOfDay = interval - floor(interval/86400.0) * 86400.0;

    return (NSInteger)(secondsOfDay/60.0) % 60;
}

NSInteger NSSecondFromTimeInterval(NSTimeInterval interval){ // 0-59
    NSInteger seconds = fmod(floor(interval),60);
    if (seconds < 0)
        seconds = (60 + seconds);

    return seconds;
}

NSInteger NSMillisecondsFromTimeInterval(NSTimeInterval interval){ // 0-999
    NSInteger milli = fmod(interval*1000,1000);
    if (milli < 0) {
        milli = (1000 + milli);
    }
    return milli;
}

/* Calendar-format locale normalization (host probe: out/F98 explore3/4):
   nil, an empty dictionary, or an NSLocale use the user-defaults
   dictionary; a non-empty dictionary is used as-is; any other non-nil
   type raises NSInvalidArgumentException. */
static NSDictionary *NSCalendarFormatLocaleDictionary(id locale) {
    if ([locale isKindOfClass:[NSDictionary class]] && [(NSDictionary *)locale count] > 0)
        return (NSDictionary *)locale;
    if (locale == nil || [locale isKindOfClass:[NSDictionary class]] || [locale isKindOfClass:[NSLocale class]])
        return [[NSUserDefaults standardUserDefaults] dictionaryRepresentation];
    [NSException raise:NSInvalidArgumentException format:@"invalid locale argument of type %@", NSStringFromClass([locale class])];
    return nil;
}

NSString *NSStringWithDateFormatLocale(NSTimeInterval interval,NSString *format,NSDictionary *locale,NSTimeZone *timeZone) {
    NSUInteger         pos,fmtLength=[format length];
    unichar          fmtBuffer[fmtLength],unicode;
    NSMutableString *result=[NSMutableString stringWithCapacity:fmtLength];

    unichar fillChar='0';
    BOOL    suppressZero=NO;

    enum {
        STATE_SCANNING,
        STATE_PERCENT,
        STATE_CONVERSION
    } state=STATE_SCANNING;

#if defined(__RAVYNOS__) // our clock is UTC as is good and proper
    interval=NSMoveIntervalFromGMTToTimeZone(interval,timeZone);
#else
    interval=NSMoveIntervalFromTimeZoneToGMT(interval,timeZone);
#endif
    locale = NSCalendarFormatLocaleDictionary(locale);

    [format getCharacters:fmtBuffer];

    for(pos=0;pos<fmtLength;pos++){
        unicode=fmtBuffer[pos];

        switch(state){

            case STATE_SCANNING:
                if(unicode!='%')
                    [result __appendCharacter:unicode];
                else{
                    fillChar='0';
                    suppressZero=NO;
                    state=STATE_PERCENT;
                }
                    break;

            case STATE_PERCENT:
                switch(unicode){

                    case '.': suppressZero=YES; break;
                    case '_': fillChar=' '; break;
                    case ' ': fillChar=' '; break;

                    default:
                        pos--;
                        state=STATE_CONVERSION;
                        break;
                }
                break;

            case STATE_CONVERSION:
                switch(unicode){

                    case '%':
                        [result __appendCharacter:'%'];
                        break;

                    case 'a':
                        [result __appendLocale:locale key:NSShortWeekDayNameArray
                                       index:NSWeekdayFromTimeInterval(interval)];
                        break;

                    case 'A':
                        [result __appendLocale:locale key:NSWeekDayNameArray
                                       index:NSWeekdayFromTimeInterval(interval)];
                        break;

                    case 'b':
                        [result __appendLocale:locale key:NSShortMonthNameArray
                                       index:NSMonthFromTimeInterval(interval)-1];
                        break;

                    case 'B':
                        [result __appendLocale:locale key:NSMonthNameArray
                                       index:NSMonthFromTimeInterval(interval)-1];
                        break;

                    case 'c':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            [locale objectForKey:NSTimeDateFormatString],locale,timeZone)];
                        break;

                    case 'd':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSDayOfMonthFromTimeInterval(interval)];
                    }
                        break;

                    case 'D':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            @"%m/%d/%y",locale,timeZone)];
                        break;
                    case 'e':{
                        id fmt=@"%d";
                        [result appendFormat:fmt,NSDayOfMonthFromTimeInterval(interval)];
                    }
                        break;

                   case 'F':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%3d":@"%03d");

                        [result appendFormat:fmt,NSMillisecondsFromTimeInterval(interval)];
                    }
                        break;

                    case 'H':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NS24HourFromTimeInterval(interval)];
                    }
                        break;

                    case 'I':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NS12HourFromTimeInterval(interval)];
                    }
                        break;

                    case 'j':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%3d":@"%03d");

                        [result appendFormat:fmt,NSDayOfYearFromTimeInterval(interval)];
                    }
                        break;

                    case 'm':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSMonthFromTimeInterval(interval)];
                    }
                        break;

                    case 'M':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSMinuteFromTimeInterval(interval)];
                    }
                        break;

                    case 'p':
                        [result __appendLocale:locale key:NSAMPMDesignation
                                       index:NSAMPMFromTimeInterval(interval)];
                        break;
                    case 'r':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            @"%I:%M:%S %p",locale,timeZone)];
                        break;
                    case 'R':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone)
                            ,@"%H:%M",locale,timeZone)];
                        break;

                    case 'S':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSSecondFromTimeInterval(interval)];
                    }
                        break;
                    case 'T':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            @"%H:%M:%S",locale,timeZone)];
                        break;

                    case 'w':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%1d":@"%01d");

                        [result appendFormat:fmt,NSWeekdayFromTimeInterval(interval)];
                    }
                        break;

                    case 'x':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            [locale objectForKey:NSDateFormatString],locale,timeZone)];
                        break;

                    case 'X':
                        [result appendFormat:@"%@", NSStringWithDateFormatLocale(
                            NSMoveIntervalFromTimeZoneToGMT(interval,timeZone),
                            [locale objectForKey:NSTimeFormatString],locale,timeZone)];
                        break;

                    case 'y':{
                        id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%2d":@"%02d");

                        [result appendFormat:fmt,NSYearFromTimeInterval(interval)%100];
                    }
                        break;

                    case 'Y':{
                        NSInteger year = NSYearFromTimeInterval(interval);

                        if (year < 0)
                            [result appendFormat:@"-%04d", (int)-year];
                        else {
                            id fmt=(suppressZero)?@"%d":((fillChar==' ')?@"%4d":@"%04d");

                            [result appendFormat:fmt,year];
                        }
                    }
                        break;

                    case 'Z':
                        [result appendString:[timeZone name]];
                        break;

                    case 'z': {
                        NSInteger  secondsFromGMT = [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:interval]];
                        NSInteger  absSeconds = secondsFromGMT < 0 ? -secondsFromGMT : secondsFromGMT;
                        [result appendString:[[[NSString allocWithZone:NULL] initWithFormat:@"%@%02d%02d",
                                                                          (secondsFromGMT >= 0 ? @"+" : @"-"),
                                                                          (int)(absSeconds/3600),
                                                                          (int)((absSeconds % 3600)/60)] autorelease]];
                    }
                        break;
                }
                state=STATE_SCANNING;
                break;
        }

    }

    return result;
}

NSString *NSReadStringInString(NSString *aString, NSCharacterSet *characterSet, NSUInteger position, NSUInteger maxLength, NSUInteger *endPosition)
{
    NSMutableString *resultString = [NSMutableString stringWithCapacity:maxLength];

    for(NSUInteger i = 0; i < maxLength; i++) {
        if(position+i >= [aString length]) {
            break;
        }

        unichar c = [aString characterAtIndex:position+i];
        if([characterSet characterIsMember:c] == NO) {
            break;
        }
        [resultString appendFormat:@"%c", c];
    }
    *endPosition = position + [resultString length];
    return resultString;
}

NSInteger NSReadIntegerInString(NSString *aString, NSCharacterSet *characterSet, NSUInteger position, NSUInteger maxLength, NSUInteger *endPosition)
{
    NSString    *str;
    unichar     firstChar = [aString characterAtIndex:position];
    BOOL        negate = NO;
    NSInteger   i;

    if (firstChar == '+') {
        position++;
    }
    else  if (firstChar == '-') {
        position++;
        negate = YES;
    }

    str = NSReadStringInString(aString, characterSet, position, maxLength, endPosition);
    i = [str integerValue];

    if (negate == YES) {
        i *= -1;
    }

    return i;
}


// might as well use the same code since they're the exact same formatting specifiers
// ok. we need at minimum the year. everything else is optional.
// weekday information is useless.
NSDate *NSDateWithStringDateFormatLocale(NSString *string, NSString *format, NSDictionary *locale, NSTimeZone *timeZone) {
    NSScanner       *scanner = [NSScanner scannerWithString:string];
    NSUInteger         currentPosition,fmtLength=[format length];
    unichar          fmtBuffer[fmtLength],unicode;
    NSInteger		     years = NSNotFound, months = NSNotFound, days = NSNotFound, hours = NSNotFound, minutes = NSNotFound, seconds = NSNotFound, milliseconds = NSNotFound;
    NSInteger		     AMPMMultiplier = 0;
    NSTimeInterval   adjustment = 0;
    NSArray	    *monthNames, *shortMonthNames, *AMPMDesignations;
    NSTimeInterval   timeInterval;
    NSDate  *date;
    
    [scanner setCharactersToBeSkipped:nil];

    enum {
        STATE_SCANNING,
        STATE_PERCENT,
        STATE_CONVERSION
    } state = STATE_SCANNING;

    if ([string length] == 0) {
        return nil;
    }

    locale = NSCalendarFormatLocaleDictionary(locale);

    monthNames = [locale objectForKey:NSMonthNameArray];
    shortMonthNames = [locale objectForKey:NSShortMonthNameArray];
    AMPMDesignations = [locale objectForKey:NSAMPMDesignation];

    // although we don't use the weekday arrays for anything, the spec
    // says to check them anyway.
    if ([monthNames count] > 12 || [shortMonthNames count] > 12 ||
            [[locale objectForKey:NSShortWeekDayNameArray] count] > 7 ||
            [[locale objectForKey:NSWeekDayNameArray] count] > 7) {
        return nil;
    }

    [format getCharacters:fmtBuffer];

    for (currentPosition = 0; currentPosition < fmtLength; currentPosition++) {
        unicode = fmtBuffer[currentPosition];

        switch (state) {
            case STATE_SCANNING:
                if (unicode == '%') {
                    state = STATE_PERCENT;
                } else {
                    currentPosition++;
                }
                break;

            case STATE_PERCENT:
                switch (unicode) {
                    case '.':
                    case ' ':
                    default:
                        currentPosition--;
                        state = STATE_CONVERSION;
                        break;
                }
                break;

            case STATE_CONVERSION:
                switch (unicode) {
                    case '%':
                        currentPosition++;
                        break;

                        // can't really do anything with the day of the week, but we have to skip it.
                    case 'a':
                        NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);
                        break;
                    case 'A':
                        NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);
                        break;

                        // month or its abbreviation. look it up in the arrays..
                    case 'b': {
                        NSString *temp;
                        NSEnumerator *enumerator = [shortMonthNames objectEnumerator];
                        NSString *shortMonthName;
                        months = NSNotFound;
                        int month = 1;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        while ((shortMonthName = [enumerator nextObject]) != nil) {
                            if ([shortMonthName caseInsensitiveCompare:temp] == NSOrderedSame) {
                                months = month;
                                break;
                            } else {
                                month++;
                            }
                        }

                        //month not found
                        if (months == NSNotFound) {
                            return nil;
                        }
                        break;
                    }

                    case 'B': {
                        NSString *temp;
                        NSEnumerator *enumerator = [monthNames objectEnumerator];
                        NSString *monthName;
                        months = NSNotFound;
                        int month = 1;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        while ((monthName = [enumerator nextObject]) != nil) {
                            if ([monthName caseInsensitiveCompare:temp] == NSOrderedSame) {
                                months = month;
                                break;
                            } else {
                                month++;
                            }
                        }

                        //month not found
                        if (months == NSNotFound) {
                            return nil;
                        }
                        break;
                    }

                    case 'c':
                        return NSDateWithStringDateFormatLocale(string, [locale objectForKey:NSTimeDateFormatString], locale, timeZone);

                    case 'd':
                        days = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    case 'F':
                        milliseconds = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 3, &currentPosition);
                        break;

                    case 'H':
                        hours = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    case 'I':
                        hours = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);

                        AMPMMultiplier = 1;
                        break;

                    // grr
                    case 'j': {
                        NSInteger numberOfDays = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 3, &currentPosition);

                        adjustment += numberOfDays * 86400.0;
                        break;
                    }

                    case 'm':
                        months = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);

                        break;

                    case 'M':
                        minutes = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    case 'p': {
                        NSString *temp;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        AMPMMultiplier = [AMPMDesignations indexOfObject:temp];
                        if (AMPMMultiplier == NSNotFound) {
                            return nil;
                        }
                        AMPMMultiplier++; // e.g. 0 = 1, 1 = 2...
                        break;
                    }

                    case 'S':
                        seconds = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);
                        break;

                    // again, weekdays are useless
                    case 'w': {
                        NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 1, &currentPosition);
                        break;
                    }

                    case 'x':
                        return NSDateWithStringDateFormatLocale(string,[locale objectForKey:NSDateFormatString],locale, timeZone);

                    case 'X':
                        return NSDateWithStringDateFormatLocale(string,[locale objectForKey:NSTimeFormatString],locale, timeZone);

                    case 'y':
                        years = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 2, &currentPosition);

// FIX QUESTIONABLE
// 1900 or 2000??, YB does 2000, for some? all?
                        years += 2000;
                        break;

                    case 'Y':
                        years = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 4, &currentPosition);
                        /*if (![scanner scanInteger:&years])
                            return nil;*/
                        break;

                    case 'Z': {
                        NSString *temp;

                        temp = NSReadStringInString(string, [NSCharacterSet letterCharacterSet], currentPosition, 255, &currentPosition);

                        timeZone = [NSTimeZone timeZoneWithName:temp];
                        break;
                    }

                    case 'z': {
                        NSInteger hoursMinutes, tzHours, tzMinutes;
                        hoursMinutes = NSReadIntegerInString(string, [NSCharacterSet decimalDigitCharacterSet], currentPosition, 4, &currentPosition);

                        tzHours = hoursMinutes / 100;
                        tzMinutes = hoursMinutes % 100;
                        timeZone = [NSTimeZone timeZoneForSecondsFromGMT:(tzHours * 3600) + (tzMinutes * 60)];
                        break;
                    }
                }
                state = STATE_SCANNING;
                break;
        }
    }

    // now that we've got whatever information we can get from the string,
    // try to make an NSCalendarDate of it.
    if (AMPMMultiplier != 0 && hours != NSNotFound) {
        hours *= AMPMMultiplier;
    }

    // maybe we've been given the number of days in the year but not the month/day
    if (months == NSNotFound && days == NSNotFound) {
        months = 1;
        days = 1;
    }

    // if no year, then this year
    if (years == NSNotFound) {
        years = [[NSCalendarDate date] yearOfCommonEra];
    }

    if (hours == NSNotFound) {
        hours = 0;
    }
    if (minutes == NSNotFound) {
        minutes = 0;
    }
    if (seconds == NSNotFound) {
        seconds = 0;
    }
    if (milliseconds == NSNotFound) {
        milliseconds = 0;
    }

    if (timeZone == nil) {
        timeZone = [NSTimeZone defaultTimeZone];
    }

    timeInterval = NSTimeIntervalWithComponents(years, months, days, hours, minutes, seconds, milliseconds);
    timeInterval += adjustment;

    timeInterval = timeInterval - [timeZone secondsFromGMTForDate:[NSDate dateWithTimeIntervalSinceReferenceDate:timeInterval]];

    date = [[[NSDate allocWithZone:NULL] initWithTimeIntervalSinceReferenceDate:timeInterval] autorelease];
    return date;
}
